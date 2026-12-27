# PLAN — VirtualFile concept ported from hsedit into the engine

Status: **IMPLEMENTED** — phase 1 (VirtualFile) and phase 2 (VirtualTextFile) are in the engine
with their test collections; phase 3 (console history and the scroll bar) shipped with them. The
chunking comparison that chose this design lives in .Plans/COMPARE_virtual_file_chunking.md.

Source concept: `~/atelier/hsedit/src/system/VirtualFile.h` — chunked storage, lazy loading, LRU
caching. The engine ports the **concept**, not the code. The engine version is **read-only with
no write path**: the first consumer is log history access, where the file is append-only and the
console never writes it. Dirty tracking, flush and write-through are therefore dropped from the
port entirely.

## 1. Goal

Open large files without loading them whole: content lives in variable-size chunks, loaded on
demand, kept under a memory ceiling by LRU eviction. The layer is writable (the original hsedit
design) and detects external file changes. Chunk size follows a ladder keyed to the file size,
and the chunk table rebuilds when the ladder step changes.

## 2. Design decisions

| # | Decision | Choice |
| --- | --- | --- |
| D1 | Module | `Engine/Resource/` — the engine's file-content layer. |
| D2 | Name | `VirtualFile` — the concept's name in hsedit; the engine's virtual-memory work lives in `OS::Memory` under different types. |
| D3 | Writable, as the original | `WriteAt(offset, data, length)` overwrites and extends; touched chunks are dirty; `Flush()` writes dirty chunks back (the original's `Sync`). Read-mostly consumers simply never call Write. |
| D3a | Not log-only | The layer is general. The log use case is one consumer; external change detection is core because another process may edit the file. |
| D4 | Variable-size chunks | A chunk starts at the configured chunk size. Growth: the last chunk extends while it stays at or under 2x the current chunk size, past that new chunks are created. Split: a chunk over 2x is cut in half and the table's start/end offsets update. No merge: a chunk that ends small stays small (the original has no merge). |
| D5 | Chunk-size ladder | The chunk size grows with the file size: 4K, 8K, 16K, 32K, 64K, 128K, 256K, 512K, 1M, 2M, 4M. Proposed rule: the smallest ladder value at or above `fileSize / 1024`, clamped to [4K, 4M] — the table then holds at most about a thousand chunks. When the computed step differs from the current one, the chunk table rebuilds at the new step and the cache drops. |
| D6 | LRU | Loaded chunks evict least-recently-used under the cache ceiling; `ChunkInfo` carries the previous/next links the original used. |
| D6a | External-change detection | `Refresh()` compares size and modification time (nanosecond resolution on all three platforms). Unchanged: no-op. Otherwise: recompute the ladder step; if the step changed, the size shrank, or the policy is VerifyChunks, rebuild the table and drop the cache; if the policy is AssumeAppend and the step is unchanged, extend the tail only. |
| D6b | Refresh policy | `ERefreshPolicy::VerifyChunks` (default) — any detected change rebuilds; safe for arbitrary external edits. `ERefreshPolicy::AssumeAppend` — growth within the same ladder step extends without a rebuild; for append-only producers such as the session log, where a rebuild per append would be wasted work. |
| D6c | Rebuild over revalidation | The original's philosophy: a rebuild is the answer to change, not per-chunk suspicion. No epoch or suspect machinery — simpler and correct; the cache re-warms through the LRU. |
| D7 | Types | Engine types throughout: `hbe::String` for paths, `hbe::HVector`/`hbe::Deque` for tables, `OS::FileHandle` + `OS::Read` for I/O, the engine allocators for chunk storage. |
| D8 | Concurrency | Not thread-safe in phase 1 (matches hsedit); a thread-safe wrapper is a later decision. |
| D9 | Error model | OSAL convention: `false`/failure enum + logger warning, no exceptions. |
| D10 | Truncation | Only the console itself truncates (on `run`), and it already closes and reopens — a full reset, no invalidation machinery needed. |

## 3. API surface (proposal)

### Phase 1 — VirtualFile (chunked, writable, ladder-aware)

| Entry | Contract |
| --- | --- |
| `VirtualFile` | Move-only; opens/creates a file with a chunk size and cache ceiling; the destructor flushes dirty chunks (the original's `Sync`). |
| `bool VirtualFile::Open(const String& path, std::size_t chunkBytes, std::size_t cacheBytes)` | Opens or creates; builds the chunk table at the ladder step for the file size. |
| `std::size_t VirtualFile::Read(std::size_t offset, void* outBuffer, std::size_t bytes)` | Reads across chunk boundaries; loads missing chunks on demand; answers bytes actually read (short at EOF). |
| `std::size_t VirtualFile::Write(std::size_t offset, const void* data, std::size_t bytes)` | Overwrites and extends; extends the last chunk while it stays at or under 2x, creates chunks past that; splits any chunk over 2x and updates the table's offsets; marks touched chunks dirty; evicts under the ceiling. |
| `bool VirtualFile::Flush()` | Writes every dirty chunk back to the file. |
| `std::size_t VirtualFile::Refresh(ERefreshPolicy policy)` | Detects external changes (size + modification time); extends or rebuilds per D6a; answers the new size. |
| `std::size_t VirtualFile::GetSize() const` | The logical file size. |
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

1. Phase 1: `Engine/Resource/VirtualFile.h/.cpp`; `VirtualFileTest` — chunk-boundary reads, lazy load, LRU eviction under the ceiling, Write extending and splitting at 2x with table offsets updated, Flush writing dirty chunks, the ladder step changing with file size and rebuilding the table, Refresh detecting an external edit and rebuilding, AssumeAppend extending without a rebuild, short read at EOF.
2. Phase 2: `Engine/Resource/VirtualTextFile.h/.cpp`; `VirtualTextFileTest` — lazy line discovery, append growing the index, pending tail line resolution, line reads across chunk boundaries.
3. Phase 3: console scrollback through `VirtualTextFile`; the tail loop unchanged.
4. Docs: class pages + per-method pages under `docs/Resource/`, module index rows.
5. Standards gates and the three-configuration build.

## 5. Out of scope

- Write support of any kind (D3) — no mutation, no flush, no editor-grade layer.
- Memory-mapped chunks (`OS::MapMemory` is the natural upgrade; phase 1 keeps read I/O).
- A read-ahead policy beyond the LRU's natural behaviour.
