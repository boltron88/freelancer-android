# SESSION-0032 — M01A space slice (Issue #32)

Date: 2026-12-31
Scope: TASK-0032 / M01A space objectives from launch through the Li01 trade-lane
section, with save/load and device evidence.

## Status summary
- **VERIFIED (host)** — CTest 21/21 after adding M01A space runtime regression
  (`campaign_test`), hostile auto-aim preference (`npc_test`) and campaign-slot
  spawner cap (`population_test`).
- **VERIFIED (build)** — `./gradlew assembleDebug --offline` exit 0;
  `adb install -r app/build/outputs/apk/debug/app-debug.apk` exit 0 on SM-S908E.
- **VERIFIED (device, SM-S908E)** — Li01 M01A space runtime advanced by retail
  script triggers from the first hostile objective (`mlog_21830`) through comm /
  NN objective changes (`mlog_tl1` → `mlog_docktl`) to trade-lane entry,
  trade-lane transit and exit (`mlog_meettransports`):
  - After engaging the spawned Order hostiles, save state showed
    `campaign_objective=mlog_tl1`, then `campaign_objective=mlog_docktl`
    (observed kills progressed 2 → 3 → 5; mission ships `o_hostile1..5` alive
    before combat).
  - `mlog_docktl` targeted trade-lane ring `lane=260917 role=End ... EnterLane=YES`
    at 552 m from the player (`inLaneRange=YES`).
  - Dock/Enter-lane button triggered
    `Tradelane enter: lane=260917 dest=5621 rings=6 speed=0`, immediately
    followed by campaign log:
    `campaign m01a: objective=nn_objsoon, objective_history text="Look for a Job in the Bar"`
    and `campaign m01a: comm="escort:DX_M01_0420_KING"` — proving the retail
    `tle_p1_docked` trigger (`Cnd_TLEntered Player, Ring146, Ring145`) fired.
  - After 6-ring transit completed (`Tradelane complete`), the lane-exit trigger
    fired and save showed `campaign_objective=mlog_meettransports` at
    `pos=3860.87891,0.0515899658,-50183.0391`.
  - **Trade-lane section completed on device** (objective after lane exit
    `mlog_meettransports`); full M01A after the lane section is NOT-STARTED.
- **VERIFIED (device mid-mission save/load)** — After reinstalling the debug APK
  over the active mission (activity restart), Continue restored the mid-mission
  space save: `pos=-7615.36865,0.0515899658,-43010.8008`, yaw 4.26324415,
  `campaign_objective=mlog_docktl`, active mission ships and triggers intact.
  Later in the session, a final force-stop/relaunch harness step accidentally
  reset the device test save to New Game (fresh M01A at Manhattan); the device
  currently holds that fresh save, not the completed-lane save.
- **IMPLEMENTED-UNVERIFIED** — full M01A space runtime beyond the lane section
  (escort rendezvous, later encounters, mission success/fail, checkpoints after
  `mlog_meettransports`), voice/MP3 dialogue playback, perfect NPC combat AI.

## What changed
- `engine/fldata/{include/fldata/campaign.h,src/campaign.cpp}`: M01A mission
  entity parsing (`MsnShip`/`MsnFormation`/`NPC`/`ObjList`), space runtime state
  (`SpaceShip`/`SpaceComm`, timers, positions, fired triggers), M01A space
  conditions/actions, comm queue, scripted volley and runtime save/restore
  tokens (`rt.*`), plus `TLEntered`/`TLExited` condition matching.
- `app/src/main/cpp/main.cpp`: campaign space tick/init, HUD objective/comm
  display, mission NPC slot sync, combat/maneuver/ship-destroy reporting,
  SpaceEnter and **TLEntered/TLExited dispatch** on lane entry, per-segment
  transit and lane completion, autosave on campaign dirty.
- `engine/fldata/src/npc.cpp`: player auto-aim prefers a hostile target in the
  firing cone when present, falling back to the old nearest-active behavior for
  neutral targets; regression in `tests/npc_test.cpp`.
- `engine/fldata/src/population.cpp`: spawner counts all occupied NPC slots
  (campaign mission NPCs use `zoneIndex == -2`) and stops if a group spawns no
  ships; regression in `tests/population_test.cpp`.
- `app/src/main/java/com/freelancer/android/MainActivity.java`: logs target-info
  changes (used to select the trade-lane ring through the TARGET button).
- `engine/fldata/tests/campaign_test.cpp`: M01A space regression plus
  `TLEntered`/`TLExited` trigger dispatch assertions.

## Device test notes
- Device: SM-S908E (2316x1080, Surface 2115x1080), ADB loopback.
- Automated touch control used `adb shell input swipe/tap`; the device screen
  was occasionally taken over by Android Auto (`projection.gearhead`) during
  the session, so the test run temporarily disabled that user package and
  re-enabled it afterwards (`pm enable --user 0 com.google.android.projection.gearhead`).
- The SM-S908E was left with the game force-stopped and the test save reset to
  fresh New Game after the final harness step.

## Screenshots (`reports/screenshots/session-0032/`)
- `space_objective_21830.png` — early space objective screenshot from the
  M01A space run (`mlog_21830` phase; captured earlier in the session).
- `space_mlog_docktl_ring146.png` — targeting `Trade_Lane_Ring` (`EnterLane=YES`)
  with the dock/enter-lane button available near Ring 146.
- `space_tradelane_transit.png` — in trade-lane transit (`Tradelane: Transit
  lane=260917 dest=5621`).
- `space_lane_exit_objective.png` — in Li01 space after lane exit.
- `space_meettransports_objective.png` — post-lane HUD with objective advanced
  to `mlog_meettransports`.

## Checks run
- `cmake --build engine/fldata/build --parallel` + `ctest --test-dir
  engine/fldata/build --output-on-failure` → 21/21 passed.
- `./gradlew assembleDebug --offline` → BUILD SUCCESSFUL.
- `adb install -r app/build/outputs/apk/debug/app-debug.apk` → Success.
- Device logs/save observations listed in Status summary above.

## GitHub Actions
- **VERIFIED** — run `52878904612` on code commit `fe46b97`: `host-tests`
  passed and `build` passed (`https://github.com/boltron88/freelancer-android/actions/runs/52878904612`).
  A report-only follow-up commit records this result; re-check the final commit
  run if strict per-SHA green verification is required.
