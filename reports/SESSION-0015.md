# SESSION-0015 — TASK-0015 jump gate travel (GitHub Issue #15)

Date: 2026-12-29
Device: Samsung SM-S908E (Adreno 730), Android 16; build `app-debug.apk` (arm64-v8a)

## Labels

- **VERIFIED** — Li01 -> Li02 -> Li01 jump gate travel on device: target `Li01_to_Li02`, JUMP in range, 2.5 s transition with fade, scene unload/reload, arrival at `Li02_to_Li01`, return jump to `Li01_to_Li02`, controls restored.
- **VERIFIED** — `JUMP` button is enabled only in range (`inJumpRange=YES`, <=1000 m hull/surface distance); out-of-range gate shows `JUMP` disabled and tapped input does not start a jump (no log/state change).
- **VERIFIED** — Destination load failure returns to origin system without crash: temporarily renamed app-private imported `LI02` copy (`run-as` only; retail untouched and restored after test), error shown in HUD on Li01, app stayed foreground.
- **VERIFIED** — HUD shows current system name/nickname after arrival (`Li02` / `Li01`) and target info includes jump fields.
- **VERIFIED** — Goto metadata parsed from real system INI: `Li01_to_Li02` (`JUMP_GATE`) -> dest `Li02`, exit `Li02_to_Li01`; `Li01_to_Li03_hole` (`JUMP_HOLE`) -> dest `Li03`, exit `Li03_to_Li01_hole`.
- **VERIFIED** — Synthetic tests: `system_test` covers goto resolution; new `jump_test` covers range, invalid/non-jump target, request/step state machine, fade, reset; host CTest **9/9 passed**.
- **VERIFIED** — APK build succeeded (`./gradlew assembleDebug`, arm64-v8a); no regressions in Li01/Li02 loads, ~60 fps, no native crash/ANR. PSS and texture-cache reuse measured before/after.
- **VERIFIED** — No retail files or unlock code committed; PIN not recorded/logged/reported. No proprietary assets added.
- **NOT-STARTED** — Out-of-scope: jump hole routing/wormhole visuals, system map/nav routes, autopilot/trade lanes, missions, trading, NPCs, audio, full campaign. No URL launch jump or gate animation beyond fade.

## What changed

- `engine/fldata/include/fldata/system.h`, `engine/fldata/src/system.cpp`: `SystemObject` now carries `isJumpGate`, `isJumpHole`, `gotoSystem`, `gotoObject`, `gotoEffect`; loader reads `goto = dest, exit[, effect]` and resolves `JUMP_GATE` / `JUMP_HOLE` archetype types.
- `engine/fldata/include/fldata/jump.h`: pure jump state machine (`Idle` / `Approach`), 2.5 s transition, 1000 m surface range, `validTarget`, `inRange`, `requestJump`, `step`, `fade`, `reset`, `errorMessage`.
- `engine/fldata/tests/jump_test.cpp`, `engine/fldata/tests/system_test.cpp`, `engine/fldata/CMakeLists.txt`: synthetic tests for goto parsing and jump state machine; test count 9.
- `app/src/main/cpp/main.cpp`: target cycle now includes jump gates/holes in addition to dockables; target HUD prints `inDockRange`, `inJumpRange`, `Jumpable`, `Jump`, `dest`, `exit`; JUMP command validates range and free phase; fixed-step transition moves ship from start to gate and fades clear color; on completion unloads scene, loads destination with `AssetStore` cache, spawns near `goto` exit gate at safe offset `radius + 600 m` facing outward; load failure reloads origin, restores pre-jump position/orientation, shows `Error: jump to <dest> failed; returned to <origin>`; jump controls/target input frozen while jumping.
- `app/src/main/java/com/freelancer/android/MainActivity.java`: `DOCK` button becomes `JUMP` for valid jump target, disabled unless in range; `nativeRequestJump`; HUD error line; `TARGET`/`DOCK` controls disabled during transition and polling continues.
- Test-only launch extra `devNearGate=true` (via `adb am start --ez devNearGate true`) spawns at the first valid jump gate in Li01 for reproducible near-gate QA; default false.

## Jump data observed (read-only retail data, not committed)

- `DATA/UNIVERSE/SYSTEMS/Li01/Li01.ini`: `Li01_to_Li02` archetype `jumpgate` (`JUMP_GATE`), `goto = Li02, Li02_to_Li01`; `Li01_to_Li03_hole` archetype `jumphole` (`JUMP_HOLE`), `goto = Li03, Li03_to_Li01_hole`; other Li01 jump gates/holes also resolve (`Li01_to_Li03`, `Li01_to_Li04_hole`, `Li01_to_Iw03`).
- `Li02` loads `95/95 objects`, `26 models`, `118` shared textures after jump; `Li01` returns to `140/140 objects`, `118` shared textures (cached, no duplicate texture uploads).
- Range rule used: surface distance `distance - object radius <= 1000 m`; target HUD prints both center range and hull/surface.

## Device test cycle (screenshots)

All screenshots in `reports/evidence/` from the running final debug APK on SM-S908E; app force-stopped after testing.

1. `session15_00_near_gate.png` — **VERIFIED** test spawn near `Li01_to_Li02` via `devNearGate`; HUD shows `Li01` scene, target none, FPS ~60.
2. `session15_01_target_in_range.png` — **VERIFIED** target selected: `Li01_to_Li02 [jumpgate/JUMP_GATE] ... inDockRange=NO (<=500 m) inJumpRange=YES (<=1000 m) | Jumpable: YES | Jump=JUMP_GATE dest=Li02`; button label `JUMP` enabled.
3. `session15_02_jump_approach.png` — **VERIFIED** transition start: log `Jump start: target Li01_to_Li02 -> Li02 (exit Li02_to_Li01) surface=813 m`; HUD shows `Jumping to Li02 (exit Li02_to_Li01) ...`, flight position moving toward gate, draws=1029, ~60 fps.
4. `session15_03_jump_fade.png` — **VERIFIED** fade/loading state captured at ~1.9 s after tap: HUD still `Jumping to Li02 ...`; clear color mixed toward light blue/white fade; no input accepted.
5. `session15_04_arrive_li02.png` — **VERIFIED** arrival in Li02 after 2.5 s + load: log `Li02: loaded 95/95 objects ... tex=118`, `spawn: Li02 near Li02_to_Li01 at (61738,0,-44109) yaw=0.95`, `Jump #1 complete`; HUD flight target none, `Li02_to_Li01` nearest 1324 m, facing outward; HUD scene info shows `Li02`.
6. `session15_05_li02_target_resp.png` — **VERIFIED** reciprocal targeting in Li02: `Li02_to_Li01 [jumpgate/JUMP_GATE] ... inJumpRange=YES | Jumpable: YES | dest=Li01`, button `JUMP`.
7. `session15_06_jump_return_approach.png` — **VERIFIED** return transition start: log `Jump start: target Li02_to_Li01 -> Li01 (exit Li01_to_Li02) surface=814 m`, HUD `Jumping to Li01 ...`.
8. `session15_07_arrive_li01.png` — **VERIFIED** return arrival: log `Li01: loaded 140/140 objects ... tex=118` (cache reused; 118 not 227), `spawn: Li01 near Li01_to_Li02 at (-84232,0,45400) yaw=-2.07`, `Jump #2 complete`; HUD scene shows Li01; controls restored.
9. `session15_08_fail_target.png` — **VERIFIED** failure test setup: app-private `LI02` folder temporarily renamed while app killed; launch spawns near gate, target selected in range.
10. `session15_09_fail_returned_li01.png` — **VERIFIED** destination load failure: after JUMP, log `Error: jump to Li02 failed; returned to Li01` path loads origin; HUD shows error `jump to Li02 failed; returned to Li01`, Li01 scene at pre-jump position, no crash; app-private `LI02` restored immediately after.
11. `session15_10_out_of_range_gate.png` — **VERIFIED** out-of-range guard: normal startup spawn, target `Li01_to_Li02` at 82,698 m with `inJumpRange=NO (<=1000 m)`, `JUMP` disabled; tapping its position logs no jump start.

## Memory / cache check

- `PSS before Li01->Li02: 220,323 KB`; after Li02 load: `209,356 KB`; before Li02->Li01: `209,258 KB`; after returning Li01: `230,392 KB`; SWAP PSS ~100–160 KB. No runaway growth across two scene switches; Android PSS varies with swap/allocator.
- Texture upload count: Li01 initial `tex=109 (14.4 MB)`; Li02 after jump `tex=118 (16.6 MB)`; return Li01 `tex=118 (16.6 MB)` — confirms `AssetStore` texture cache reuse rather than duplicate uploads.
- Li02 load: `models=26 draws=556 (540 sys refs) tris=20708 (sys 128941) mats=180`; Li01 load: `models=32 draws=1167 (1151 sys refs) tris=44614 (sys 232340) mats=168`.
- Logs show ~60 fps in flight and during transitions; no ANR/crash lines in logcat.

## Regression checks

- Host tests **VERIFIED**: `cmake --build engine/fldata/build -j4` then `ctest --test-dir engine/fldata/build --output-on-failure`: **9/9 passed**, including new `jump_test` and updated `system_test`.
- APK build **VERIFIED**: `./gradlew assembleDebug --console=plain` -> `BUILD SUCCESSFUL`, arm64-v8a `libfreelancervk.so` packaged.
- Normal Li01 startup unaffected: `140/140 objects, models=32 draws=1167, mats=168, tex=109`, target HUD, touch controls, HOME/launch cycle remained working.
- Failure/out-of-range paths verified on SM-S908E as above; app-private test rename restored, retail directories untouched.

## CI

**VERIFIED** — GitHub Actions run `52375136095` on commit `3dba393` ("TASK-0015 jump gate travel between systems"): `build=success`, `host-tests=success`. URL: https://github.com/boltron88/freelancer-android/actions/runs/52375136095
