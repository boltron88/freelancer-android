# Session 0007 — TASK-0007 MAT materials + texture decoding

Date: 2026-12-28
Task: GitHub Issue #7 / TASK-0007 (Milestone 2).
Scope: data-layer Material library and Texture library extraction/decoding only;
no rendering, importer, animation playback or palette-8-bit texture decoding.

## Format sources and licence gate

- **VERIFIED** — Recorded before implementation in `THIRD_PARTY.md`:
  treewyrm/freelancer `docs/modules/MATERIAL.md` and
  `docs/modules/TEXTURE.md` (MIT, Copyright 2026-present Yuriy Alexeev).
  Used as read-only format documentation; no code copied.
- **VERIFIED** — No game files or textures committed; all retail access was
  read-only.

## Implementation

- **VERIFIED** — Added `engine/fldata/include/fldata/material.h` and
  `engine/fldata/src/material.cpp`; added `material.cpp` to `fldata`.
- **VERIFIED** — `fldata::parseMaterialLibrary` parses the UTF `Material library`
  directory, validates `material count` (32-bit LE) against material
  directories, and rejects duplicate/unknown properties, unexpected files or
  directories, and wrong payload sizes. Materials carry name, `Type` (23 retail
  types), diffuse/emissive/ambient/specular colors (`Dc`/`Ec`/`Ac`/`Sc`),
  `Oc`, `Sp`, `Alpha`, `Fade`, `Scale`, `TileRate`/`TileRate0`/`TileRate1`,
  `flip u`/`flip v`, and texture references+flags for `Dt`/`Et`/`Bt`/`Dm`/
  `Dm0`/`Dm1`/`Nt`, with explicit present flags so callers can apply defaults.
- **VERIFIED** — `fldata::parseTextureLibrary` selects texture entries in
  documented precedence: animated descriptor (`Frame rects`, skipped and
  counted), `Palette 8 bit` (skipped and counted), `CUBE`, `MIPS`, then
  `MIP0..n` Targa chains. It returns name, storage, format, flip-vertical,
  base dimensions, and one or six surfaces of mip levels holding raw/decoded
  pixel bytes.
- **VERIFIED** — DDS decoding: 128-byte header and layout validation, magic and
  size checks, dimension/mip-count checks, DXT1/DXT3/DXT5 compressed blocks
  kept raw (8/16 bytes per 4x4 block), uncompressed mask-derived formats
  (`rgb16_555`, `rgba16_5551`, `rgb16_565`, `rgba16_4444`, `rgb24_888`,
  `rgba32_8888`), exact payload-size check, mip-chain halving, and cube map
  six-face extraction with DDS surfaces flagged `flip=true`.
- **VERIFIED** — Targa decoding: 18-byte header, optional ID, 24-bit BGR colour
  map normalized to RGB and expanded from 8-bit indices to RGB24, truecolour
  16-bit stored pixels kept little-endian (`rgb16_555`, or
  `rgba16_5551` when descriptor declares one attribute bit), 24-bit BGR→RGB
  and 32-bit BGRA→RGBA channel swap, top-left/vertical flip flag, trailing
  TGA v2 footer ignored, `MIP0..n` contiguous chain with matching format/origin
  and expected halved dimensions, and rejection of RLE/unsupported Targa types.
- **IMPLEMENTED-UNVERIFIED** — `TextureFormat::Rgba16_4444` is accepted only
  for DDS 4-4-4-4 masks (recognised by the documented mask rule); it does not
  occur in the validated retail textures.
- **NOT-STARTED** — Animated frame rect playback/atlas slicing, `Palette 8 bit`
  textures, material evaluation/renderer integration, and importer/VFS.

## Synthetic tests

- **VERIFIED** — `engine/fldata/tests/material_test.cpp` (`material_test`)
  covers: one synthetic material for each of the 23 documented retail material
  types; every material property/slot and value decoding; counts mismatch,
  duplicate/unknown property, wrong payload sizes and truncated/null data;
  DXT1/DXT3/DXT5 raw blocks, uncompressed DDS formats, mip chains and cubemap
  six surfaces; Targa 16-bit ± alpha, 24-bit BGR swap, 32-bit BGRA swap,
  palette expansion to RGB24, flip/descriptor, mip chains, trailing footer;
  malformed DDS headers/payloads/masks/cubemaps; malformed/truncated Targa,
  unsupported RLE/depth/RTL, bad palette indices and chain gaps/origin/
  dimension mismatches; animated and palette skip counters; invalid UTF bytes.
- **VERIFIED** — CTest locally: `4/4` passed (`ini_test`, `utf_test`,
  `geometry_test`, `material_test`), 0 compiler warnings from the new files
  with `-Wall -Wextra -Wpedantic`.

## Retail validation (read-only)

- **VERIFIED** — Command:
  `engine/fldata/build/material_validate "/storage/emulated/0/Download/Program Files (x86)/Microsoft Games/Freelancer/DATA"`
  exited 0.
- **VERIFIED** — Scope result: `TOTAL files=320 mat=107 txm=104 utf=109
  utfNoLibrary=109 ok=320 failed=0` (all 107 `.mat`, all 104 `.txm`, all 109
  `.utf`; `.utf` files contain no Material/Texture library and were accepted
  without error). `MATERIAL_LIBRARIES=106 MATERIALS=1014
  TEXTURE_LIBRARIES=171 TEXTURES=1006 MIP_LEVELS=5972 ANIMATED_SKIPPED=7
  PALETTE_SKIPPED=0 TOTAL_TEXTURE_BYTES=53625115`.
- **VERIFIED** — Storage histogram: `cube=2 mips=707 targa=297`.
- **VERIFIED** — Format histogram (textures; decoded payload bytes):
  `dxt1=607(16668760B) dxt3=12(281200B) dxt5=42(3587872B)
  rgb16_555=102(3305460B) rgb16_565=20(3364168B) rgb24_888=33(3833823B)
  rgba16_5551=24(4063216B) rgba32_8888=166(18520616B)`.
- **VERIFIED** — Material types present in scanned `.mat` files (15 of the 23
  documented types; all 23 are parser-supported and synthetically tested):
  `AtmosphereMaterial=39 DcDt=646 DcDtBt=51 DcDtBtOcOt=1 DcDtBtOcOtTwo=1
  DcDtEc=12 DcDtEcEt=4 DcDtEt=51 DcDtOcOt=39 DcDtOcOtTwo=15 DcDtTwo=48
  DetailMap2Dm1Msk2PassMaterial=25 DetailMapMaterial=39
  IllumDetailMapMaterial=7 Masked2DetailMapMaterial=36`.
- **VERIFIED** — Ship cross-reference (`material_validate --ship <model> <mat>`)
  resolves every model group `materialId` by CRC against the ship's `.mat`
  materials. Liberty samples:
  `li_elite.cmp` vs `li_playerships.mat`: 43/43 groups resolved (0 unresolved);
  `li_elite2.cmp` vs `li_playerships.mat`: 39/39;
  `li_fighter.cmp` vs `li_playerships.mat`: 45/45;
  `li_freighter.cmp` vs `li_playerships.mat`: 89/89;
  `li_cruiser.cmp` vs `li_capships.mat`: 111/111.
- **VERIFIED** — Unresolved reporting path was exercised on
  `li_elite2_col.cmp` vs `li_playerships.mat`: exit 1, `resolved=0
  unresolved=8`, each group reported with `materialId=0x1fd2f0b1
  groupName='Material #2'` (collision model material not present in that
  `.mat`; output is exact rather than silently dropped).

## Regression / build / CI

- **VERIFIED** — `./gradlew assembleDebug` exit 0 (`BUILD SUCCESSFUL in
  1m 20s`), arm64-v8a `libfldata.a`/APK build succeeded.
- **VERIFIED** — Existing `ini_test`, `utf_test`, `geometry_test` still pass.
- **VERIFIED** — GitHub Actions run `52207495536` on task commit `cb5640a`
  (`TASK-0007: MAT materials and DDS/Targa texture decoding`): completed
  `success`; `host-tests` passed in 13s (CMake configure/build/CTest including
  `material_test`) and `build` passed (debug APK + upload).

## Next

Renderer/VFS/importer work remains; material/texture data is available for
later Vulkan upload (compressed DDS blocks are raw; Targa is decoded; cubemaps
and mip chains are exposed per surface/level).
