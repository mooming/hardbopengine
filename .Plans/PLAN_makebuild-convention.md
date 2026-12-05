# PLAN: MakeBuild writes convention-compliant CMakeLists

## Trigger
Owner: "makebuild 가 cmakelist를 작성하도록 규약에 맞게 수정해줘".
Hand edits to generated CMakeLists (example targets, UNIX guard, C standard)
live outside the generator's vocabulary — the next regeneration would delete
them quietly (docs/BuildSystem.md: "Anything typed into a generated file is
deleted on the next run").

## Convention the generator must express
1. Executable targets registered (buildType = Executable — already supported).
2. POSIX-only executables guarded: `if (UNIX) ... endif ()` around the target
   block — NOT expressible today.
3. C standard pinned for C modules: `set (CMAKE_C_STANDARD 11)` — NOT
   expressible today (template only emits CMAKE_CXX_STANDARD from
   .project.config's cxxStandard).

## Changes
| File | Change |
|---|---|
| `Tools/MakeBuild/Application/MakeBuild/Module.{h,cpp}` | parse + expose `cStandard`, `platformGuard` module keys |
| `Tools/MakeBuild/Application/MakeBuild/CMakeLists.cpp` | emit C-standard line when key present; wrap Executable block in `if (<platformGuard>)` when key present |
| `Tools/MakeBuild/README.md` | document both options |
| `Examples/OSProcessPosixExamples/.module.config` | NEW: name, buildType=Executable, cStandard=11, platformGuard=UNIX — makes the folder a real submodule (its add_subdirectory then regenerates) |

Emission-neutrality rule: both keys default to empty → every existing
generated file must stay byte-identical.

## Verification
1. Rebuild makebuild; run its own test suite (`--test-run`).
2. `./generate_cmake_files.sh` → git diff shows ONLY expected files; OSAL
   header list auto-includes OSProcessSpawnDesc.h (scan-sorted).
3. 3 configs × 5 example targets build; run.sh PASS; tree configures.
4. Regenerate a SECOND time → git diff empty (docs' rule).
