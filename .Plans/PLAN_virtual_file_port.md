# PLAN — VirtualFile concept ported from hsedit into the engine

Status: **DRAFT v3 — awaiting owner approval**

Source concept: `~/atelier/hsedit/src/system/VirtualFile.h` — chunked storage, lazy loading, LRU
caching. The engine ports the **concept**, not the code. The engine version is **read-only with
no write path**: the first consumer is log history access, where the file is append-only and the
console never writes it. Dirty tracking, flush and write-through are therefore dropped from the
port entirely.

## 1. Goal

Open large files without loading them whole: content is split into fixed-size chunks, loaded on
demand, kept under a memory ceiling by LRU eviction. Phase 2 adds a text layer with a lazy line
index for the log use case, where the file is monotonic append-only.

## 2. Design decisions

| # | Decision | Choice |
| --- | --- | --- |
| D1 | Module | `Engine/Resource/` — the engine's file-content layer. |
| D2 | Name | `VirtualFile` — the concept's name in hsedit; the engine's virtual-memory work lives in `OS::Memory` under different types. |
| D3 | Read-only | No Write, no Flush, no dirty state. The cache holds only clean chunks. If a future consumer needs mutation, that is a separate plan. |
| D3a | Not log-only | The layer is general. The log use case is served, but change detection and invalidation are core: an external writer may edit the file in place. |
| D4 | Chunk policy | Fixed chunk size, default 4 KiB; cache ceiling default 16 MiB. A chunk's content never changes once loaded — the file is append-only, so only its valid-byte extent can grow. |
| D5 | Partial tail chunk | The last chunk may hold fewer bytes than its size; the chunk tracks its valid-byte extent, and an append fills the rest of the cached buffer without invalidating it. |
| D6 | Eviction | LRU over loaded chunks; a chunk evicted is simply dropped (clean), reloaded on the next touch. |
| D6a | Change detection | `Refresh()` compares size and modification time (nanosecond resolution on all three platforms). Unchanged: no-op. Shrunk: rebuild the chunk table and drop everything. Otherwise: advance the change epoch and mark every loaded chunk suspect — not dropped. |
| D6b | Lazy revalidation | A suspect chunk touched by a read is re-read from the file and compared. Identical: the suspect mark clears and the cache entry stays. Different: the buffer is replaced. Cost: one re-read per touched chunk per change epoch — unchanged chunks survive, changed chunks refresh. |
| D6c | Refresh policy | `ERefreshPolicy::VerifyChunks` (default) — D6a/D6b as stated. `ERefreshPolicy::AssumeAppend` — growth only extends the table and the tail extent, no verification; for append-only producers such as the session log, where per-epoch re-comparison would be wasted work. |
| D7 | Types | Engine types throughout: `hbe::String` for paths, `hbe::HVector`/`hbe::Deque` for tables, `OS::FileHandle` + `OS::Read` for I/O, the engine allocators for chunk storage. |
| D8 | Concurrency | Not thread-safe in phase 1 (matches hsedit); a thread-safe wrapper is a later decision. |
| D9 | Error model | OSAL convention: `false`/failure enum + logger warning, no exceptions. |
| D10 | Truncation | Only the console itself truncates (on `run`), and it already closes and reopens — a full reset, no invalidation machinery needed. |

## 3. API surface (proposal)

### Phase 1 — VirtualFile (read-only chunked reader)

| Entry | Contract |
| --- | --- |
| `VirtualFile` | Move-only; opens a file with a chunk and cache configuration; the destructor closes the handle; no flush (read-only). |
| `bool VirtualFile::Open(const String& path, std::size_t chunkBytes, std::size_t cacheBytes)` | Opens; builds the chunk table from the file size; empty table for an empty file. |
| `std::size_t VirtualFile::Read(std::size_t offset, void* outBuffer, std::size_t bytes)` | Reads across chunk boundaries; loads missing chunks on demand; answers bytes actually read (short at EOF). |
| `std::size_t VirtualFile::Refresh(ERefreshPolicy policy)` | Re-reads size and modification time. Unchanged: no-op. Shrunk: table rebuild, cache drop. Grown or edited: per policy — VerifyChunks marks loaded chunks suspect (lazy revalidation on touch, D6b); AssumeAppend extends without verification. Answers the new size. |
| `std::size_t VirtualFile::GetSize() const` | The size as last seen by Open/Refresh. |
| `std::size_t VirtualFile::GetLoadedBytes() const` | The current cache footprint — the test hook for eviction. |

### Phase 2 — VirtualTextFile (lazy line index over an append-only file)

| Entry | Contract |
| --- | --- |
| `VirtualTextFile` | Wraps a `VirtualFile`; maintains a lazy line-offset index over a monotonic append-only file. |
| `std::size_t VirtualTextFile::GetLineCount()` | Lines discovered so far; grows as Refresh discovers new newlines. |
| `std::size_t VirtualTextFile::GetLineOffset(std::size_t line)` | The byte offset of a discovered line; scanning happens only up to the highest line ever requested. |
| `std::size_t VirtualTextFile::ReadLine(std::size_t line, void* outBuffer, std::size_t bytes)` | One line's bytes without its newline. |
| `std::size_t VirtualTextFile::GetPendingTailLine()` | The byte offset of the trailing partial line, or an invalid marker when the file ends with a newline; the offset resolves when an append completes the line. |

### Phase 3 — console history integration

The console's scrollback reads history through a `VirtualTextFile` over the session log, so the
user can scroll to the very beginning of a large log with only a few chunks resident. The live
tail stays on the existing adaptive `TailFile` loop. On `run` (truncate) the console resets
both as it already resets the tail.

## 4. Work items

1. Phase 1: `Engine/Resource/VirtualFile.h/.cpp`; `VirtualFileTest` — chunk-boundary reads, lazy load (one chunk on first touch), LRU eviction under the ceiling, partial tail chunk extent growth after Refresh, short read at EOF, in-place edit detected through the suspect/revalidate path (unchanged chunk survives, edited chunk refreshes), shrink rebuild.
2. Phase 2: `Engine/Resource/VirtualTextFile.h/.cpp`; `VirtualTextFileTest` — lazy line discovery, append growing the index, pending tail line resolution, line reads across chunk boundaries.
3. Phase 3: console scrollback through `VirtualTextFile`; the tail loop unchanged.
4. Docs: class pages + per-method pages under `docs/Resource/`, module index rows.
5. Standards gates and the three-configuration build.

## 5. Out of scope

- Write support of any kind (D3) — no mutation, no flush, no editor-grade layer.
- Memory-mapped chunks (`OS::MapMemory` is the natural upgrade; phase 1 keeps read I/O).
- A read-ahead policy beyond the LRU's natural behaviour.
