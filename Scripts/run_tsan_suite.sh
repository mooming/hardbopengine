#!/usr/bin/env bash
# run_tsan_suite.sh — build the test suite under ThreadSanitizer in a throwaway worktree and run it.
#
# ThreadSanitizer is the only checker that catches the memory-ordering class of race the plain
# suite cannot see: the AtomicStackView Pop race measured 0 losses in every plain run and 127 of
# 128 lost references under the sanitizer. This script runs in a throwaway git worktree because
# the module CMakeLists install their .a files into ${CMAKE_SOURCE_DIR}/lib — a sanitizer
# configure in the main tree would overwrite the normal libraries with instrumented ones
# (measured: the first run left ___tsan_func_entry undefined in the normal Dev link).
#
# The sanitizer slows execution several-fold, so the script raises the runner's per-testlet
# deadline through HBE_TESTLET_TIMEOUT_MS; a testlet that still misses it reports TIMEOUT, not
# a race. Real races print "WARNING: ThreadSanitizer" and fail the script.
#
# The suite runs with --adopt so no console window opens, under a wall clock that kills the
# runner on overrun; every child the runner owns watches its parent and exits with it, so an
# interrupted or overrun run leaves no spinning orphans behind.
#
# Usage: Scripts/run_tsan_suite.sh
#
# Exit status: 0 = suite passed with no sanitizer report, 1 = races or failures found,
# 2 = configure or build failed.

set -u

LOG=/tmp/hb_tsan_suite.log
CXX_FLAGS="-fsanitize=thread -fno-omit-frame-pointer -g -O1"
TIMEOUT_MS=120000

REPO_ROOT="$(cd "$(dirname "$0")/.." && pwd)"
WT_PARENT="$(mktemp -d)"
WT="$WT_PARENT/hbe-tsan"

cleanup() {
	cd "$REPO_ROOT"
	git worktree remove --force "$WT" >/dev/null 2>&1
	rm -rf "$WT_PARENT"
}
trap cleanup EXIT

if [[ -n $(git -C "$REPO_ROOT" status --porcelain) ]]; then
	echo "The tree has uncommitted changes; a worktree run would verify a different tree. Commit or stash first."
	exit 2
fi

git -C "$REPO_ROOT" worktree add "$WT" HEAD >/dev/null || exit 2
cd "$WT"

echo "Configuring the sanitizer build tree..."
if ! cmake -B build-tsan -S . -G "Ninja Multi-Config" -DCMAKE_CXX_FLAGS="$CXX_FLAGS -DTEST_ENABLED" --fresh; then
	echo "Configure failed."
	exit 2
fi

echo "Building EngineTest (Dev) under ThreadSanitizer..."
if ! cmake --build build-tsan --config Dev --target EngineTest; then
	echo "Build failed."
	exit 2
fi

BIN="$WT/build-tsan/Applications/EngineTest/Dev/EngineTest"
export TSAN_OPTIONS="halt_on_error=0 abort_on_error=0 exitcode=66 second_deadlock_stack=1"
export HBE_TESTLET_TIMEOUT_MS=$TIMEOUT_MS

echo "Running the full suite under ThreadSanitizer (--all, testlet deadline ${TIMEOUT_MS}ms)..."

# The suite runs under a wall clock of its own: a run that misses it is killed, and the child
# testlets die with it through their parent watchdog, so an interrupted run cannot leave
# spinning orphans behind.
SUITE_TIMEOUT_SECS=${HBE_SUITE_TIMEOUT_SECS:-3600}
"$BIN" --adopt --all >"$LOG" 2>&1 &
SUITE_PID=$!

while kill -0 "$SUITE_PID" 2>/dev/null && (( SECONDS < SUITE_TIMEOUT_SECS )); do
	sleep 5
done

RC=0
if kill -0 "$SUITE_PID" 2>/dev/null; then
	echo "The suite exceeded its ${SUITE_TIMEOUT_SECS}s wall clock; it was killed."
	kill -9 "$SUITE_PID" 2>/dev/null
	wait "$SUITE_PID" 2>/dev/null
	RC=124
else
	wait "$SUITE_PID"
	RC=$?
fi

# The children's output reaches this process only through the session log (the runner drains
# it there), so the sanitizer's findings are read from the newest session log, with the
# captured stdout as the fallback.
TMPDIR_EFF="${TMPDIR:-/tmp}"
SESSION=$(ls -dt "$TMPDIR_EFF"/hbe-console-*/log 2>/dev/null | head -1)
RACES=$(cat "$SESSION" "$LOG" 2>/dev/null | grep -c "WARNING: ThreadSanitizer" || true)
TIMEOUTS=$(cat "$SESSION" "$LOG" 2>/dev/null | grep -c "TIMEOUT (killed past its deadline)" || true)

if [[ $RACES -gt 0 ]]; then
	echo "ThreadSanitizer reported $RACES warning(s). First findings:"
	grep -B1 -A12 -m3 "WARNING: ThreadSanitizer" "$LOG" | sed 's/^/    /'
fi

if [[ $TIMEOUTS -gt 0 ]]; then
	echo "$TIMEOUTS testlet(s) hit the raised deadline under the sanitizer:"
	grep "TIMEOUT (killed past its deadline)" "$LOG" | head -10 | sed 's/^/    /'
fi

if [[ $RC -ne 0 ]]; then
	echo "The suite exited $RC. Last lines:"
	tail -5 "$LOG" | sed 's/^/    /'
fi

if [[ $RACES -gt 0 || $TIMEOUTS -gt 0 || $RC -ne 0 ]]; then
	echo "Full log: $LOG"
	exit 1
fi

tail -1 "$LOG"
echo "No ThreadSanitizer findings. Full log: $LOG"
exit 0
