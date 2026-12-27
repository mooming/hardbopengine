# PLAN — VirtualFile concept ported from hsedit into the engine

Status: **DRAFT — awaiting owner approval**

Source concept: `~/atelier/hsedit/src/system/VirtualFile.h` — chunked storage, lazy loading, LRU
caching — plus the `VirtualTextBuffer` layer reviewed in that repo. The engine ports the
**concept**, not the code: the engine version sits on the engine's own primitives.

## 1. Goal

A file-access layer for the engine that opens large files without loading them whole: content is
split into chunks, loaded on demand, kept under a memory ceiling by LRU eviction, and written
back by explicit flush. The first consumer is the engine's own tooling (the console's log tailing
and session files are a natural fit), and the layer is the base an editor-grade text view can
stand on later.

## 2. Design decisions

| # | Decision | Choice |
| --- | --- | --- |
| D1 | Module | `Engine/Resource/` — the engine's file-content layer (Buffer, BufferInputStream live there). |
| D2 | Name | `VirtualFile` — the concept's name in hsedit; the engine's virtual-memory work lives in `OS::Memory` under different types, so the confusion risk is accepted and the name stays. |
| D3 | Chunk policy | Configurable chunk size (default 4 KiB) and cache ceiling (default 16 MiB), exactly the hsedit defaults. Chunks larger than twice the configured size are split. |
| D4 | Types | Engine types throughout: `hbe::String` for paths, `hbe::HVector`/`hbe::Deque` for tables, `OS::FileHandle` + `OS::Read`/`OS::Write` for I/O, the engine allocators for chunk storage. No std containers in the surface. |
| D5 | Write model | Explicit: mutations mark chunks dirty; `Flush()` writes dirty chunks back. No hidden write-through. |
| D6 | Concurrency | Not thread-safe in phase 1 (matches hsedit); a thread-safe wrapper is a later decision. |
| D7 | Error model | OSAL convention: `false`/failure enum + logger warning, no exceptions. |

## 3. API surface (proposal)

| Entry | Contract |
| --- | --- |
| `VirtualFile` | Move-only; opens/creates a file with a chunk and cache configuration; destructor flushes nothing (explicit `Flush()`), closes the handle. |
| `bool VirtualFile::Open(const String& path, std::size_t chunkBytes, std::size_t cacheBytes)` | Opens or creates; builds the chunk table from the file size. |
| `std::size_t VirtualFile::Read(std::size_t offset, void* outBuffer, std::size_t bytes)` | Reads across chunk boundaries; loads missing chunks on demand; answers bytes actually read. |
| `std::size_t VirtualFile::Write(std::size_t offset, const void* data, std::size_t bytes)` | Writes across chunks; marks touched chunks dirty; grows the file when the write passes its end. |
| `bool VirtualFile::Flush()` | Writes every dirty chunk back to the file. |
| `std::size_t VirtualFile::GetSize() const` | The logical file size. |
| `std::size_t VirtualFile::GetLoadedBytes() const` | The current cache footprint — the test hook for eviction. |

## 4. Work items

1. `Engine/Resource/VirtualFile.h/.cpp` — the class above, comment-free and layout-clean from the start.
2. `VirtualFileTest` collection: chunk-boundary reads and writes, the lazy-load path (read before load = one chunk), LRU eviction under the ceiling, dirty-chunk flush, split-on-oversize, a growing write past the end.
3. Docs: the class page + one page per method under `docs/Resource/VirtualFile/`, the module index rows.
4. Standards gates and the three-configuration build.

## 5. Phased, explicitly out of scope for phase 1

- The text layer (`VirtualTextBuffer`: line indexing, column access, edit marks) — a second plan once the file layer lands.
- Memory-mapped chunks (`OS::MapMemory` exists and is the natural upgrade; phase 1 keeps read/write I/O).
- A read-ahead policy beyond the LRU's natural behaviour.
