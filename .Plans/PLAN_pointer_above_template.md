# Plan: API reference pointer goes above the template header

## Goal
Nothing may sit between a `template` header and the declaration it belongs to. For a templated
entry, the `/// API reference:` pointer line moves above the `template` header; for a
non-templated entry it stays directly above the declaration. Rule covers every templated
declaration: classes, alias templates, and templated methods.

## Current state (measured)
- 27 pointers already sit above the template header (canonical).
- 21 pointers sit between `template` and declaration (18 class templates, 2 alias templates
  `HSTL/HVector.h`, `HSTL/HUnorderedMap.h`, plus `Test/Testlet.h`, `Container/RingBuffer.h`,
  `String/InlineStringBuilder.h`, `String/StringBuilder.h`, 13 `Math/` headers).
- `comments.py` currently tolerates both spellings; `docs/CodingStandards.md` says
  "immediately above the declaration", which produced the drift.

## Steps
1. Revise `docs/CodingStandards.md` exemption text + example: pointer above the template header.
2. Move the pointer line in the 21 headers (pure line move; script, then detector re-scan).
3. Enforce in `comments.py`: pointer whose next line is a declaration while a template header
   sits contiguous above it is reported; self-test case added.
4. Verify: `check.sh` lint gates, `docs_coverage.py`, three-configuration build.

## Verification
- Detector re-scan reports 0 violations, 48 canonical.
- `comments.py` self-tests pass; gate refuses the old spelling (self-test proves it).
- Build Debug/Dev/Release; EngineTest suite.
