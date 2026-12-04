// 03_sigchld_async_reap.c — asynchronous child reaping: self-pipe + waitpid(WNOHANG) drain.
// Build: cc -std=c11 -Wall -o 03_sigchld_async_reap 03_sigchld_async_reap.c
// Principle:
//   The SIGCHLD handler does one async-signal-safe thing only: write one byte
//   into a pipe (the "self-pipe"). The main loop blocks on the pipe, wakes,
//   and drains every finished child with waitpid(WNOHANG).
//   Calling waitpid directly inside the handler is POSIX-legal too, but
//   keeping the handler minimal is the standard pattern once real state is
//   involved.
// Proof: all three exit codes are collected, then waitpid fails with ECHILD —
// an unreaped child would have been reaped by that call instead.

#define _POSIX_C_SOURCE 200809L

#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <sys/wait.h>
#include <unistd.h>

enum { ChildCount = 3 }; // enum trick: a C int constant that can also size arrays (const int cannot)

static int pipeWriteFd = -1;

// The handler's whole job: drop one byte into the self-pipe. write() is on the
// POSIX async-signal-safe list, so nothing else happens in signal context —
// all bookkeeping stays in the main loop.
static void OnSigchld(int signo)
{
	(void)signo;
	const char byte = 'c';
	(void)write(pipeWriteFd, &byte, 1);
}

// A child that exits with the given code after the given delay. Staggered
// deaths prove the drain loop handles several children, coalesced or not.
static pid_t ForkExiter(int code, int delayMs)
{
	pid_t pid = fork();
	if (pid == 0)
	{
		usleep(delayMs * 1000);
		_exit(code);
	}
	return pid;
}

int main(void)
{
	int fds[2];
	if (pipe(fds) != 0)
	{
		perror("pipe");
		return 1;
	}
	pipeWriteFd = fds[1];

	struct sigaction action;
	action.sa_handler = OnSigchld;
	sigemptyset(&action.sa_mask);
	action.sa_flags = SA_RESTART  // an interrupted read() restarts by itself
		| SA_NOCLDSTOP;           // signal on termination only — stop/continue stay silent
	sigaction(SIGCHLD, &action, NULL); // installed before any fork — an early death cannot be missed

	const int codes[ChildCount] = {10, 11, 12};    // distinct codes so every child is identifiable
	const int delays[ChildCount] = {50, 100, 150}; // staggered exit times
	for (int i = 0; i < ChildCount; ++i)
	{
		if (ForkExiter(codes[i], delays[i]) < 0)
		{
			perror("fork"); // fewer children than expected would hang the drain loop — bail instead
			return 1;
		}
	}

	int seen[ChildCount] = {0, 0, 0};
	int reaped = 0;
	int status = 0;
	char byte = 0;
	while (reaped < ChildCount)
	{
		if (read(fds[0], &byte, 1) < 0 && errno != EINTR) // blocking wait — wake on a death notification
		{
			perror("read");
			break;
		}

		pid_t done;
		while ((done = waitpid(-1, &status, WNOHANG)) > 0) // drain: take everything that already finished
		{
			if (WIFEXITED(status) && WEXITSTATUS(status) >= 10 && WEXITSTATUS(status) <= 12)
			{
				++seen[WEXITSTATUS(status) - 10];
			}
			++reaped;
		}
	}

	// The zombie-free proof: with no children left, waitpid can only fail with ECHILD.
	pid_t leftover = waitpid(-1, &status, WNOHANG);
	const int noZombies = leftover < 0 && errno == ECHILD;

	printf("[sigchld] reaped=%d, codes seen: 10=%d 11=%d 12=%d, zombies=%s\n",
		reaped, seen[0], seen[1], seen[2], noZombies ? "none" : "LEFT");

	close(fds[0]);
	close(fds[1]);
	return (reaped == ChildCount && seen[0] == 1 && seen[1] == 1 && seen[2] == 1 && noZombies) ? 0 : 1;
}
