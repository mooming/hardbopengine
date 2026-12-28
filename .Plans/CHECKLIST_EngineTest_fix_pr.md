# Checklist — EngineTest run, fixes, PR, review loop

Directive (owner, 2026-11-20): "Execute EngineTest and fix all errors and failures. Create a PR
for your changes, and then, review and address iteration loop until reviewers find nothing."

Branch: `fix/windows-verification`, rebased onto origin/master (78ceaa9) this session.

- [x] Fetch and rebase onto master (JOURNAL.md conflict resolved; 16:20 heading rejoined to its body)
- [x] Align Tools/MakeBuild submodule to recorded pointer (bab4d73); delete stray `nul`
- [x] Build EngineTest (Dev) from a vcvars prompt via build.bat — 159/159, exit 0
- [x] Run EngineTest, capture full log (build/EngineTest-Dev-run1.log)
- [x] Triage every error/failure; fix; re-run until exit 0
      - One failing collection: RingBufferTest TC8.A (stalled at 1992/8000, fuse jammed)
      - ASan repro (build/repro) proved the failure class: producers burning the shared
        refusal budget while fuse-spinning, release-store hazard clears never joining the
        retirement scan's total order, and a stale chainRoot naming freed memory
      - Fixes: lock-free fuse pre-check, seq_cst hazard clear, chainRoot cleared on root
        retirement, TC8 producers exit on the consumer's stall flag
      - EngineTest Dev: exit 0, 68/68 collections, 435/435 testlets — three consecutive runs
- [x] Commit fixes (atomic, message per house style) — seven commits, 7adb74b..00529bf
- [x] Push branch (force-push: history diverged at the regroup) and open PR to master
- [x] Review loop: standards scripts, diff self-review, build gate (Debug/Dev/Release), docs
      coverage — iterate until a full pass finds nothing
      - check.sh --staged --test: grep rule failures 0, build gate PASS 12/12, EngineTest
        68/68 in all three configurations, docs coverage 0 missing, html validity 991 pages
        0 problems, quoted blocks 0 stale
      - Gate findings fixed en route: the exemplar's clang pragmas under MSVC /WX; the
        windows.h include order vs clang-format's sort (IncludeCategories priority); four
        Windows-path/encoding/arg-length harness bugs in comments.py, layout.py, htmlcheck.py;
        two stale quoted code blocks (PerlinNoise grad, FileHandle GetFileSize)
      - Review pass 2 (diff self-review): the reference pages still described the deleted
        deferred-list mechanism in five places (index rows, coverage note, two examples, the
        fixed-ring design comparison) — rewritten; retireblock.html records the chainRoot
        clear; every Signature section re-proven verbatim against the header (16/16);
        docs_pass.py opens with an explicit encoding
      - Cross-platform: WSL Ubuntu (g++ 15.2) builds 159/159 and EngineTest passes all 68
        collections; no caller of the removed API remains tree-wide
      - EngineTest Dev green a fourth consecutive time after the doc commits
      - Remaining backlog: OSAL Intrinsic.h headers are macro-only, so the member-layout pass
        skips them ("no namespace and no declared name") — inherent to the files, pre-existing
- [x] Update this checklist and JOURNAL.md; commit
- [x] Regroup the PR's commits (12 → 9) after review: the reference-page repairs folded into the
      container fix, docs_pass.py's encoding fix into the tools commit, the three journal entries
      into one; tree byte-identical to the reviewed state outside the journal (backup:
      backup/pre-regroup-2026-11-20b); re-lint green; force-pushed
- [x] Name the CPUID constants as file-scope `constexpr` values (ISA-defined, identical on every
      hardware that runs Windows; the TSC rate itself is read at runtime, never hardcoded); re-prove the
      rate with a third independent path (direct RDTSC: 2,918,404,223 Hz against CPUID's 2,918,400,000)
- [x] Root-cause the tight-fuse test's 2-of-3 flake: `sleep_for(2us)` is one 15.4 ms timer quantum when
      the raised resolution does not hold (Windows 11 coalesces it by power state), so the 8 s deadline
      fired on slow but healthy progress; both sparse-chain testlets now pace with a CPU-bound spin and
      stall only on two seconds of zero delivery progress
- [x] Add the CPU-time reader's own verification: the charge stays inside the wall clock (catches a rate
      too low or too high) and four times the work charges four times the time (catches a rate that
      changes between calls); four consecutive Dev runs green, full gate PASS 12/12
- [x] Address the owner's two review comments on fix(osal): the cycle rate now comes from CPUID 0x15
      (the invariant-TSC constant, proven uniform across the machine's P-cores and E-cores), the
      calibration is the fallback only, every Windows call on it is checked, and a failed calibration
      answers the fail-open zero charge; full gate re-run green; replies posted in both threads
- [x] Remove the WSL build's foreign artifacts from the Windows build tree (the Linux ELF and .a
      libraries that made the gate read "binary not built")
- [x] Regroup the branch's thirty-one commits into three, one per subsystem, tree byte-identical to the
      fully reviewed pre-regroup state (backup: backup/pre-regroup-pr28-3commits); verify and force-push
      so PR #28 carries the address round; reset the stale local master's two superseded drafts to
      origin/master (backup: backup/master-drafts-2026-11-20); delete the stray vc140.pdb
- [x] Rename the fuse vocabulary to chain-growth refusal (refactor(container), b27bb35): the counter, getter, page
      (getfuserefusalcount.html -> getchaingrowthrefusalcount.html), test titles, log strings, EPushResult page, module
      index and both design documents; no behaviour change
- [x] Add the UnlimitedBlocks tag constructor (feat(container), a09854b): public tag constant delegates with the largest
      size_t as the limit; allocation-failure refusals now count; a testlet proves unlimited growth never refuses where a
      limited one does; the constant's member-order waiver recorded in the design document; EngineTest 68/68 x3, build gate
      PASS 12/12, staged lint and doc gates 0; push and PR body text handed to the owner
- [x] Make the unlimited mode the constructor's default (feat(container), 44e33e6): inMaxBlocks defaults to the private
      UnlimitedBlockCount sentinel shared with the tag constructor's delegation; a testlet proves a default queue passes the old
      64-block bound (300 values, 4-slot blocks, FIFO intact); constructors page, class page and design row 5 carry the new
      default; EngineTest 68/68 x3, build gate PASS 12/12, staged gates 0; push awaits the owner's approval
- [x] Rebase the branch onto the merged master (origin/master 0be985c6): PR #28's content had landed there rewritten
      (growth-limit-hit naming, counters guarded behind TEST_ENABLED), so the first five branch commits dropped and the six
      remaining replay with the chain-growth vocabulary the journal records; the counters' guards come off to match their
      public reference pages; conflicts resolved onto master's newer chrome, noexcept work and search index
      (backups: backup/fix-windows-verification-2026-12-15, backup/pre-reorder-3)
- [x] Fix master's own WindowsThread.cpp under MSVC (fix(osal)): the merged cycle-rate rewrite used ReturnValueIf with no
      provider include and closed a brace no construct opens; both defects hide on Linux, where PLATFORM_WINDOWS=0 compiles
      the whole file out. Superseded by the second rebase: master fixed the same defects byte-identically (ab4165fe and the
      CommonMacros include), so the commit dropped
- [x] Rebase onto the advanced master (origin/master 62b8d741, +55 commits: console, Resource virtual file, OS::Process,
      multi-process runner, CI): fix(osal) dropped as fixed upstream; the 12-26 journal entry slotted between master's 09:30
      and 07:00 records; search index rebuilt (1713 pages, fresh); gate re-run on the rebased tree; backup:
      backup/fix-windows-verification-pre-62b8d741
- [x] Push the branch and hand the PR title, body and compare URL to the owner (master is never pushed)
- [x] Carry master's TestMain.cpp Windows build fix (fix(test), the PR's first commit): the _O_* flags need
      <fcntl.h> and /WX turns the _open C4996 into an error; _sopen_s with _SH_DENYNO follows the freopen_s
      precedent. Gate: RingBufferTest + RingBufferPerfTest 15/15 in Debug/Dev/Release; the full suite is
      blocked by master-side runner defects (OSProcessTest TC2 child failure, tally race, lingering exit)
      where the branch has zero diff
- [x] Fix OSProcessTest TC2 on this branch (fix(osal)): the canonical lookup cannot see bare names like
      "cmd" - Spawn falls back to SearchPathW with an explicit .exe when the name has no extension (probe:
      SearchPathW appends nothing on its own) and canonicalizes the result. OSProcessTest 4/4 through the
      runner in Debug; spawn.html's contract gained the search fallback. Remaining master-side defects:
      the tally race and the lingering exit
- [x] Fix master's OS::Network Windows build (fix(osal), the branch's first commit): WIN32_LEAN_AND_MEAN
      before windows.h in WindowsIntrinsic.h - the winsock.h/winsock2.h AF_* collision failed ws2def.h
      under /WX - and ToString().c_str() at the three endpoint warnings matching the Linux/OSX twins
      (hbe::String converted to both const char* and StaticString, operator<< ambiguous). History
      reordered so this fix leads: every intermediate commit builds again. Gate: Debug/Dev/Release
      build, OSProcessTest 4/4 + RingBuffer collections 15/15
- [x] Full suite green (fix(osal)): Windows' SO_RCVTIMEO expiry surfaces as WSAETIMEDOUT, which the receive
      mapping filed under Failed; the contract promises WouldBlock and the Linux twin maps EAGAIN the same
      way. WSAETIMEDOUT joined the WouldBlock set in Receive and ReceiveFrom. Full suite 469/469 testlets,
      73/73 collections, in Debug and Release. Remaining runner defects: the tally race (cosmetic in this
      run) and the lingering exit
- [x] Lingering exit fixed (fix(console)): the console viewer child never closed because FileNameOf
      returned the whole path under the unsigned Index ("last = -1" wrapped to IndexMax, "last < 0"
      never true), so watchedPid parsed as 0 and the stop-file check never fired; windows-only, linux
      paths carry '/'. Owner chose separator standardization: backslashes become slashes before
      naming. Full suite 469/469 in Debug and Release; zero EngineTest processes left. Tally race
      retired (a one-testlet child cannot complete a collection tally by design; Running Time is
      pre-rewrite). Known remaining: 3 pre-existing blank-line findings in ConsoleApp.cpp.
