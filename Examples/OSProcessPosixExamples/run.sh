#!/bin/sh
# run.sh - POSIX multi-process example series: build and run all four scenarios.
# 01: fork+exec+waitpid status interpretation (expect 0)
# 02: process group, SIGTERM ignored -> SIGKILL escalation (expect 0)
# 03: SIGCHLD self-pipe async reaping, zero zombies (expect 0)
# 04: shared memory + named semaphores, strict alternation + exact mutex count (expect 0)
# 05: pipe redirection, non-blocking drain, deadline kill (expect 0)

set -u
cd "$(dirname "$0")"

CC=${CC:-cc}
CFLAGS="-std=c11 -Wall"
OUT=.run # artifact scratch — the example names are taken by their source directories

trap 'rm -rf "$OUT"' EXIT

echo "=== Build"
mkdir -p "$OUT"
"$CC" $CFLAGS -o "$OUT/01_fork_exec_wait" 01_fork_exec_wait/01_fork_exec_wait.c || exit 1
"$CC" $CFLAGS -o "$OUT/02_process_group_signals" 02_process_group_signals/02_process_group_signals.c || exit 1
"$CC" $CFLAGS -o "$OUT/03_sigchld_async_reap" 03_sigchld_async_reap/03_sigchld_async_reap.c || exit 1
"$CC" $CFLAGS -o "$OUT/04_shm_semaphore_ipc" 04_shm_semaphore_ipc/04_shm_semaphore_ipc.c || exit 1
"$CC" $CFLAGS -o "$OUT/05_pipe_redirection" 05_pipe_redirection/05_pipe_redirection.c || exit 1

fail=0
for example in 01_fork_exec_wait 02_process_group_signals 03_sigchld_async_reap 04_shm_semaphore_ipc 05_pipe_redirection
do
	echo "=== Run $example"
	"$OUT/$example" || fail=1
done

if [ "$fail" -eq 0 ]; then
	echo "PASS: all examples"
	exit 0
fi
echo "FAIL: some example(s) failed"
exit 1
