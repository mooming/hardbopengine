# COMPARE — VirtualFile chunking: fixed 4K + revalidation vs variable ladder + rebuild

Compares the two designs discussed for the engine's `VirtualFile` port:

- **A (v3 제안)**: fixed-size chunks (4K), read-only, external changes detected by
  size+mtime, suspect marks cleared by a re-read-and-compare on touch (epoch).
- **B (v4, 원래 설계)**: variable-size chunks (extend to 2x, split at 2x, no merge),
  chunk-size ladder 4K→4M keyed to the file size, writable (`WriteAt`/`Flush`),
  external changes answered by a table rebuild.

## 1. Assumptions

`ChunkInfo` ≈ 40 B (offset, size, flags, LRU links). Cache ceiling 16 MB.
Ladder rule under test: step = smallest ladder value ≥ fileSize/1024, clamped [4K, 4M].

## 2. Metadata table cost (always resident)

| File size | A: fixed 4K chunks | A table | B: ladder step | B chunks | B table |
| --- | --- | --- | --- | --- | --- |
| 4 MB | 1 024 | 40 KB | 4K | 1 024 | 40 KB |
| 100 MB | 25 600 | 1.0 MB | 128K | 800 | 32 KB |
| 1 GB | 262 144 | 10.5 MB | 1M | 1 024 | 40 KB |
| 4 GB | 1 048 576 | 42 MB | 4M | 1 024 | 40 KB |

**B wins decisively at scale**: A's table alone costs 10–42 MB resident for large files —
comparable to the entire data cache. B is flat at ~40 KB regardless of size.

## 3. Read behaviour

| Property | A: fixed 4K | B: ladder |
| --- | --- | --- |
| Sequential scan (1 GB) | 262 144 chunk loads; small syscalls | 1 024 loads of 1M; few syscalls, OS readahead friendly |
| Random 4 KB touch, 1 GB file | loads exactly 4 KB — 1x amplification | loads the 1M chunk — 256x amplification |
| Cache density (16 MB) | 4 096 hot pieces | 16 pieces (1M step) or 4 (4M step) |
| Ceiling adherence | within 4 KB | within one chunk (up to 4 MB overshoot) |

**A wins on random small access and cache granularity; B wins on sequential throughput.**
A's small chunks keep the cache dense — a hot 4 KB region stays resident among thousands of
pieces, while B's 1M chunks can thrash a 16 MB cache under scattered access.

## 4. Write path

| Property | A | B |
| --- | --- | --- |
| Overwrite / append | not supported (read-only by decision) | `WriteAt`: extend to 2x, new chunks past that, split at 2x, offsets updated |
| Dirty flush | n/a | write chunk at its current offset; a split shifts later chunks' offsets, so the table must be current before flush |
| Table growth on append | linear in file size (the section-2 problem) | bounded (~1024 entries), ladder step grows instead |

**B is the only one of the two that writes at all**, and its table stays bounded while doing so.

## 5. External changes (another process edits the file)

| Property | A: epoch + suspect | B: rebuild |
| --- | --- | --- |
| Detection cost | one stat | one stat |
| Unchanged file | no-op | no-op |
| In-place edit, warm cache | untouched chunks survive (one re-read+compare each, once) | whole cache drops; lazy re-warm by LRU |
| Append-heavy file (log) | per-epoch re-comparison of touched chunks | `AssumeAppend`: extend only — no rebuild, no comparison |
| Machinery | epoch counter, suspect bit, compare-on-touch | extend / split / rebuild — already needed for writes |

**A preserves cache better under in-place edits; B needs no extra machinery at all** because
the rebuild path already exists for the ladder. For the log case B's `AssumeAppend` is as fast
as A's growth path.

## 6. Complexity and risk

| Property | A | B |
| --- | --- | --- |
| Logic to write and test | chunk table, LRU, short reads, epoch+suspect | all of A's base minus epoch, plus extend/split/rebuild and offset updates |
| Bug-prone spots | compare-on-touch races with refresh | split boundary math, offset updates, flush ordering |
| Line-index layer (phase 2) | uniform 4K boundaries | variable boundaries — no alignment assumption needed either way |

## 7. Verdict by workload

| Workload | Better | Why |
| --- | --- | --- |
| Large files (≥ 100 MB) | **B** | A's resident table becomes the memory problem (10–42 MB) |
| Sequential reading / log tailing | **B** | fewer, larger reads; `AssumeAppend` growth |
| Writable files | **B only** | A has no write path |
| Random small access over large files | **A** | 1x vs 256x read amplification; dense cache |
| In-place edits with a warm cache | **A** | suspect preserves untouched chunks |
| Small files (< 4 MB) | tie | the ladder floor keeps B at 4K — identical to A |

## 8. Recommendation

Adopt **B (v4, the original design)** as the base: it is the only candidate that scales the
table to large files and supports writes, and its rebuild philosophy deletes the epoch
machinery entirely. Mitigate its two weaknesses:

1. **Random-access amplification** — keep the 4K floor; if a real consumer shows scattered
   access over large files, add sub-chunk loading (a 4M chunk loads in pages) as a later
   refinement. Gate it on a benchmark, not speculation.
2. **In-place-edit cache loss** — accepted: rebuild is simple and correct, and re-warming is
   lazy. Revisit only with evidence.

**Empirical gate**: phase 1's `VirtualFileTest` records four numbers — sequential scan
throughput, random-touch amplification, append-refresh cost, and table memory — so the ladder
rule (fileSize/1024) is validated by measurement before phase 2 builds on it.
