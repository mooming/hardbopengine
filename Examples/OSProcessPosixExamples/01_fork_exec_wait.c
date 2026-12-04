// 01_fork_exec_wait.c — fork + exec + waitpid basics: interpreting child status.
// Build: cc -std=c11 -Wall -o 01_fork_exec_wait 01_fork_exec_wait.c
// Scenario A: normal exit after exec — observe WIFEXITED / WEXITSTATUS.
// Scenario B: death by SIGKILL after exec — observe WIFSIGNALED / WTERMSIG.

#define _POSIX_C_SOURCE 200809L

#include <signal.h>
#include <stdio.h>
#include <sys/wait.h>
#include <unistd.h>

static const int ExecFailureCode = 127; // exec-failure convention — same value the shell uses
static const int ExecDelayMs = 100;     // grace period for the child to reach exec

// fork's return contract: 0 in the child, the child's pid in the parent. One
// call splits the process in two, and the code after it runs in both branches.
static pid_t ForkExec(const char* path, char* const argv[])
{
	pid_t pid = fork();
	if (pid == 0)
	{
		execv(path, argv);      // never returns on success — the image becomes the new program
		_exit(ExecFailureCode); // exec failed — _exit, not exit: don't flush the parent's copied stdio buffers
	}
	return pid;
}

// Scenario A — observe a normal exit: the status filled by waitpid is a raw
// bit pattern; only the WIFEXITED / WEXITSTATUS macros give it meaning.
static int RunNormalExit(void)
{
	char* const args[] = {"printf", "hello from child\n", NULL};
	pid_t pid = ForkExec("/usr/bin/printf", args);

	int status = 0;
	if (waitpid(pid, &status, 0) < 0) // an unchecked reap could turn a failure into a false pass
	{
		perror("waitpid");
		return 1;
	}

	if (WIFEXITED(status))
	{
		printf("[fork-exec] A: WIFEXITED, code=%d\n", WEXITSTATUS(status));
		return WEXITSTATUS(status) == 0 ? 0 : 1;
	}

	printf("[fork-exec] A: expected normal exit\n");
	return 1;
}

// Scenario B — observe a signal death: sleep 30 never finishes on its own.
// The parent sends SIGKILL, and the child dies with a signal number, not an
// exit code. SIGKILL can be neither caught nor ignored — the one guaranteed kill.
static int RunSignalExit(void)
{
	char* const args[] = {"sleep", "30", NULL}; // 30s — long enough for the parent to kill first
	pid_t pid = ForkExec("/bin/sleep", args);
	usleep(ExecDelayMs * 1000); // let the child reach exec
	kill(pid, SIGKILL);

	int status = 0;
	if (waitpid(pid, &status, 0) < 0)
	{
		perror("waitpid");
		return 1;
	}

	if (WIFSIGNALED(status))
	{
		printf("[fork-exec] B: WIFSIGNALED, signal=%d\n", WTERMSIG(status));
		return WTERMSIG(status) == SIGKILL ? 0 : 1;
	}

	printf("[fork-exec] B: expected signal death\n");
	return 1;
}

int main(void)
{
	const int a = RunNormalExit();
	const int b = RunSignalExit();
	return (a == 0 && b == 0) ? 0 : 1; // 0 = both observations matched
}
