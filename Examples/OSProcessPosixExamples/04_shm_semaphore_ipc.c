// 04_shm_semaphore_ipc.c — parent-child synchronization: shared memory + POSIX semaphores.
// Build: cc -std=c11 -Wall -o 04_shm_semaphore_ipc 04_shm_semaphore_ipc.c
// Two macOS quirks this file exists to teach:
//   1) sem_init (unnamed semaphore) fails with ENOSYS on macOS — use sem_open
//      (named) and sem_unlink immediately: the name vanishes from the
//      namespace while every open handle stays valid.
//   2) MAP_ANONYMOUS is hidden under strict POSIX mode on macOS — shm_open is
//      the POSIX answer and follows the same create→unlink pattern.
// Scenario A: two semaphores enforce strict alternation (ordering) — verified
//   through a trace buffer stamped P/C per turn.
// Scenario B: a semaphore as mutex — two children increment a shared counter;
//   the exact total proves no update was lost.

#define _POSIX_C_SOURCE 200809L

#include <errno.h>
#include <fcntl.h>
#include <semaphore.h>
#include <signal.h>
#include <stdio.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

enum { Rounds = 8 }; // alternation rounds — enum again: sizes seq[] as 2 * Rounds

struct Shared
{
	long counter;         // scenario B: the contested counter
	char seq[2 * Rounds]; // scenario A: P/C trace, one letter per turn
};

static const int Increments = 20000;          // scenario B: increments per child
static const int SemDeadlineMs = 5000;        // cap on every deadline wait — a deadlock fails fast
static const int AlternationTimeoutCode = 42; // child exit code: an alternation wait timed out

// Monotonic milliseconds — CLOCK_MONOTONIC never jumps (NTP- and timezone-proof).
static int NowMs(void)
{
	struct timespec ts;
	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (int)(ts.tv_sec * 1000 + ts.tv_nsec / 1000000);
}

// Create a named semaphore, then unlink it immediately. O_CREAT|O_EXCL makes
// creation atomic and unique; 0600 = owner may read/write. After sem_unlink
// the name is gone, but every open handle — parent and forked children —
// keeps working. The namespace never holds a stale name.
static sem_t* OpenSem(const char* name, unsigned int value)
{
	sem_t* sem = sem_open(name, O_CREAT | O_EXCL, 0600, value);
	if (sem == SEM_FAILED)
	{
		perror("sem_open");
		return NULL;
	}
	sem_unlink(name);
	return sem;
}

// Deadline wait, macOS edition: sem_timedwait does not exist here, so this is
// sem_trywait + slice polling — the portable substitute. A deadlock caused by
// a code bug fails after SemDeadlineMs instead of hanging the whole suite.
static int WaitSem(sem_t* sem)
{
	const int deadline = NowMs() + SemDeadlineMs;
	for (;;)
	{
		if (sem_trywait(sem) == 0)
		{
			return 0;
		}
		if (errno != EAGAIN || NowMs() >= deadline)
		{
			return -1;
		}
		usleep(1000);
	}
}

// Scenario A — strict alternation: parentTurn starts at 1, childTurn at 0, so
// the parent moves first, and the two semaphores force P C P C ... forever.
// Each side stamps its letter into the shared trace; the final pattern is the
// proof. This is where the deadline wait earns its keep: two crossed waits
// can deadlock, so liveness must be observable.
static int RunAlternation(struct Shared* shared, sem_t* parentTurn, sem_t* childTurn)
{
	pid_t pid = fork();
	if (pid == 0)
	{
		for (int i = 0; i < Rounds; ++i)
		{
			if (WaitSem(childTurn) != 0)
			{
				_exit(AlternationTimeoutCode);
			}
			shared->seq[2 * i + 1] = 'C';
			sem_post(parentTurn);
		}
		sem_close(parentTurn);
		sem_close(childTurn);
		_exit(0);
	}

	for (int i = 0; i < Rounds; ++i)
	{
		if (WaitSem(parentTurn) != 0)
		{
			kill(pid, SIGKILL);
			waitpid(pid, NULL, 0);
			printf("[shm-sem] A: deadlock timeout\n");
			return 1;
		}
		shared->seq[2 * i] = 'P';
		sem_post(childTurn);
	}

	int status = 0;
	waitpid(pid, &status, 0);

	int ordered = 1;
	for (int i = 0; i < Rounds; ++i)
	{
		if (shared->seq[2 * i] != 'P' || shared->seq[2 * i + 1] != 'C')
		{
			ordered = 0;
		}
	}
	printf("[shm-sem] A: alternation %s (%d rounds)\n", ordered ? "strict" : "BROKEN", Rounds);
	return ordered ? 0 : 1;
}

// Scenario B — mutual exclusion: '++counter' on shared memory is a
// read-modify-write race, and without the semaphore updates vanish. Here the
// plain blocking sem_wait is the right tool: a single mutex cannot deadlock
// (no wait cycle), so no deadline is needed — and no polling overhead either.
static int RunMutexCount(struct Shared* shared, sem_t* mutex)
{
	shared->counter = 0;
	for (int i = 0; i < 2; ++i)
	{
		pid_t pid = fork();
		if (pid == 0)
		{
			for (int k = 0; k < Increments; ++k)
			{
				sem_wait(mutex);   // block until the critical section is free
				++shared->counter; // the critical section
				sem_post(mutex);
			}
			sem_close(mutex);
			_exit(0);
		}
	}

	int status = 0;
	int reaped = 0;
	while (waitpid(-1, &status, 0) > 0)
	{
		++reaped;
	}

	printf("[shm-sem] B: counter=%ld (expect %d)\n", shared->counter, 2 * Increments);
	return (reaped == 2 && shared->counter == 2 * (long)Increments) ? 0 : 1;
}

int main(void)
{
	// Shared memory, POSIX edition: shm_open a unique object, unlink it at
	// once, size it with ftruncate, and mmap it MAP_SHARED. Forked children
	// inherit the mapping, so both processes see the same physical pages.
	char shmName[32];
	snprintf(shmName, sizeof(shmName), "/hbex04s_%d", (int)getpid());
	int fd = shm_open(shmName, O_CREAT | O_EXCL | O_RDWR, 0600);
	if (fd < 0)
	{
		perror("shm_open");
		return 1;
	}
	shm_unlink(shmName);
	ftruncate(fd, sizeof(struct Shared));

	struct Shared* shared = mmap(NULL, sizeof(struct Shared), PROT_READ | PROT_WRITE,
		MAP_SHARED, fd, 0);
	close(fd);
	if (shared == MAP_FAILED)
	{
		perror("mmap");
		return 1;
	}

	// Three named semaphores: one mutex (scenario B), one per turn (scenario A).
	char mutexName[32];
	char parentName[32];
	char childName[32];
	snprintf(mutexName, sizeof(mutexName), "/hbex04m_%d", (int)getpid());
	snprintf(parentName, sizeof(parentName), "/hbex04p_%d", (int)getpid());
	snprintf(childName, sizeof(childName), "/hbex04c_%d", (int)getpid());

	sem_t* mutex = OpenSem(mutexName, 1);       // unlocked — a semaphore at 1 behaves as a mutex
	sem_t* parentTurn = OpenSem(parentName, 1); // the parent may start
	sem_t* childTurn = OpenSem(childName, 0);   // the child waits for its first turn
	if (mutex == NULL || parentTurn == NULL || childTurn == NULL)
	{
		return 1;
	}

	const int a = RunAlternation(shared, parentTurn, childTurn);
	const int b = RunMutexCount(shared, mutex);

	sem_close(mutex);
	sem_close(parentTurn);
	sem_close(childTurn);
	munmap(shared, sizeof(struct Shared));
	return (a == 0 && b == 0) ? 0 : 1;
}
