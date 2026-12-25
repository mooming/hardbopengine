# PLAN: Config headers review fixes

Branch: `mp-testlet` (updates PR #29). Owner approved: fix all findings; macros overridable;
implement `GetMaxSystemMemoryTarget`; Vulkan CMake migration deferred (MakeBuild-owned).

## Findings being fixed

| ID | Fix |
|----|-----|
| B1 | Every feature macro in `BuildConfig.h` gets the `#if !defined` guard pattern so CMake or the command line can override |
| B2 | Partial: `VULKAN_SDK` overridable + continuation formatting fixed. Full CMake move is a MakeBuild task, out of scope here |
| B3 | `#error` message states the real cause: unsupported compiler, none of `__linux__` / `__APPLE__` / `_WIN32` |
| B4 | `RIGHT_HANDED_COORDINATE` becomes `1`/`0`, tested with `#if`; consumers updated |
| B5 | Escalating tab indentation in the `__has_include` block fixed |
| E1 | `DefaultAlign` keys to `__STDCPP_DEFAULT_NEW_ALIGNMENT__` |
| E2 | Dead static_assert deleted; level-shift intent documented in the EngineConfig page |
| E3 | `OS::GetPhysicalMemorySize` added to OSAL (Linux `sysconf(_SC_PHYS_PAGES)`, macOS `sysctl hw.memsize`, Windows `GlobalMemoryStatusEx`); `GetMaxSystemMemoryTarget` defined in `EngineConfig.cpp` |
| E4 | `<cstdio>` removed, `<cstddef>` added |
| E5 | Byte/size constants typed `size_t` where use sites allow |
| E6 | Namespace-scope `static constexpr` → `inline constexpr` |
| E7 | Log-knob boundary table (feature switches vs tuning values) added to the docs pages |

## Verification

- `comments.py`, `blank_lines.py`, `includes.py`, `layout.py` on touched files
- `docs_coverage.py check Config` and `check OSAL`, `docs_methods.py`, `htmlcheck.py`, `quoted_blocks.py`
- Three-configuration build gate (`gate.sh --all --test`), `GATE_EXIT=0`
- Tree diff review before commit; no push without approval

## Out of scope

- Vulkan SDK detection moving to CMake/MakeBuild (owner: separate task)
- `MemCapacity` deriving from `GetMaxSystemMemoryTarget` at runtime (constexpr cannot call it; documented as the compiled-in fallback)
