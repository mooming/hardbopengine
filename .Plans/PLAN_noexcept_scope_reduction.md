# Plan: Reduce the noexcept rule to where it is effective

## Motivation
The owner questioned whether blanket `noexcept` is noise. Experiments (clang ARM64, -O2,
/tmp/noexcept_test) proved:
- unwind tables are emitted with or without noexcept (tables are NOT the saving);
- a noexcept function with destructible locals keeps its landing pad (cleanup becomes terminate);
- the real codegen saving lands at CALL SITES: caller with destructible locals calling a
  noexcept callee = 18 lines / no landing pad vs 33 lines / cleanup pad for a may-throw callee;
- container move selection (move_if_noexcept) is the one semantic, load-bearing effect.

## Scope categories (the rule being written)
1. KEEP: move constructors, move assignment, swap, delete, operators used by containers —
   semantic requirement.
2. KEEP: leaf functions called from noexcept contexts — pays off at the caller.
3. REMOVE: noexcept on functions that may throw transitively (user callbacks, std APIs that
   throw non-allocation exceptions, thread creation). Zero benefit (pad is emitted anyway),
   real terminate risk. This is the noise.

## Engine-specific fact that bounds category 3
The engine is exception-free by design: the global allocation funnel aborts instead of
throwing bad_alloc (Engine/Memory/GlobalAllocation.cpp:93). So allocation is NOT a throw
source. Remaining throw sources: user-supplied callables (task runnables, callbacks),
std::thread construction (throws std::system_error), std::filesystem / stoi / regex /
call_once / dynamic_cast-on-reference.

## Steps
1. [x] Rewrite the noexcept bullet in docs/CodingStandards.md with the three categories,
   the call-site rationale, and the corrected unwind-table claim.
2. [x] Audit all noexcept sites: grep the throw-capable patterns, map to enclosing
   noexcept functions, classify keep/remove.
3. [x] Present the violation list to the owner before editing any source.
4. [x] Apply targeted removals, run hb-standards gates, build all three configurations,
   run EngineTest.
5. [x] Commit; JOURNAL.md entry.

Status: **landed** — the guideline rewrite and the targeted removals are in master
(`d2864c05` "Scope noexcept to where the mark pays", the standard's noexcept bullet at
`docs/CodingStandards.md`); this checklist's last box predates the landing and is closed now
(2026-12-30).

## Verification
- Build Dev/Debug/Release, EngineTest green.
- For each removed noexcept: the site is in the reviewed violation list.
- No removal in categories 1 or 2.

## Outcome (2026-12-19)

- Six sites lost noexcept (WorkItem::Run, TaskStream::Start/Update/FireAbandonedNotice, TaskSystem::Update, ConfigFile::ForEach).
- RunLoop and the Logger::Out family kept the mark, with the reasons documented.
- Eleven containers gained static_assert element contracts (move-construct, move-assign, destroy, default-construct);
  copy, emplace-construction and functor requirements are documented-only (infeasible to assert: std::basic_string copy and
  std::less/std::equal_to are formally non-nothrow yet cannot throw under the abort-on-alloc model).
- docs/CodingStandards.md rule rewritten; TextBuffer exemplar corrected (allocation is not a throw source).
- New design doc docs/design/ContainerNoexceptElements_Design.html; 23 pages updated/validated.
- Gate: build PASS 12/12, EngineTest 68/68 x3; my 21 files clean (layout 0, includes 0, blank-lines 0).
