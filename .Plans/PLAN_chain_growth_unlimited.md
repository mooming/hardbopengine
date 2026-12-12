# Plan — UnlimitedBlocks constructor + fuse → ChainGrowthRefusal rename

Owner directive (2026-12-12): (1) provide a special constructor for UnlimitedBlocks; (2) rename the fuse
vocabulary to ChainGrowthRefusal; then update the PR (push approved with "Then, update the PR.").

## Scope

- `Engine/Container/RingBuffer.h` / `RingBuffer.cpp`, the RingBuffer docs pages, `EPushResult` page,
  Container module index, `docs/design/RingBuffer_Design.html`.
- Allocation-failure refusals become counted (risk 3 of the unlimited proposal, accepted with the plan).

## Decisions

- Tag-type constructor: `struct UnlimitedBlocksTag` + `static constexpr UnlimitedBlocksTag UnlimitedBlocks`,
  constructor `RingBuffer(UnlimitedBlocksTag, size_t inMaxProducers = 64)` delegating to
  `RingBuffer(static_cast<size_t>(-1), inMaxProducers)` — the house sentinel shape (`InvalidProducerToken`),
  no new include, the `inMaxProducers == 0` guard inherited.
- Rename covers the whole vocabulary: member, getter, test titles, log strings, page file name, prose,
  design doc. The limit side is prose-named "the chain-growth limit" (`maxBlocks` unchanged).
- `maxBlocks` stays `size_t`; unlimited is `static_cast<size_t>(-1)`; the fuse checks then never fire.

## Checklist

- [x] Read the full header and the test/log regions of the source
- [x] Code: rename member + getter, add tag type/constant/constructor, count allocation-failure refusals
- [x] Test: a testlet proving unlimited growth never refuses where a fused queue does
- [x] Commit 1 `refactor(container)`: the rename (code + its docs + design doc)
- [x] Commit 2 `feat(container)`: the constructor + test + constructor/refusal page updates
- [x] Docs gates per commit: signatures, docs_methods, docs_coverage, htmlcheck, quoted_blocks
- [x] Standards gate per commit: clang-format, blank_lines, includes, layout, comments
- [x] Build gate: Dev/Debug/Release + EngineTest
- [x] Commit 3 `docs(journal)`: journal entry + checklist update
- [x] Push the branch (approved), hand the owner PR-body text
