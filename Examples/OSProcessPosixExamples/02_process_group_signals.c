// 02_process_group_signals.c — process groups and signals: setpgid, killpg, TERM→KILL escalation.
// Build: cc -std=c11 -Wall -o 02_process_group_signals 02_process_group_signals.c
// Scenario: two children that ignore SIGTERM share one process group.
//   1) readiness handshake — each child reports back only after its SIGTERM
//      disposition and group membership are in place
//   2) killpg(SIGTERM) — graceful attempt (observe them surviving it)
//   3) killpg(SIGKILL) — escalation (guaranteed death)
// The parent verifies both children died from SIGKILL via waitpid.

#define _POSIX_C_SOURCE 200809L

#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

enum { ChildCount = 2 }; // the group holds exactly this many children

static const int ReadyDeadlineMs = 5000; // readiness handshake cap — a broken child fails, never hangs
static const int ReadyPollMs = 10;       // readiness poll interval
static const int GraceMs = 300;          // grace period after SIGTERM — the ignore-observation window

// Monotonic milliseconds — CLOCK_MONOTONIC never jumps (NTP- and timezone-proof).
static int NowMs(void)
{
	struct timespec ts;
	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (int)(ts.tv_sec * 1000 + ts.tv_nsec / 1000000);
}

// Creates a child that ignores SIGTERM, joins the given process group, and
// then reports readiness. Ordering matters: SIG_IGN goes in before setpgid,
// and the readiness byte goes out after both — until that byte the parent
// must not signal, because the child could still die from SIGTERM.
static pid_t ForkIgnorer(pid_t group, int readyWriteFd, int readyReadFd)
{
	pid_t pid = fork();
	if (pid == 0)
	{
		close(readyReadFd); // the child never reads the handshake pipe

		struct sigaction ignore;
		ignore.sa_handler = SIG_IGN;       // SIG_IGN — the signal arrives and nothing happens
		sigemptyset(&ignore.sa_mask);
		ignore.sa_flags = 0;
		sigaction(SIGTERM, &ignore, NULL); // before setpgid — no window for a fatal SIGTERM
		setpgid(0, group);                 // group 0 means "become the leader of your own new group"

		const char ready = 'r';
		(void)write(readyWriteFd, &ready, 1);
		close(readyWriteFd);

		for (;;)
		{
			(void)pause();                 // waits forever — an ignored signal cannot even wake it
		}
	}
	return pid;
}

// One readiness byte per child, with a deadline. Non-blocking read + slice
// polling — the same never-hang philosophy as WaitSem in example 04.
static int DrainReady(int fd)
{
	const int deadline = NowMs() + ReadyDeadlineMs;
	int received = 0;
	char buffer[8];
	while (received < ChildCount)
	{
		const ssize_t bytes = read(fd, buffer, sizeof(buffer));
		if (bytes > 0)
		{
			received += (int)bytes;
			continue;
		}
		if (bytes < 0 && errno != EAGAIN && errno != EINTR)
		{
			return -1;
		}
		if (NowMs() >= deadline)
		{
			return -1;
		}
		usleep(ReadyPollMs * 1000);
	}
	return 0;
}

// No orphans on any failure path: SIGKILL the whole group, reap everyone.
static void KillAndReapAll(pid_t group)
{
	killpg(group, SIGKILL);
	int status = 0;
	while (waitpid(-1, &status, 0) > 0) // -1 = all children, blocking — until no zombie is left
	{
	}
}

int main(void)
{
	int readyFds[2];
	if (pipe(readyFds) != 0)
	{
		perror("pipe");
		return 1;
	}
	if (fcntl(readyFds[0], F_SETFL, O_NONBLOCK) < 0) // the drain polls; a blocking read would hang
	{
		perror("fcntl");
		close(readyFds[0]);
		close(readyFds[1]);
		return 1; // no children exist yet — nothing to reap
	}

	pid_t leader = ForkIgnorer(0, readyFds[1], readyFds[0]); // first child: group leader (pgid == its pid)
	if (leader < 0)
	{
		perror("fork"); // nothing was spawned — nothing to reap
		return 1;
	}
	setpgid(leader, leader);  // parent-side create — both sides call setpgid because either may run
	                          // first; the redundant call is the point of the pattern
	const pid_t group = leader;
	pid_t second = ForkIgnorer(leader, readyFds[1], readyFds[0]); // second child joins the leader's group
	if (second < 0)
	{
		perror("fork");
		KillAndReapAll(group); // the leader exists — it must not be orphaned
		return 1;
	}
	setpgid(second, leader);  // parent-side join — the group exists for certain from here on
	close(readyFds[1]);       // the parent does not write readiness

	if (DrainReady(readyFds[0]) != 0)
	{
		fprintf(stderr, "[pgroup] readiness handshake failed\n");
		close(readyFds[0]);
		KillAndReapAll(group);
		return 1;
	}
	close(readyFds[0]);

	// Belt and braces: both children report the group via getpgid.
	if (getpgid(leader) != group || getpgid(second) != group)
	{
		fprintf(stderr, "[pgroup] group membership mismatch\n");
		KillAndReapAll(group);
		return 1;
	}

	killpg(group, SIGTERM); // phase 1: graceful attempt — one call, every group member
	usleep(GraceMs * 1000); // grace period

	int status = 0;
	int survivors = 0;
	if (waitpid(leader, &status, WNOHANG) == 0) // WNOHANG — pid if finished, 0 if still alive
	{
		++survivors;
	}
	if (waitpid(second, &status, WNOHANG) == 0)
	{
		++survivors;
	}
	printf("[pgroup] after SIGTERM: %d survivor(s) — escalation follows\n", survivors);

	killpg(group, SIGKILL); // phase 2: escalation — the signal that cannot be ignored

	int reaped = 0;
	int allKilled = 1;
	pid_t done;
	while ((done = waitpid(-1, &status, 0)) > 0)
	{
		++reaped;
		if (!WIFSIGNALED(status) || WTERMSIG(status) != SIGKILL)
		{
			allKilled = 0;
		}
	}
	printf("[pgroup] reaped=%d, all SIGKILL=%s\n", reaped, allKilled ? "yes" : "no");
	return (reaped == ChildCount && allKilled) ? 0 : 1;
}
