// 05_pipe_redirection.c — redirect a child's stdout into a pipe and drain it
// without blocking, with a deadline that reclaims hung or runaway children.
// Build: cc -std=c11 -Wall -o 05_pipe_redirection 05_pipe_redirection.c
// The pipe contract this file teaches:
//   EOF arrives only when the LAST write-end reference closes — so the parent
//   drops its own copy immediately after fork, and the child's exit alone
//   produces EOF.
//   A full pipe backpressures the writer — draining is not optional, or the
//   child stalls inside write().
// Scenarios:
//   A: bounded output — the exact bytes must arrive and the child exits 0.
//   B: unbounded output (yes) — continuous drain keeps it flowing; the
//      deadline kills it and the pipe must have carried bytes.
//   C: silent hang (sleep) — zero bytes, the deadline still fires.

#define _POSIX_C_SOURCE 200809L

#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

enum { DrainChunkBytes = 4096 }; // read size per slice — enum: sizes chunk[] (const int cannot)
enum { CaptureBytes = 64 };      // leading bytes kept for the content check
static const int DeadlineMs = 2000; // the parent's patience — the deadline kills here
static const int SliceMs = 50;      // drain-poll slice between waitpid probes
static const int ExecFailureCode = 127;  // exec-failure convention, same as example 01
static const int KilledExitCode = 3;     // scenario result: the deadline fired

// Monotonic milliseconds — CLOCK_MONOTONIC never jumps (NTP- and timezone-proof).
static int NowMs(void)
{
	struct timespec ts;
	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (int)(ts.tv_sec * 1000 + ts.tv_nsec / 1000000);
}

// Records one drained chunk: counts it and keeps the leading bytes for the
// content check. Every counted read also freed pipe room — that is the
// backpressure story: a parent that stops draining stalls its child.
static void Accumulate(const char* chunk, ssize_t bytes, long* totalBytes, char* capture, int* captured)
{
	if (*captured < CaptureBytes)
	{
		const int room = CaptureBytes - *captured;
		const int take = bytes < room ? (int)bytes : room;
		memcpy(capture + *captured, chunk, (size_t)take);
		*captured += take;
	}
	*totalBytes += bytes;
}

// Forks a child whose stdout IS the pipe's write end. The plumbing runs in
// the child, before exec: close the read end (never used), dup2 the write
// end onto stdout, close the original write fd. After that stdout is the
// only write-end reference left in existence.
static pid_t ForkWithStdoutPipe(int readFd, int writeFd, const char* path, char* const argv[])
{
	pid_t pid = fork();
	if (pid < 0)
	{
		return -1;
	}
	if (pid == 0)
	{
		close(readFd); // the child never reads its own output
		if (dup2(writeFd, STDOUT_FILENO) < 0)
		{
			_exit(ExecFailureCode);
		}
		close(writeFd);    // stdout remains the sole write-end reference
		execv(path, argv); // never returns on success
		_exit(ExecFailureCode);
	}
	return pid;
}

// Runs one child, drains its stdout without blocking, reaps it — by exit or
// by deadline kill. Returns 0 for a clean exit, KilledExitCode for a deadline
// kill, 1 for anything unexpected.
//   expected: if non-NULL, the first strlen(expected) drained bytes must match
//   expectSilent: if true, a killed child must have produced zero bytes
static int RunScenario(const char* path, char* const argv[], const char* expected, int expectSilent)
{
	int fds[2];
	if (pipe(fds) != 0)
	{
		perror("pipe");
		return 1;
	}

	pid_t pid = ForkWithStdoutPipe(fds[0], fds[1], path, argv);
	if (pid < 0)
	{
		perror("fork");
		close(fds[0]);
		close(fds[1]);
		return 1;
	}
	close(fds[1]); // the EOF contract: the parent drops its write-end reference NOW
	if (fcntl(fds[0], F_SETFL, O_NONBLOCK) < 0) // the drain polls — a blocking read would hang
	{
		perror("fcntl");
		kill(pid, SIGKILL);
		waitpid(pid, NULL, 0);
		close(fds[0]);
		return 1;
	}

	char chunk[DrainChunkBytes];
	char capture[CaptureBytes];
	int captured = 0;
	long totalBytes = 0;
	int reaped = 0;
	int killed = 0;
	int status = 0;
	ssize_t bytes;
	const int deadline = NowMs() + DeadlineMs;

	while (!reaped)
	{
		while ((bytes = read(fds[0], chunk, sizeof(chunk))) > 0)
		{
			Accumulate(chunk, bytes, &totalBytes, capture, &captured);
		}
		if (bytes < 0 && errno != EAGAIN && errno != EINTR)
		{
			perror("read");
			break; // the cleanup below still reaps — no zombie, no orphan
		}
		// bytes == 0 means EOF: the child closed stdout. It still needs
		// reaping — a child can close stdout and keep living, so never
		// trust EOF alone.

		if (waitpid(pid, &status, WNOHANG) == pid)
		{
			reaped = 1;
			break;
		}

		if (NowMs() >= deadline)
		{
			kill(pid, SIGKILL); // the deadline is the universal safety net
			if (waitpid(pid, &status, 0) < 0)
			{
				perror("waitpid");
				break;
			}
			reaped = 1;
			killed = 1;
			break;
		}

		usleep(SliceMs * 1000);
	}

	if (!reaped) // a read or waitpid error — reclaim the child before anything else
	{
		kill(pid, SIGKILL);
		waitpid(pid, NULL, 0);
		killed = 1;
	}

	while ((bytes = read(fds[0], chunk, sizeof(chunk))) > 0) // final drain to EOF —
	{                                                        // the child's last bytes are still in the pipe
		Accumulate(chunk, bytes, &totalBytes, capture, &captured);
	}
	close(fds[0]); // held until now: closing earlier would SIGPIPE the child on its next write

	if (killed)
	{
		const int diedByKill = WIFSIGNALED(status) && WTERMSIG(status) == SIGKILL;
		const int volumeOk = expectSilent ? totalBytes == 0 : totalBytes > 0;
		if (diedByKill && volumeOk)
		{
			printf("[pipe-drain] killed at deadline after %ld byte(s)\n", totalBytes);
			return KilledExitCode;
		}
		printf("[pipe-drain] killed but expectations unmet (%ld bytes, signaled=%d)\n",
			totalBytes, WIFSIGNALED(status) ? 1 : 0);
		return 1;
	}

	const int exitedCleanly = WIFEXITED(status) && WEXITSTATUS(status) == 0;
	const int contentOk = expected == NULL
		|| (captured >= (int)strlen(expected) && memcmp(capture, expected, strlen(expected)) == 0);
	if (exitedCleanly && contentOk)
	{
		printf("[pipe-drain] drained %ld byte(s), child exited 0\n", totalBytes);
		return 0;
	}
	printf("[pipe-drain] unexpected child status or content\n");
	return 1;
}

int main(void)
{
	// A: bounded output — the exact bytes must arrive, the child exits 0
	char* const printfArgs[] = {"printf", "one\ntwo\nthree\n", NULL};
	const char expected[] = "one\ntwo\nthree\n";
	const int a = RunScenario("/usr/bin/printf", printfArgs, expected, 0);

	// B: unbounded output — continuous drain keeps it flowing; the deadline reclaims it
	char* const yesArgs[] = {"yes", NULL};
	const int b = RunScenario("/usr/bin/yes", yesArgs, NULL, 0);

	// C: silent hang — zero bytes, the deadline fires all the same
	char* const sleepArgs[] = {"sleep", "30", NULL};
	const int c = RunScenario("/bin/sleep", sleepArgs, NULL, 1);

	printf("[pipe-drain] A=%d B=%d C=%d (expect 0/%d/%d)\n",
		a, b, c, KilledExitCode, KilledExitCode);
	return (a == 0 && b == KilledExitCode && c == KilledExitCode) ? 0 : 1;
}
