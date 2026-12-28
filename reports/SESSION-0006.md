# Session 0006 — TASK-0006 CMP/VMesh geometry extraction

Date: 2026-12-28
Task: GitHub Issue #6 / TASK-0006 (Milestone 2).
Scope: data-layer geometry extraction only; no rendering, materials/textures,
animation or hardpoints.

## Format sources and licence gate

- **VERIFIED** — Recorded before implementation in `THIRD_PARTY.md`:
  treewyrm/freelancer `docs/modules/VMESH.md`, `docs/modules/COMPOUND.md`
  and `docs/modules/RIGID.md` (MIT, Copyright 2026-present Yuriy Alexeev).
  Used as read-only format documentation; no code copied.
- **VERIFIED** — No game files, textures or proprietary assets committed; all
  retail access was read-only.

## Implementation

- **VERIFIED** — Added `fldata::parseModel` and supporting types in
  `engine/fldata/include/fldata/geometry.h` /
  `engine/fldata/src/geometry.cpp`.
- **VERIFIED** — Decodes `VMeshData` via `fldata::decodeMesh`: header,
  groups (`materialId`, `vertexStart`, `vertexEnd`, `elementCount`), uint16
  index list, relative per-group index validation, triangle/point/line range
  checks and primitive checks.
- **VERIFIED** — Decodes D3D FVF vertex streams: XYZ/XYZRHW/XYZB1..5,
  optional normals, diffuse, specular, UV0..7 and unhandled-bit rejection.
  Retail FVF histogram: `0x002=2 0x012=21 0x102=86 0x112=1495 0x142=58
  0x152=11 0x212=501 0x252=4`; all 2,178 meshes are primitive 4
  (triangle list). Normals and UVs are optional; UV count is derived from
  declared texture-coordinate bits.
- **VERIFIED** — Decodes `VMeshRef` bounding box/sphere, `MultiLevel`
  `Switch2` ranges and numerically sorted `LevelN` refs, and `VMeshWire`
  `VWireData` indices. Empty placeholder `LevelN` directories present in 4
  retail damage files are skipped; `VWireData` indices are kept as-is because
  78 retail files contain indices outside the `vertexRange` field.
- **VERIFIED** — Decodes `Cmpnd` material/part names, resource IDs, file
  names, root/part flags, 64-byte parent/child joint names, part hierarchy
  parent/children and all seven joint payload layouts
  (`Fix`, `Rev`, `Pris`, `Cyl`, `Sphere`, `Trans`, `Loose`) with position,
  offset, orientation, axis and limits. Retail joints found: fixed=4370
  prismatic=504 revolute=425 sphere=17.
- **VERIFIED** — Material lookup resolves group `materialId` to material
  library names using the same case-insensitive CRC32 resource-ID hash as
  retail VMesh material IDs. `meshDraws` validates reference slices and
  produces primitive counts plus material names for the future renderer.
- **IMPLEMENTED-UNVERIFIED** — Device-side consumption of the parsed
  geometry by a renderer (no renderer integration in this task).
- **NOT-STARTED** — Materials/texture decoding, rendering, animation and
  hardpoint gameplay (explicitly out of scope).

## Tests

- **VERIFIED** — CMake builds `geometry_test`; `ctest --test-dir
  /data/data/com.termux/files/usr/tmp/opencode/fldata-build --output-on-failure`
  passes 3/3 (`ini_test`, `utf_test`, `geometry_test`), 0 failures.
- **VERIFIED** — Synthetic UTF + VMesh tests cover: resource-ID CRC values,
  FVF strides, invented multi-group/multi-material mesh with `0x142`
  (position+diffuse+UV) and `0x102` (position+UV) data, direct normal/UV
  decoding (`0x112`, `0x212`), mesh reference bounds, draw ranges, MultiLevel
  sorting/ranges and VWireData, full compound hierarchy and all joint record
  types, plus malformed/truncated mesh, unsupported FVF, bad index, bad wire
  header, invalid UTF and out-of-range draw errors.
- **VERIFIED** — Existing `ini_test` and `utf_test` unchanged and still pass.

## Retail validation (read-only)

- **VERIFIED** — `geometry_validate` over the installed retail `DATA`
  directory exited 0:
  `TOTAL files=1853 cmp=511 3db=1341 vms=1 utf=1853 geometryOk=1853 failed=0`
  (all 511 `.cmp` and 1,341 `.3db` plus the one `.vms` present).
- **VERIFIED** — Totals: `MESHES=2178 GROUPS=22416 VERTICES=2848114
  INDICES=4534539 TRIANGLES=1511513 FRAGMENTS=7111 LEVELS=9322 WIRES=4069
  PARTS=5826 JOINTS=5316`; 0 failures, so no failure names to report.
- **VERIFIED** — Named ship sample
  `SHIPS/BORDER_WORLD/BW_FIGHTER/bw_fighter.cmp`:
  meshes=3, groups=38, vertices=3313, indices=3450, triangles=1150,
  fragments=7, levels=21, wires=7, parts=7, joints=6
  (FVF 0x112=4, fixed=4, revolute=2).
- **VERIFIED** — Additional sample
  `EQUIPMENT/MODELS/CARTS/br_cart.3db`: meshes=1, groups=5, vertices=508,
  indices=834, triangles=278.

## Build, commit, CI

- **VERIFIED** — Local Android debug build: `./gradlew assembleDebug` exit 0,
  `BUILD SUCCESSFUL in 1m 12s`; arm64-v8a build produced
  `fldata/CMakeFiles/fldata.dir/src/geometry.cpp.o` and `libfldata.a`.
- **NOT-STARTED** — Device install/launch for this library-only task (not
  required; library code has no new UI behavior).
- **VERIFIED** — GitHub Actions run `52200587897` on commit `9dff0a1`:
  `host-tests` passed in 26s (CMake configure/build/CTest, 3/3) and `build`
  passed in 1m 9s (debug APK + artifact upload).
