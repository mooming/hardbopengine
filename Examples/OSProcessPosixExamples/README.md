# OSProcessPosixExamples — POSIX multi-process programming examples

Five standalone C11 programs covering the core skills of multi-process
programming on macOS (POSIX). No engine dependency — one lesson per program.

## Run

```sh
./run.sh
```

Builds all five with `cc -std=c11 -Wall` and runs them. Each program verifies
its own observations and exits 0 only when everything matched. Artifacts go
to a `.run` scratch directory that the script removes on exit. To run one
alone:

```sh
cc -std=c11 -Wall -o /tmp/01_fork_exec_wait 01_fork_exec_wait/01_fork_exec_wait.c
/tmp/01_fork_exec_wait
```

## The examples

| # | File | Topic | Key calls | Verified observation |
|---|------|-------|-----------|----------------------|
| 01 | `01_fork_exec_wait.c` | fork + exec + waitpid basics | `fork`, `execv`, `waitpid`, `kill` | normal exit (`WIFEXITED`/`WEXITSTATUS`) vs signal death (`WIFSIGNALED`/`WTERMSIG`) |
| 02 | `02_process_group_signals.c` | process groups + escalation | `setpgid`, `getpgid`, `killpg`, `sigaction`, `pipe` | readiness handshake closes the signal window; the whole group ignores SIGTERM; SIGKILL kills both, reaped with the right signal |
| 03 | `03_sigchld_async_reap.c` | asynchronous child reaping | `sigaction`, `waitpid(WNOHANG)`, `pipe` | 3 children reaped via the self-pipe, then `ECHILD` — zero zombies |
| 04 | `04_shm_semaphore_ipc.c` | shared memory + semaphores | `shm_open`, `mmap`, `sem_open`/`sem_wait`/`sem_post` | strict P/C alternation trace; exact counter (40000) |
| 05 | `05_pipe_redirection.c` | pipes + redirection + drain | `pipe`, `dup2`, `fcntl(O_NONBLOCK)`, `kill`, `waitpid(WNOHANG)` | exact content drained to EOF; runaway `yes` killed at deadline with bytes flowed; silent `sleep` killed with zero bytes |

## Concepts the series builds up

- **Child status is a bit pattern.** `waitpid` does not return an exit code —
  it fills an implementation-defined bit field, and the `W*` macros are the
  only sanctioned way to read it. Reaping (`waitpid`) is what turns a zombie
  back into a result.

  | Macro | When it applies | Meaning | Used in |
  |-------|-----------------|---------|---------|
  | `WIFEXITED(status)` | gate — true if the child terminated normally (`exit()`, `_exit()`, or `return` from `main`) | decides whether the exit-code family may be read | 01, 03 |
  | `WEXITSTATUS(status)` | only when `WIFEXITED` is true | the exit code the child chose (0–255) | 01, 03 |
  | `WIFSIGNALED(status)` | gate — true if the child was killed by a signal | decides whether the signal family may be read | 01, 02 |
  | `WTERMSIG(status)` | only when `WIFSIGNALED` is true | the signal number that killed the child (9 = SIGKILL) | 01, 02 |

  The pairing is the rule: read the `IF` macro first, then only the matching
  value macro — `WEXITSTATUS` on a signal death is garbage. Never decode the
  bits of `status` yourself; the layout differs between systems. (Related,
  not used here: `WIFSTOPPED`/`WSTOPSIG` for stopped children, `WCOREDUMP`
  for core dumps.)
- **Signal ordering.** Install dispositions before joining the group, and
  handshake readiness — one byte per child through a pipe — before signalling:
  a signal has no safe window until every child says it is ready. Always own
  the escalation path (TERM first, then KILL). Both parent and child call
  `setpgid` because either may run first — the redundant call is the point.
- **The self-pipe.** A signal handler may only call async-signal-safe
  functions; a one-byte `write` wakes the main loop, which does the state
  work.
- **POSIX IPC create→unlink pattern.** `sem_open`/`shm_open` with `O_EXCL`,
  unlink immediately, share handles through fork. The namespace never holds a
  stale name.
- **Right wait for the right wait.** A deadline wait where a deadlock is
  possible (crossed semaphores in 04, the readiness drain in 02), a plain
  blocking wait where it is not (a single mutex) — see `WaitSem` vs `sem_wait`
  in 04.
- **The pipe-end reference contract.** EOF on the read end arrives only when
  the LAST write-end reference closes. The parent drops its copy immediately
  after fork; the child's stdout becomes the only reference, so its exit
  alone produces EOF. The parent holds the read end until the final drain —
  an early close would SIGPIPE the child on its next write.
- **Backpressure is flow control.** A full pipe blocks the writer — a parent
  that stops draining stalls its child inside `write()`. Scenario B (`yes`)
  in 05 only keeps flowing because the parent keeps draining.
- **A deadline is a universal safety net.** EOF alone proves nothing — a
  child can close stdout and keep living. The deadline reclaims hung and
  runaway children alike (scenarios B and C in 05).
- **Named constants with meaning.** Exit codes (127 = the exec-failure
  convention), deadlines, and the enum-for-array-size C idiom (a `const int`
  cannot size an array in C; an `enum` can).

## macOS quirks these examples hit for real

1. `sem_init` (unnamed semaphore) returns -1/ENOSYS on macOS — named
   `sem_open` is the portable path.
2. `sem_timedwait` does not exist on macOS — trywait + slice polling is the
   substitute (see `WaitSem` in 04).
3. `MAP_ANONYMOUS` is hidden under strict `_POSIX_C_SOURCE` — `shm_open` +
   `mmap(MAP_SHARED)` is the POSIX answer.

Each example lives in its own directory and is registered with MakeBuild
(`.module.config`, `buildType = Executable`) — the CMakeLists files are
generated, never hand-edited. run.sh remains the standalone verifier that
needs no CMake at all.

## Exit codes

`0` = all observations matched; anything else = a specific expectation failed,
and the program prints what it actually saw.
