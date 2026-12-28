# STATUS

Last updated: 2026-12-28 (TASK-0006 complete)

## Current milestone
M0 — Environment, asset inventory, architecture decision.
- **VERIFIED** — Environment and asset inventory complete; full evidence in `reports/SESSION-0001.md`.
- **VERIFIED** — TASK-0002 hello-Vulkan spike complete; native ARM64 Vulkan APK builds in Termux, installs, launches and renders on SM-S908E. Evidence in `reports/SESSION-0002.md` and `reports/SESSION-0002-hello-vulkan.png`.
- **VERIFIED** — TASK-0003 text INI parser complete: `engine/fldata` library, host CTest tests (1/1 passed), arm64-v8a compilation in APK build, and read-only real-file validation; evidence in `reports/SESSION-0003.md`.
- **VERIFIED** — TASK-0004 BINI binary INI decoder complete: decodes into `fldata::IniDocument` with typed values, preserves order/duplicates, diagnostics on malformed input; synthetic tests pass, 1,251/1,251 retail BINI `.ini` files decode with 0 diagnostics, arm64-v8a APK builds; evidence in `reports/SESSION-0004.md`.
- **VERIFIED** — TASK-0005 UTF container parser complete: full 0x2C and compact 0x0C entries, metadata/timestamps/name dictionary/data spans, case-insensitive path lookup, malformed-input diagnostics; synthetic tests pass, all 2,068 retail `.cmp`/`.3db`/`.mat`/`.utf` containers parse with 0 diagnostics (198,397 nodes / 130,272 leaves), arm64-v8a APK builds; evidence in `reports/SESSION-0005.md`.
- **VERIFIED** — TASK-0006 CMP/VMesh geometry extraction complete: `fldata::parseModel` decodes VMeshData/VMeshGroup vertices+indices+materials, VMeshRef bounds, MultiLevel/vmesh wire, Cmpnd part hierarchy and joint transforms; 1,853/1,853 retail `.cmp`/`.3db`/`.vms` files pass read-only validation (511 `.cmp`, 1,341 `.3db`, 1 `.vms`), 2,178 meshes, 2,848,114 vertices, 1,511,513 triangles, 0 failures; synthetic tests and arm64-v8a APK build pass; evidence in `reports/SESSION-0006.md`.
- **NOT-STARTED** — MAT/texture parsing, importer, VFS, rendering.
- **NOT-STARTED** — Architecture decision (open items remain in `memory/DECISIONS.md`).

## Verified
- **VERIFIED** — Android 16 (SDK 36), aarch64, Samsung SM-S908E, Termux 0.119.0-beta.3; 66 GiB storage free; 10 GiB RAM with 3.5 GiB available at inventory capture.
- **VERIFIED** — git 2.98.0, clang 21.1.8, cmake 4.5.2, ninja 1.13.2, OpenJDK 21.0.13.1, Gradle 9.9.4, Python 3.14.11, OpenCode v2.6.7; Android SDK, NDK 26.1.10909125 / 29.0.14206865, aapt2 and apksigner present; `zipalign` and `zip` absent.
- **VERIFIED** — OpenCode model list returned 36 entries (local/ofm/opencode); no data-use/training terms were shown.
- **VERIFIED** — Retail dirs were read-only accessed; no writes issued. Installed directory is the more complete game tree (8,432 files, 917,013,040 bytes, 0.854 GiB) versus ISO installer media (50 files, 608,539,868 bytes, 0.567 GiB).
- **VERIFIED** — GitHub Actions workflow ran successfully on "Add starter pack" (11s) before scaffold; after TASK-0002 push it ran "./gradlew assembleDebug" with JDK 17, succeeded in 1m22s (run 52189491266), and uploaded the debug APK artifact.
- **VERIFIED** — TASK-0002: `./gradlew assembleDebug` exit 0 (`BUILD SUCCESSFUL in 1m 19s`) in Termux with Gradle 9.9.4 / AGP 9.5.3 / JDK 21. Local Termux build needs user-level `android.aapt2FromMavenOverride` because `LD_PRELOAD` breaks the Maven aapt2 binary; not committed.
- **VERIFIED** — TASK-0002 APK is arm64-v8a only (`unzip -l`: `lib/arm64-v8a/libfreelancervk.so`), minSdk 26 / targetSdk 36, debug signed; installed with `adb install -r` and launched on SM-S908E.
- **VERIFIED** — TASK-0002 device logcat tag FLANDROID: GPU `Adreno (TM) 730`, driver `Qualcomm Technologies Inc. Adreno Vulkan Driver (Driver Build: 0c393b63cf, I94e2bd5684, 1746191168 Date: 05/02/25 Compiler Version: EV031.36.08.33 Driver Branch:  )`, Vulkan 1.1.128; swapchain 1080x2316 R8G8B8A8_UNORM, 5 images, presentMode 2; 240 frames presented over ~4 s with cycling hue.
- **VERIFIED** — TASK-0002 screenshot in `reports/SESSION-0002-hello-vulkan.png`; app force-stopped after test. No game files or proprietary assets committed.
- **IMPLEMENTED-UNVERIFIED** — Swapchain recreation on rotation/resume is coded but only the startup surfaceChanged recreation was observed.
- **VERIFIED** — TASK-0003 INI parser: sections, keys, case-insensitive lookup, duplicate keys/sections, inline `;` comments, unspaced `;` and `=` in values, empty values, comma lists, typed string/int/float/bool accessors and list variants, malformed-line diagnostics (never throws), explicit BINI rejection. Tests pass via CTest locally; parser compiles for arm64-v8a via `app/src/main/cpp/CMakeLists.txt`.
- **VERIFIED** — TASK-0003 real-file validation (read-only): `DATA/initialworld.ini` 56 sections / 3308 keys / 0 diagnostics; `EXE/freelancer.ini` 10 / 143 / 1 malformed line; `EXE/dacom.ini` 12 / 52 / 34; `EXE/dacomsrv.ini` 5 / 2 / 18; BINI samples shiparch/goods/universe rejected cleanly with 1 diagnostic each. No retail directory was modified; no game data committed.
- **VERIFIED** — TASK-0004 BINI decoder unblocks reading retail shiparch/equipment/universe: all 1,251 BINI files decoded with 0 diagnostics; all 1,255 retail `.ini` totals files=1255 bini=1251 text=4 sections=70333 keys=515061 diagnostics=53 ok=1252 failed=3 (3 legacy text failures: dacom.ini 34, dacomsrv.ini 18, freelancer.ini 1). Spot-checks: shiparch.ini 472/7009/0, goods.ini 168/1640/0, universe.ini 251/1630/0.
- **VERIFIED** — TASK-0004 format sources recorded before use in `THIRD_PARTY.md`: skeeto/binitools README (Unlicense), treewyrm/freelancer docs/modules/INI.md (MIT); no code copied.
- **VERIFIED** — TASK-0004 host tests pass (CTest 1/1, 0 warnings; existing text tests unchanged; synthetic BINI valid/malformed tests included) and `./gradlew assembleDebug` exit 0 with arm64-v8a `libfldata.a` and `app-debug.apk` (1,895,485 bytes). Device install/launch not re-run for this library-only task, NOT-STARTED.
- **VERIFIED** — TASK-0005 UTF parser: sources recorded before use in `THIRD_PARTY.md` (treewyrm/freelancer UTF.md MIT; Freelancer-Decomp readfile.md Unlicense); no code copied. Retail corpus: 2,068/2,068 `.cmp`/`.3db`/`.mat`/`.utf` files parse with 0 diagnostics; header +0x10 ignored (38 files nonzero, not a root offset).
- **VERIFIED** — TASK-0005 host tests pass (CTest 2/2: `ini_test`, `utf_test`; synthetic full/compact/empty/malformed/deep/wide cases) and `./gradlew assembleDebug` exit 0 with arm64-v8a `libfldata.a`.
- **VERIFIED** — GitHub Actions run `52190814700` on TASK-0003 commit `ec6e959`: `host-tests` job passed in 5s (CMake configure/build/CTest) and `build` job passed in 1m15s (debug APK + artifact).
- **VERIFIED** — GitHub Actions run `52194894510` on TASK-0004 commit `b77276d`: `host-tests` job passed and `build` job passed in 59s (debug APK + artifact upload).
- **VERIFIED** — GitHub Actions run `52197219415` on TASK-0005 commit `ee7a670`: `host-tests` job passed in 18s and `build` job passed in 53s (debug APK + artifact upload).
- **VERIFIED** — TASK-0006 geometry format sources recorded before use in `THIRD_PARTY.md`: treewyrm/freelancer `docs/modules/VMESH.md`, `COMPOUND.md`, `RIGID.md` (MIT); no code copied. Implemented in `engine/fldata/{include/fldata/geometry.h,src/geometry.cpp,tests/geometry_test.cpp,tools/geometry_validate.cpp}`.
- **VERIFIED** — TASK-0006 host tests pass (CTest 3/3: `ini_test`, `utf_test`, `geometry_test`; synthetic UTF+VMesh covering 0x102/0x142 vertex formats, multi-group material references, normals/UV direct decode, MultiLevel/wire, Cmpnd joints, malformed/truncated errors). Retail FVF histogram: `0x002=2 0x012=21 0x102=86 0x112=1495 0x142=58 0x152=11 0x212=501 0x252=4`; all primitive 4 (triangle list); joints fixed=4370 prismatic=504 revolute=425 sphere=17.
- **VERIFIED** — TASK-0006 named ship sample `SHIPS/BORDER_WORLD/BW_FIGHTER/bw_fighter.cmp`: meshes=3 groups=38 vertices=3313 triangles=1150 fragments=7 levels=21 wires=7 parts=7 joints=6; `EQUIPMENT/MODELS/CARTS/br_cart.3db`: mesh=1 groups=5 vertices=508 triangles=278.
- **VERIFIED** — TASK-0006 `./gradlew assembleDebug` exit 0, `BUILD SUCCESSFUL in 1m 12s`; arm64-v8a `fldata` object `geometry.cpp.o` and `libfldata.a` built.
- **VERIFIED** — GitHub Actions run `52200587897` on TASK-0006 commit `9dff0a1`: `host-tests` job passed in 26s (CMake configure/build/CTest) and `build` job passed in 1m 9s (debug APK + artifact upload).
- **NOT-STARTED** — SDL3-vs-JNI decision; game data/engine work.

## Next task
Architecture decision in `memory/DECISIONS.md` remains open; next data-layer items are MAT/texture parsing, importer/VFS and renderer integration; await next brief from reviewer.
