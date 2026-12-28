# SESSION-0016 — TASK-0016 tradelane travel (GitHub Issue #16)

Date: 2026-12-29
Device: SM-S908E, debug **arm64-v8a** APK built in Termux.

## Result

- **VERIFIED** — Retail Li01 tradelane ring graph from data: 78 `TRADELANE_RING` objects, 10 lanes, 0 unresolved rings; graph derived from `prev_ring` / `next_ring` / `tradelane_space_name` in `Li01.ini` and `TRADELANE_RING` archetype type (no hardcoded routes).
- **VERIFIED** — Target cycle includes tradelane rings; projected marker + target info show lane id, ring role (`Start` / `Middle` / `End`), prev/next chain, origin/destination text ids, mount range (`<=900 m`) and `EnterLane=YES/NO`.
- **VERIFIED** — Device forward lane travel: `Li01_Trade_Lane_Ring_16` -> lane 260920 (5 rings) -> destination text id 261658; aligned to ring, accelerated along all rings to 4500 m/s, exited 350 m past far ring, controls restored automatically.
- **VERIFIED** — Device reverse lane travel: from far end, target ring auto-selects the only neighbour (back up the lane) and travels back to text id 196776; controls restored.
- **VERIFIED** — Early exit via `EXIT LANE`: freezes/cancels lane motion at current position, restores free-flight controls and speed state, logs `Tradelane exit`; no crash.
- **VERIFIED** — Lifecycle mid-transit: HOME mid-lane destroys the surface, transit safely stops; returning reloads the scene at the dev spawn with lane state Idle, no crash. (Lane progress is not retained across Activity/surface loss; it safely cancels/reloads.)
- **VERIFIED** — No regression: 60 fps in flight/transit logs, normal Li01 spawn dock targeting still works, jump gate Li01->Li02 still completes with updated reload path, app force-stopped after tests.
- **IMPLEMENTED-UNVERIFIED** — Other systems' lanes and UI polish (lane disruptors, NPC traffic, lane sounds) are not part of this task; only Li01 was device-tested (retail graph build tested on Li01).

## Implementation

- `engine/fldata/include/fldata/system.h`, `engine/fldata/src/system.cpp`: parse `prev_ring`, `next_ring`, `tradelane_space_name`, and `TRADELANE_RING` type.
- `engine/fldata/include/fldata/tradelane.h`, `engine/fldata/src/tradelane.cpp`: pure graph builder validating missing/asymmetric/cyclic/dangling links, role assignment, and transit state machine (`Idle` / `Align` / `Transit`) with entry direction selection, speed ramp, ring-to-ring cruise, exit offset and cancel.
- `engine/fldata/tests/tradelane_test.cpp` + CMake test registration: synthetic graph/transit tests (forward, reverse, malformed chains, range guard, early exit) and optional retail Li01 validation (`FL_RETAIL_ROOT` or device path); CI skips retail when data absent.
- `app/src/main/cpp/main.cpp`: builds/remaps lane graph on scene load, target HUD/marker fields, `Tradelane` HUD state/destination, ENTER/EXIT command handling, transit step driving ship pose, early exit, debug logging. Test-only launch extra `devNearLane=true` spawns 600 m before the first lane start ring facing along the lane.
- `app/src/main/java/com/freelancer/android/MainActivity.java`: `ENTER LANE` / `EXIT LANE` button states, target polling, `nativeRequestTradelane`, `nativeSetDevNearLane`.

## Data validation (read-only retail)

- `Li01.ini`: 78 lane rings in 10 chains; lane chain endpoints have `tradelane_space_name` text ids (e.g. forward lane 260920: 196776 -> 261658; reverse destination 196776).
- Host test output: `retail Li01: 78 rings, 10 lanes verified`.

## Device test cycle (screenshots)

All screenshots in `reports/evidence/` from the final debug APK on SM-S908E.

1. `reports/evidence/SESSION-0016_01_spawn.png` — **VERIFIED** `devNearLane` spawn near `Li01_Trade_Lane_Ring_16`, 600 m, 60 fps.
2. `reports/evidence/SESSION-0016_02_target.png` — **VERIFIED** target selected: `Li01_Trade_Lane_Ring_16 [TRADELANE_RING]`, `| Tradelane lane=260920 role=Start prev=none next=Li01_Trade_Lane_Ring_17 origin=196776 dest=261658 inLaneRange=YES (<=900 m) EnterLane=YES`; marker visible; button `ENTER LANE`.
3. `reports/evidence/SESSION-0016_03_transit.png` — **VERIFIED** transit state HUD: `Tradelane: Transit lane=260920 dest=261658 speed=... ring=1/5` (early align/cruise), button `EXIT LANE`, marker at destination side; log `Tradelane enter: lane=260920 dest=261658 rings=5 speed=...`.
4. `reports/evidence/SESSION-0016_04_transit_mid.png` — **VERIFIED** mid-lane HUD: transit speed > 3600 m/s, ring progress 2/5, ~60 fps; position moves along ring chain.
5. `reports/evidence/SESSION-0016_05_arrived.png` — **VERIFIED** arrival log `Tradelane complete: lane=260920 dest=261658 at (-11335, 0, -78774)`; ship 350 m past far ring, `nearest Li01_Trade_Lane_Ring_20 350 m`, free-flight HUD restored; target/EnterLane state consistent.
6. `reports/evidence/SESSION-0016_06_reverse_transit.png` — **VERIFIED** reverse direction: target far ring, enter back down lane; HUD `Tradelane: Transit lane=260920 dest=196776 ...`.
7. `reports/evidence/SESSION-0016_07_reverse_arrived.png` — **VERIFIED** reverse completion log `Tradelane complete: lane=260920 dest=196776 ...`; free-flight restored at start end.
8. `reports/evidence/SESSION-0016_08_early_exit.png` — **VERIFIED** early exit: log `Tradelane exit: early exit at (810, 0, -57342)`; aircraft remains at exit position, target nearest ring out of range, buttons restored (`TARGET` / `DOCK`), speed/attitude unchanged.
9. `reports/evidence/SESSION-0016_09_lifecycle_resume.png` — **VERIFIED** lifecycle mid-transit: HOME at ~1.5 s into transit, surface lost, return reloads scene at dev spawn near ring16 600 m with lane Idle; no crash and no stuck input state.
10. `reports/evidence/SESSION-0016_10_normal_spawn.png` — **VERIFIED** normal startup (no extras) still spawns near `Li01_08` at 2548 m with dockable/object draws intact, 60 fps.

## Regression checks

- Host CTest **VERIFIED**: `10/10` passed (`ctest --test-dir ... --output-on-failure`), including new `tradelane_test`; retail Li01 optional check printed `78 rings, 10 lanes verified`.
- APK build **VERIFIED**: `./gradlew assembleDebug --console=plain` -> `BUILD SUCCESSFUL`.
- Device regression **VERIFIED**: normal launch screenshot above; jump gate Li01->Li02 still loads after `devNearGate` + target + JUMP (log showed Li02 scene load, 60 fps); docking/jump unit tests pass. No ANR/crash; app force-stopped after tests.

## Memory / fps

- Transit logs: 60 fps average during align/cruise; no GPU memory growth observed across forward/reverse scene travel (same Li01 scene; no texture re-upload). PSS not separately re-measured this session (not claimed).

## CI

**VERIFIED** — GitHub Actions run `52381812601` on commit `8457e67` ("TASK-0016 tradelane travel"): `build=success`, `host-tests=success` (CTest 10/10). URL: https://github.com/boltron88/freelancer-android/actions/runs/52381812601
