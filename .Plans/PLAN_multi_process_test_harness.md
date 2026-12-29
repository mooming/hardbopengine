# PLAN — Multi-Process Testlets (runner per testlet)

Status: **Implemented** — the multi-process runner landed 2026-12-26 (JOURNAL.md): one child per
testlet, hardware-thread parallelism with sole-machine testlets, a per-testlet deadline with kill
and reap, and pipe capture. This draft predates the build and stands as the design record.

## 1. Goal

The test suite stops running testlets in the runner's own process. A **runner** mode inside
`EngineTest` spawns **one child process per testlet**, runs up to **N children in parallel**
(N = the machine's hardware thread count), enforces a timeout per child, kills hung children,
captures their output through pipes, and aggregates the results. A hung or crashing testlet
no longer takes the whole suite down with it.

**Parallelism is per testlet.** Each testlet declares whether it may run beside others or
demands the sole machine — performance testlets and multi-thread testlets that measure or
tune concurrency must not be disturbed by neighbours and declare themselves sole.

## 2. What already exists (no rework needed)

| Piece | State |
| --- | --- |
| `OS::Process` — `Spawn`/`WaitForExit(slice)`/`Kill`/`Detach`, move-only ownership | done, 3 platforms |
| `OS::CreatePipe` (read end + write end) | done |
| `ProcessSpawnDesc` — per-stream `FileHandle`, invalid handle = inherit | done |
| `--testlet <index>` selection (engine-side, runs selected testlets in-process) | done |
| Console/session protocol (`log`, `pick.result`, `done`, `stop`, parent-death watch) | done |

## 3. Architecture

```
EngineTest --all   (runner, inside the existing console session)
  scheduler over the selected testlets, in registration order:
      parallel-eligible testlet  -> start a child while running < N (N = hardware threads)
      sole testlet               -> wait for every running child, then start it alone
      pipe(out) + pipe(err) per child      caller creates, caller closes write ends after spawn
      child: EngineTest --child-testlet N  (internal flag, no console, no session files)
      poll loop: drain every running child's pipes -> WaitForExit(0) each -> 50 ms sleep
      deadline (16 s default, per-child): Kill -> reap -> final drain -> record TIMEOUT
  aggregate: pass / fail / timeout / spawn-failure counts -> existing summary line
  child exit code 0 = pass, non-zero = fail; drained output appended to the session log,
  each line tagged with the testlet label so parallel children's output stays readable
```

The runner executes **inside the current parent process**, after engine init and after the
picker has answered — the console window, session directory and summary-line behaviour stay
exactly as they are. The runner is single-threaded: it polls the running children (non-blocking
`WaitForExit(0)` + pipe drains), so no runner-side threads are needed. The suite task chain
(`ScheduleSuiteOnBaseStream`, `RunTestletTask`, `ReportAndShutDownTask`) is removed.

### Child mode — `--child-testlet <N>`

Internal flag (like `--console`/`--adopt`). A child:

1. is marked internal — it never spawns a console window, never writes session files;
2. initialises the engine;
3. selects exactly testlet N, runs it through the existing single-testlet machinery;
4. exits 0 when the testlet passed, 1 otherwise (failures already print to stderr).

The existing `--testlet N` (user-facing selection inside a normal run) is **kept**; the child
mode is separate so the runner never re-enters console/session logic.

## 4. Design decisions

| # | Decision | Choice |
| --- | --- | --- |
| D1 | Isolation granularity | one child per testlet (~447 short-lived processes) |
| D2 | Spawn mechanism | re-exec the same binary, `--child-testlet <N>` |
| D3 | Runner location | runner mode inside `EngineTest`, after picker, before suite |
| D4 | Platforms | code on all three; verified macOS + Linux here, Windows by the owner on the Windows PC |
| D5 | In-process suite path | removed — the runner loop replaces the task chain |
| D6 | Timeout | 16 s default per testlet; per-testlet override via a table in `TestEnv` (empty at first, mechanism only) |
| D7 | Child output | pipe-first: runner drains both pipes into the session log, lines tagged with the testlet label |
| D8 | **Parallelism** | up to N children at once, N = hardware thread count; sole testlets wait until the machine is empty |
| D9 | **Parallel attribute** | per testlet: `AddTest(name, testCase)` gains a sole-run form — testlets that measure timing or drive multi-thread concurrency register as sole |
| D10 | **Fault injection** | a `RunnerFaultTest` collection with an abort testlet and a hang testlet; the runner must record a crash as a failure and kill the hang at its timeout, and the suite proves both on every run |
| D11 | **Expected outcomes** | a fault testlet declares its expected outcome (crash / timeout); the runner counts it passed when the observed outcome matches, so the suite stays green and CI failures stay meaningful (owner-confirmed) |

**Owner-confirmed sole semantics (D8/D9):** a sole testlet drains every running parallel child
first, runs alone, and only then do parallel children start again.

### Scheduling rule (D8/D9 detail)

The selected testlets are visited in registration order. A parallel-eligible testlet starts a
child whenever fewer than N children run. A sole testlet **blocks**: the runner waits for all
running children to finish, then runs the sole testlet with no neighbour. Both kinds keep their
relative order, so the session log reads in registration order apart from the interleaved lines
of concurrent children.

### Fault-injection testlets (D10 detail)

| Testlet | Behaviour | Runner answer |
| --- | --- | --- |
| `RunnerFaultTest` TC0 — abort | calls `abort()` — the child dies abnormally | recorded as FAIL (abnormal exit) |
| `RunnerFaultTest` TC1 — hang | sleeps forever | killed at its timeout, recorded as TIMEOUT (a failure) |

The hang testlet carries a short timeout override (2 s, through the D6 table) so every suite
run proves the kill without paying the full 16 s default. Both run as ordinary children —
separate processes, no shared state, parallel-eligible. Because every execution path goes
through the runner (section 3), these testlets can never take the runner process down:
running them by hand (`--testlet <index>`, `--collection RunnerFaultTest`) is safe too.

### Risks and stated answers

- **447 engine initialisations.** Each child pays `Engine::Initialize`; parallelism offsets the
  wall time. Measured cost will be reported after the first full run; a fast-path that skips
  optional subsystems stays out of scope unless the number is unacceptable.
- **Sole testlets starve parallel ones?** No — order is preserved; a sole testlet merely acts
  as a barrier in the schedule.
- **Timing tests inside parallel children.** Testlets that care declare sole (D9); the default
  is parallel-eligible so the common case pays no wait.
- **Windows verification.** The owner owns the Windows side (handover recorded in JOURNAL);
  this plan's Windows gate is "compiles clean, owner runs it".
- **Nested process limits.** `OSProcessTest`'s self-spawn TC3 already proves nesting works.

## 5. Work items

1. **Testlet parallel attribute** — `TestCollection::AddTest` gains a sole-run overload
   (`AddTest(name, EScheduling::Sole, testCase)` shape decided at implementation); `TestEnv`
   records the attribute per testlet next to the labels. Existing testlets default to
   parallel-eligible; timing/multi-thread testlets (TaskSystem delivery chains, the
   ring-buffer perf testlets, `OSProcessTest` TC3 self-spawn probe, the bagel-problem
   testlets) are marked sole in the same pass.
2. **TestMain.cpp** — `--child-testlet <N>` parsing and the child path (no session, no
   console, run one testlet, exit with its result); replace the suite chain call with the
   runner loop.
3. **Runner scheduler** (inline in TestMain while small): the registration-order loop of
   section 3 — start/track up to N children, sole barrier, pipe drain, 16 s deadline,
   kill+reap, aggregate counts, tagged session-log output. **Every execution path — suite,
   `--collection`, `--testlet` — drives through the runner**, so fault testlets are safe
   everywhere.
4. **TestEnv** — remove the suite-chain machinery made dead by D5 (`testletRunCounts` repeat
   detection stays only if still meaningful; checked during implementation).
5. **Timeout override table** — per-testlet timeout map in `TestEnv`, default 16 s; the hang
   testlet overrides to 2 s.
6. **RunnerFaultTest** — the abort and hang testlets of D10, registered in
   `UnitTestCollection.cpp` next to the other collections.
7. **Standards + docs** — comment-free code from the start, API-reference pointers where the
   engine gains entries (`EScheduling`, the `AddTest` overload), journal entry.
8. **Verification** — build Dev; full run locally (447+2 children, parallel); the run proves
   the fault paths itself (TC0 fail, TC1 timeout); a sole testlet mid-suite proves the
   barrier; standards scripts clean.

## 6. Out of scope

- CI changes beyond what the runner forces (Windows diagnosis stays as handed over).
- Parallelism across testlets (sequential children only, for deterministic output).