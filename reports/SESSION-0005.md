# SESSION-0005 — TASK-0005 UTF container parser

Date: 2026-12-28
**VERIFIED** — Scope executed: GitHub Issue #5 / TASK-0005 only. No importer, VFS, CMP/3DB/MAT decoding, rendering, or device game test.

## Format sources and licence gate

- **VERIFIED** — Recorded in `THIRD_PARTY.md` before use: treewyrm/freelancer `docs/modules/UTF.md` (MIT, Copyright 2026-present Yuriy Alexeev) and FreelancerDecomp `docs/re/readfile.md` (Unlicense). Read-only format reference; no third-party code copied.
- **VERIFIED** — Implemented format facts: little-endian `UTF ` 0x20465455 signature, byte order 0x101, 56-byte header with filetime, 0x2C full entries and 0x0C compact entries, linked sibling/child offsets in 0x2C records and consecutive child ranges in 0x0C records, NUL-terminated name dictionary with compact name offsets biased by the 4-byte entry header, data block with allocation/used/uncompressed spans.
- **VERIFIED** — Retail header observation: the +0x10 header field is nonzero in 38/2,068 retail containers and is not a usable root offset; the root entry is at the start of the tree block, and the parser ignores +0x10. All 2,068 retail containers parse with this rule.

## Implementation

- **VERIFIED** — Added `engine/fldata/include/fldata/utf.h`, `engine/fldata/src/utf.cpp`, `engine/fldata/tests/utf_test.cpp`, `engine/fldata/tools/utf_validate.cpp`; wired into `engine/fldata/CMakeLists.txt` (C++17 static library, CTest, arm64-v8a APK build).
- **VERIFIED** — Parser API: `UtfDocument::parse` (no exceptions on malformed data, returns diagnostics), iterative traversal for deep/huge trees, `UtfNode` metadata (file/share attributes, allocation/used/uncompressed sizes, three DOS timestamps), header filetime, case-insensitive child lookup, path lookup with `/` or `\` separators, and absolute-in-document leaf spans/data views.
- **VERIFIED** — Bounds/diagnostic checks: truncated header, bad magic/version/entry size, tree/name/data/root block bounds, name used/allocated consistency, name offset and NUL termination, tree entry bounds, sibling/child cycles and repeated references, file data/allocated spans, compact child-list bounds.
- **VERIFIED** — Synthetic tests cover full 0x2C tree (metadata, timestamps, filetime, duplicate names, case-insensitive lookup, paths, leaf spans/data), empty tree, compact 0x0C tree, malformed cases (bad magic/version/entry size/offsets, truncation, missing name NUL, cycles, repeated references, out-of-bounds sibling/data/compact counts), 2,001-node deep chain (iterative, no recursion) and 3,001-node wide sibling list.
- **VERIFIED** — Host regression: `cmake --build build-host --parallel` succeeded; `ctest --test-dir build-host --output-on-failure` 2/2 passed (`ini_test`, `utf_test`), 0 failures.
- **VERIFIED** — Real retail corpus (read-only, no files modified or committed): `utf_validate` over all 2,068 `.cmp`/`.3db`/`.mat`/`.utf` files (511 `.cmp`, 1,341 `.3db`, 107 `.mat`, 109 `.utf`) exited 0 with `files=2068 nodes=198397 leaves=130272 leafBytes=453272413 diagnostics=0 ok=2068 failed=0`.

## Build, commit, CI

- **VERIFIED** — Local Android debug build: `./gradlew assembleDebug` exit 0, `BUILD SUCCESSFUL in 1m 36s`, `configureCMakeDebug[arm64-v8a]` and `buildCMakeDebug[arm64-v8a]` succeeded (arm64-v8a `libfldata.a` includes UTF parser).
- **NOT-STARTED** — Device install/launch for this library-only task (not required; prior hello-Vulkan APK remains unchanged in behavior).
- **VERIFIED** — GitHub Actions run `52197219415` on commit `ee7a670`: `host-tests` passed in 18s (CMake configure/build/CTest) and `build` passed in 53s (debug APK + artifact upload).
