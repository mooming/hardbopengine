# Plan: AtomicStackView ABA Closure via Tagged Head

## Problem

`AtomicStackView` is a Treiber stack. Its `next` links are atomic (commit 5aa59fdf), which closed the
stale-reader race, but the head itself is a bare pointer. The classic ABA window remains open:

1. Thread A loads `top = N` and reads `N->next = M`.
2. Thread B pops `N`, then `M`, then pushes `N` back — the head is again the pointer `N`, but its
   successor is no longer `M`.
3. Thread A's CAS `top: N -> M` succeeds, because the pointer alone cannot tell the two
   generations apart. The stack loses every node that followed `M`.

The recycled-node stress measures zero lost references, but that is luck at a nanosecond window,
not a closed contract. The decision recorded earlier deferred the fix because a 16-byte tagged head
looked like it would need `std::atomic`'s locked fallback on Windows.

## Facts verified on this machine (objdump, clang)

| Platform       | 128-bit CAS                    | How                                              |
| -------------- | ------------------------------ | ------------------------------------------------ |
| x86-64         | `cmpxchg16b`                   | `__atomic_compare_exchange_n` + `target("cx16")` |
| arm64 (macOS)  | `caspal` (ARMv8.1 LSE)         | `__atomic_compare_exchange_n`, no attribute      |
| MSVC x64       | `_InterlockedCompareExchange128` | `intrin.h`, always available on x64          |

No platform needs a lock fallback. The `is_always_lock_free` guarantee becomes a compile-time
static assertion instead of a runtime hope.

## Design

### 1. `Engine/OSAL/Atomic128.{h,cpp}` — the primitive

- `struct alignas(16) Atomic128 { std::uint64_t low; std::uint64_t high; }` — `low` carries the
  node pointer, `high` carries the tag. Little-endian by construction on all three targets; the
  numeric packing on GCC/Clang (`(high << 64) | low`) is endian-independent anyway.
- `Atomic128 AtomicLoad128(const volatile Atomic128&)` — acquire. A torn read is harmless by
  contract: the caller validates the value through the CAS, and a torn pair can only mismatch or
  accidentally equal the consistent current value.
- `bool AtomicCompareExchange128(volatile Atomic128& destination, Atomic128& expected, Atomic128 desired)`
  — strong CAS, acq_rel on success, acquire on failure; `expected` receives the current value.
- GCC/Clang implement both over `__uint128_t` through the `__atomic` builtins; the CAS carries
  `__attribute__((target("cx16")))` on x86-64 so no global build flag changes. The reinterpret
  casts ride a `may_alias` typedef, so the aliasing is deliberate, not UB.
- MSVC implements both over `_InterlockedCompareExchange128`, which updates the comparand buffer
  with the current value on failure — the same contract as the `__atomic` path.
- A `#error` guard closes the compiler matrix so an unimplemented compiler fails loudly.

### 2. `AtomicStackView` — tagged head

- The head becomes `Atomic128 head` holding `TaggedHead { T* node; std::uint64_t tag; }`.
- Every successful head change increments the tag. A CAS can only succeed against the exact
  (pointer, tag) pair it observed, so a node re-pushed between a reader's load and its CAS makes
  the reader's CAS fail. ABA is closed: a (pointer, tag) pair cannot recur before the 64-bit tag
  wraps, which is unreachable in practice — that wrap is the one honest caveat, documented.
- `Push` rewrites `newItem.next` after every failed CAS, as before. `Pop` reloads and re-reads
  `next` on every retry, returning null when the head is empty. `IsEmpty` unpacks the pointer.
- `next` stays `std::atomic<T*>`: a thread that loses the race still reads a link another thread
  is rewriting, and TSan must keep seeing that access as atomic.
- `static_assert(sizeof(TaggedHead) == 16)` pins the 64-bit assumption.

### 3. Tests

- New `Atomic128Test` collection: contended 128-bit CAS — two threads increment a 128-bit counter
  through CAS loops, the sum must be exact; plus single-thread expected-update-on-failure checks.
- The existing recycled-node stress stays as the stack's regression harness.

### 4. Documentation (hb-docs)

- New: `docs/OSAL/Atomic128/index.html`, `atomic-load-128.html`, `atomic-compare-exchange-128.html`.
- Revised: `docs/Container/AtomicStackView/{index,push,pop}.html` — the ABA window moves from
  "open, deliberately" to "closed by the tag", with the tag-wrap caveat and the 128-bit CAS
  requirement recorded.

## Verification

1. Build EngineTest in Dev, run `--all` (74 collections, 476 testlets).
2. Commit, then run `Scripts/run_tsan_suite.sh` (clean-worktree gate) — expect zero warnings; the
   16-byte atomic path must not trip TSan's unhandled-atomic path.
3. check.sh gates: clang-format, blank lines, includes, docs coverage, quoted blocks, build 12/12.
4. Cross-check codegen: cmpxchg16b / caspal present in the built objects.

## Out of scope

- Windows build verification (no MSVC here; the `_InterlockedCompareExchange128` path compiles on
  the next Windows pass — the `#error` guard and static asserts will surface any mismatch loudly).
- Any other container or allocator change; `next` stays as it is.
