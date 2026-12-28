# SESSION-0014 — TASK-0014 targeting + docking (GitHub Issue #14)

Date: 2026-12-28
Device: Samsung SM-S908E (Adreno 730), Android 16; build `app-debug.apk`

## Labels

- **VERIFIED** — Target -> dock -> base screen -> launch cycle on device, with screenshots.
- **VERIFIED** — Dockable determination from INI data documented and implemented; target info shows real fields honestly.
- **VERIFIED** — Docking state machine unit-tested (`docking_test`); host CTest 8/8 passed.
- **VERIFIED** — No regressions observed: Li01 still loads 140/140 objects / 32 models / 109 textures, ~60 fps; HOME/relaunch lifecycle still recreates surface and renders. APK build succeeded (arm64-v8a).
- **VERIFIED** — No retail files or unlock code committed; PIN not recorded anywhere.
- **NOT-STARTED** — Out-of-scope items: trading transactions, NPCs, missions, base interiors/rooms, audio. Also full docking path animation/autopilot not implemented (vertical-slice state machine + stub base screen only).

## What changed

- `engine/fldata/include/fldata/docking.h`: pure state machine `Free -> Docking -> Docked -> Launching -> Free` with `requestDock`, `requestLaunch`, `step`, fixed timings (dock 1.2 s, launch 1.0 s), invalid-request rejection.
- `engine/fldata/tests/docking_test.cpp`: unit test for valid/invalid requests, phase timers, and docked station index; registered in `engine/fldata/CMakeLists.txt` as `docking_test`.
- `engine/fldata/include/fldata/system.h` / `engine/fldata/src/system.cpp`: `SystemObjectInfo` now carries `archetype`, `archetypeType`, `base`, `idsName`, `dockable`; loader resolves them from `Li01.ini` + `solararch.ini`/`shiparch.ini`.
- `app/src/main/cpp/main.cpp`: global targeting/docking state in the render loop; `TARGET` cycles dockable system objects nearest-first; `DOCK` accepted only when phase is `Free`, target is dockable, and hull distance above object radius is `<= 500 m`; during `Docking`/`Docked`/`Launching` flight input is paused; launch repositions the ship outward to `radius + 900 m` with speed 0; target marker is projected through the camera view-projection matrix; HUD target info includes nickname, archetype/type, base, ids_name, dockability, range, hull range, dock-range flag, and phase. JNI exposes target info, base stub info, marker screen coords, dock phase, and target/dock/launch commands.
- `app/src/main/java/com/freelancer/android/MainActivity.java`: `TARGET` / `DOCK` buttons, green target bracket `View`, polled target/base/phase updates, opaque stub base screen with `LAUNCH` button; HUD/buttons hidden while docked.

## Dockable determination from data (documented)

The engine **derives** dockability from the imported retail INI data rather than a hardcoded list:

1. In `solararch.ini`/`shiparch.ini`, an `[Archetype]` is dockable when `type` (case-insensitive) is `STATION` **and** it has at least one `docking_sphere` entry whose first bracket token is `berth` or starts with `moor` (e.g. `[berth]` or `[moor_medium]`).
2. In a system INI (`Li01.ini`), each `[Object]` copies the resolved archetype's `dockable` flag.
3. Real data observed on device/desktop read-only dump:
   - `Li01_08` uses `Archetype = largestation1`; `largestation1` has `type = STATION` and `docking_sphere = [berth] ...` / `[moor_medium]` / `[moor_large]`, so `dockable = YES`; object has `base = Li01_08_base`, `ids_name = 196773`.
   - `Li01_02` uses `Archetype = planet_desored_1500`; `type = PLANET`, no dock mount, so `dockable = NO`.
4. Target info HUD is honest: it prints the actual resolved fields (`archetype`, `type`, `base`, `ids_name`), the current distance, hull distance (`range - object radius`), and `inDockRange` against the 500 m threshold. It does not claim full retail faction/reputation docking rules.

## Device test cycle (screenshots)

All screenshots are in `reports/evidence/` and were taken from the running final debug APK on SM-S908E; app force-stopped after testing.

1. `session14_01_target.png` — **VERIFIED** targeting: tapped `TARGET`; green projected bracket around Manhattan (`Li01_08`); HUD shows `Target: Li01_08 | archetype largestation1 (STATION) | base Li01_08_base | ids_name=196773 | dockable=YES | range=2548m | hull=1643m | inDockRange=NO (<=500m) | phase=Free`.
2. `session14_02_in_range.png` — **VERIFIED** approach/in-range: touch throttle approached station; HUD showed `range=1249m | hull=344m | inDockRange=YES`; `DOCK` enabled.
3. `session14_03_docking.png` — **VERIFIED** docking transition: tapped `DOCK`; HUD shows `phase=Docking`, target info and buttons disabled/dimmed while state machine runs.
4. `session14_04_base.png` — **VERIFIED** base screen stub: after 1.2 s state reached `Docked`; opaque base screen shows `BASE: Li01_08_base`, `Station: Li01_08`, `Archetype: largestation1 (STATION)`, `ids_name: 196773`, `STUB BASE SCREEN`, and `LAUNCH` button.
5. `session14_05_launching.png` — **VERIFIED** launch transition: tapped `LAUNCH`; HUD shows `phase=Launching`.
6. `session14_06_after_launch.png` — **VERIFIED** back in space: after 1.0 s state returned to `Free`, base screen/hud restored, speed 0, log position `(-35710, 517, -23875)`, nearest station `1804 m` (= radius 905 m + 900 m placement), target bracket still projected, controls active.

Measured on device during test: `fps=60`, `draws=168`, `tris=17068` in flight logs; `MainActivity` remained foreground; no native crash or ANR in logcat.

## Regression checks

- Host tests (**VERIFIED**): Debug CMake build, `ctest --test-dir ... --output-on-failure`: **8/8 passed** (`ini_test`, `utf_test`, `geometry_test`, `material_test`, `vfs_test`, `flight_test`, `docking_test`, `system_test`).
- APK build (**VERIFIED**): `./gradlew assembleDebug --offline` -> `BUILD SUCCESSFUL`, arm64-v8a `libfreelancervk.so` packaged.
- Li01 load (**VERIFIED**): startup log `140/140 objects, models=32 draws=1167 (1151 sys refs) tris=44614 (sys 232340) mats=168 tex=109`, `FIRST FRAME presented: extent 2115x1080`.
- Lifecycle (**VERIFIED**): `KEYCODE_HOME` then relaunch brought the task back with surface recreation, swapchain `2115x1080`, `FIRST FRAME presented`, same PID alive; no crash.
- No retail directory writes; screenshots and report contain no retail files or unlock codes.

## CI

**VERIFIED** — GitHub Actions run `52248963052` on commit `293a139` ("TASK-0014 targeting + docking vertical slice"): both jobs green (`host-tests` success, `build` success). URL: https://github.com/boltron88/freelancer-android/actions/runs/52248963052
