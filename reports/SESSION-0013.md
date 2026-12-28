# SESSION-0013 — TASK-0013 Load Li01 system (GitHub Issue #13)

Date: 2026-12-28. Device: Samsung SM-S908E (Adreno 730, arm64-v8a),
Android 16. Retail data accessed read-only; no retail files committed.

## Outcome

- **VERIFIED** — Li01 (New York) loads from imported data: 140/140
  `[Object]` entries loaded (resolved 140, archetype failures 0); 32 unique
  models; 25 material libraries; 168 materials; 109 textures (14.4 MB RGBA
  uploaded); 1,167 total draw records including 1,151 system-instance refs,
  900 procedural stars and 15 `bw_fighter` draws; unique geometry
  44,614 tris / 133,842 indices; system-instance triangle sum 232,340 tris
  (LOD0 per object).
- **VERIFIED** — Two unresolved material names are named and fall back to
  white: `none` (`solar/suns/sun.sph`) and `badlandshazardobject`
  (Badlands hazard model). Both objects still load; no crash. Object/archetype
  failures: none.
- **VERIFIED** — Device flyable at 59.98 fps over 10.004 s (600 presented
  frames, 60 fps cap); spawn screenshot and approaching-station screenshot
  captured; Home/relaunch lifecycle rechecked.
- **VERIFIED** — Host CTest 7/7 passed, including new synthetic `system_test`
  for system-object parsing, path resolution, failure handling and transform
  math. `./gradlew assembleDebug --offline` succeeded; APK contains only
  `lib/arm64-v8a/libfreelancervk.so`.
- **VERIFIED** — GitHub Actions run `52242130024` on commit `0e95608` (and docs follow-up): `host-tests` passed (CTest 7/7) and `build` passed (debug APK + artifact upload).
- **IMPLEMENTED-UNVERIFIED** — Rotation convention for non-yaw rotations was
  checked in synthetic matrix test and Li01 loaded/drawn, but device visual
  inspection of every pitched/rolled object was not done.
- **NOT-STARTED** — Docking, tradelane travel, NPCs/AI, missions, audio,
  other-system spawn UI, animated textures, distance LOD switching.
- **BLOCKED** — None.

## Data path resolution — VERIFIED

1. `DATA/UNIVERSE/universe.ini` is parsed as BINI/INI via the existing
   `fldata::IniDocument` parser. The `[System]` section with
   `nickname = Li01` has `file = Systems\Li01\Li01.ini`.
2. System `file` values are relative to `DATA/UNIVERSE/`; resolution yields
   `DATA/UNIVERSE/Systems/Li01/Li01.ini` (case-insensitive VFS lookup resolves
   the retail `DATA/UNIVERSE/SYSTEMS/LI01/li01.ini`). `DATA/initialworld.ini`
   was not needed; it remains only the importer marker, as the system file is
   authoritatively located through `universe.ini`.
3. Each `[Object]` gives `nickname`, `pos` (x,y,z, comma-separated),
   `rotate` (degrees, x/y/z; omitted = zero) and `Archetype`.
4. Archetypes resolve through `DATA/SOLAR/solararch.ini` `[Solar]` first,
   then `DATA/SHIPS/shiparch.ini` `[Ship]`. `DA_archetype` paths are relative
   to `DATA/`; a leading `SOLAR\` is stripped and normalized to the
   `DATA/...` model path. Material libraries from `material_library` are
   resolved from `DATA/`; `DATA/`-less planet model paths fall back under
   `DATA/SOLAR/PLANETS/`.
5. No new third-party format documentation was needed for this task; the
   existing INI/BINI/UTF entries in `THIRD_PARTY.md` cover the parsers used.

## Scene builder — VERIFIED / decisions

- New host-tested code: `engine/fldata/include/fldata/system.h`,
  `engine/fldata/src/system.cpp`, `engine/fldata/tests/system_test.cpp`.
  `loadSystem()` returns a `SystemDefinition` with all 140 objects,
  resolved model/material paths, position/rotation, and a failures list.
- Renderer (`app/src/main/cpp/main.cpp`) keeps one shared vertex/index buffer.
  Each unique model is appended once as template draws; each Li01 object is a
  `SystemInstance` drawn from those shared ranges with a per-instance model
  matrix + rotation normal matrix in push constants. No per-object geometry
  duplication.
- Transforms use `fldata::objectModelMatrix()` with Freelancer rotation
  `R = Ry(yaw) * Rx(pitch) * Rz(roll)` (degrees) and column-major matrix
  matching the existing Vulkan matrix helpers. Synthetic test checks a
  90-degree yaw point transform.
- LOD selection: existing geometry extraction emits levels; the renderer uses
  level 0 (LOD0) for every fragment, matching the existing single-LOD scene
  path. Distance-based LOD switching is NOT-STARTED.
- `.sph` planets/sun: retail files contain `Radius`, `Sides`, and `M0..Mn`
  material leaves. Renderer builds a UV sphere from those values (skips the
  `_atmosphere` band, two-sided triangles because culling is disabled),
  resolving each band material from the archetype's material libraries.
- Material/texture sharing: an `AssetStore` caches parsed libraries by path,
  uploads each texture once keyed by library+texture name, and caches
  `GpuMaterial` slots keyed by library+material index/name. Unresolved
  materials reuse one white fallback slot. 109 unique textures uploaded for
  25 libraries; repeated instances share the same slots.
- Far-plane/culling strategy: near = 5, far = 300,000 units, 32-bit depth
  buffer; per-frame sphere frustum cull against the view-projection matrix,
  plus distance rejection when `distance - radius > 300,000`. System
  coordinate ranges for Li01: x -92,447..80,632, y -5,000..4,000,
  z -81,511..85,125 (roughly 230k diagonal), hence the 300k far plane.
- Sky: procedural 900-star starfield retained (system starsphere not used).
- Spawn: near Manhattan station `Li01_08` (`largestation1`, position
  `(-35763, 0, -25450)`, solar radius 800); player spawns at
  `(-35763, 300, -23050)`, yaw 0, facing -Z toward the station (2,548 m
  initial HUD nearest distance).
- HUD: flight overlay now includes nearest system object name and distance
  (e.g. `nearest Li01_08 2548 m`), plus fps and drawn draw/tri counts. The
  HUD updates every 20 frames; flight log line remains every 20 frames.

## Stats at spawn (device log) — VERIFIED

```
Li01: loaded 140/140 objects (resolved 140, failures=0) | models=32 draws=1167 (1151 sys refs) tris=44614 (sys 232340) | ship 622 tris | stars=900 | mats=168 tex=109 (14.4 MB) | drawsTotal=1167 geo=133842 | 2115x1080
spawn: near Li01_08 at (-35763, 0, -25450)
FIRST FRAME presented: extent 2115x1080 draws=1167 indices=133842 textures=109 modelLoaded=1 objects=140 instances=140 materials=168
```

- Spawn frame after frustum+distance culling: 180 draw calls, 23,508 tris
  rendered at 2,548 m nearest distance; at the approach point (nearest
  `Li01_08` 639 m) 165 draws / 17,016 tris rendered.
- Memory at spawn (Android `dumpsys meminfo com.freelancer.android`):
  total PSS 214,541 KB (~209.5 MiB), total RSS 301,376 KB (~294.3 MiB),
  Graphics 121,536 KB, Native Heap PSS 46,855 KB. Texture buffer estimate
  uploaded by the renderer: 14.4 MB RGBA; geometry buffers ~4.8 MB total
  (133,842 expanded vertices × 32 B + 133,842 uint32 indices).
- Draw-call/triangle stats are honest per-frame culling counts; the
  1,167/44,614/232,340 numbers are loaded totals before culling.

## Device verification — VERIFIED

- APK built with `ANDROID_HOME=... ./gradlew assembleDebug --offline`
  (BUILD SUCCESSFUL), installed with `adb install -r`; APK arm64-v8a only
  (`lib/arm64-v8a/libfreelancervk.so`).
- FPS: 600 presented frames from 19:42:44.951 to 19:42:54.955 =
  10.004 s -> 59.98 fps; HUD reported `fps=60` at spawn and in flight.
- Flight controls: throttle swipe on right zone accelerated 0 -> 160 m/s;
  flight log moved from spawn `(-35763, 300, -23050)` to
  `(-35763, 300, -25073)` with nearest `Li01_08` distance 2,548 -> 639 m.
- Screenshots:
  - `reports/evidence/session13-spawn.png` — spawn view facing Manhattan
    station `Li01_08` with HUD.
  - `reports/evidence/session13-approach.png` — after throttle approach,
    station close at nearest ~639 m.
- Lifecycle spot-check: HOME logged `onPause` + `surfaceDestroyed`;
  relaunch logged `surfaceCreated 2115x1080`, reloaded Li01 140/140 and
  presented first frame again.
- Test cleanup: game force-stopped after testing
  (`adb shell am force-stop com.freelancer.android`). Device PIN was never
  committed, logged, or reported.

## Host tests — VERIFIED

`ctest --test-dir build-host --output-on-failure`: 7/7 passed —
`ini_test`, `utf_test`, `geometry_test`, `material_test`, `vfs_test`,
`flight_test`, `system_test`.

`system_test` synthetic fixture verifies:
- universe.ini -> `Systems/Li01/Li01.ini` path resolution,
- `[Object]` pos/rotate/archetype parsing, shiparch and solararch resolution,
- model/material-library path normalization,
- missing archetype and missing model file are counted/named and skipped,
- transform math for rotation/translation (`objectModelMatrix`).

Real-data read-only sanity (same library): `file=DATA/UNIVERSE/Systems/Li01/Li01.ini
total=140 resolved=140 uniqueModels=32 libs=25 failures=0`; coordinate range as above.

## Files changed

- `engine/fldata/include/fldata/system.h`
- `engine/fldata/src/system.cpp`
- `engine/fldata/tests/system_test.cpp`
- `engine/fldata/CMakeLists.txt`
- `app/src/main/cpp/main.cpp`
- `memory/STATUS.md`, `memory/FEATURES.md`, `memory/DECISIONS.md`
- `reports/SESSION-0013.md`, `reports/evidence/session13-spawn.png`,
  `reports/evidence/session13-approach.png`
