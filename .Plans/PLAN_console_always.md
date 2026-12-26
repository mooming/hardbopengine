# PLAN: EngineTest always opens the console window

## Confirmed decisions (owner)

| # | Decision |
|---|---|
| 1 | The console window stays open after the parent exits; `run` in the console spawns a new session (new parent + its own console window). |
| 2 | The picker timeout is 5 seconds. No selection in 5 seconds runs the whole suite. |
| 3 | The parent window keeps exactly one final summary line; everything else is silent and streams into the console window. |

## Structure

```
EngineTest [args]                      (parent terminal, stays mostly silent)
    |-- --console given? -> this IS the child: ConsoleApp runs here, done.
    |-- --consoledemo given? -> demo in this terminal, no console child.
    |-- else: create session dir $TMPDIR/hbe-console/
    |         spawn console child (new terminal window):
    |           macOS   /usr/bin/open -a Terminal /tmp/hbe-console-session.sh
    |           Linux   x-terminal-emulator -e  (fallback xterm -e)
    |           Windows self --console with CREATE_NEW_CONSOLE
    |         child args: --console [--pick]
    |         --pick added iff no selection and not --all
    |         spawn failed? -> legacy fallback: log to own stdout, picker in own terminal
    |-- console child up: dup+freopen stdout/stderr -> session log (parent silent)
    |-- needsPick: poll pick.result up to ~6s
    |     indices -> select; "cancel" -> exit 0; missing -> treat as all
    |-- run suite
    |-- write done (first line = exit code)
    `-- print one summary line to the ORIGINAL stdout, return code
```

Child console window: picker first (5 s countdown, existing TestSelector UI, auto-all),
writes pick.result (`all` | `cancel` | one index per line), then the streaming log view.
Watches the session `done` file instead of a child process; on done it appends the
outcome and stays open. `run <args>` spawns a fresh session. `list/tab/clear/help/quit`
unchanged.

## Files touched

| File | Change |
|---|---|
| Engine/OSAL/OSProcessSpawnDesc.h | `newConsole` flag (default false) |
| Engine/OSAL/WindowsProcess.cpp | CREATE_NEW_CONSOLE when newConsole |
| Applications/EngineTest/TestMain.cpp | parent/child restructure, dup/freopen, done file, summary line |
| Applications/EngineTest/ConsoleApp.cpp/.h | session dir paths, parent watch via done file, run = new session spawn |
| Applications/EngineTest/TestSelector.cpp | AutoRunWait 10 s -> 5 s |

## Session protocol ($TMPDIR/hbe-console/, single instance by design in v1)

| File | Writer | Reader |
|---|---|---|
| log | parent (freopen) | child (tail) |
| pick.result | child (one index per line, or `all`/`cancel`) | parent (poll <= 6 s) |
| done | parent at exit (line 1 = exit code) | child (poll each tick) |

## Verification

1. Local suite still green (70/447).
2. PTY A: parent with `HBE_CONSOLE_DIRECT=1` (child spawned without a terminal wrapper) -
   parent PTY shows only the summary line; done file written; child exits.
3. PTY B: child `--console --pick` under a sized PTY - picker renders, 5 s auto-all,
   pick.result written, log view starts, q quits.
4. Real run on this Mac: bare `EngineTest` opens the Terminal picker window; parent PTY
   silent except the summary; console window stays open.
5. CI safety: Linux CI has no terminal emulator -> spawn fails -> legacy fallback; Windows
   CI spawns the child console which times out to all after 5 s.
