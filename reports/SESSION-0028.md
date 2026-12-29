# SESSION-0028 — TASK-0028 / Issue #28: death flow, HUD polish, controller support

Date: 2026-12-30. Device: SM-S908E (Adreno 730, 2316x1080).

## Verdict
- **VERIFIED** — death flow on device: hostile NPC hit -> player explosion +
  `SHIP DESTROYED` overlay with killer/faction, credit/cargo loss, mission
  failure text, 3 s timer -> respawn at saved home base with hull/shield
  restored. Logcat:
  - `npc: player destroyed by gd_bh_grp patrolp_bh_assault bh_elite #1 (gd_bh_grp)`
  - `death: killer=... deaths=1 creditsLost=100 cargoLost=5 missionFailed=0 home=Li01/Li01_08_base`
  - `death: respawned at base Li01_08_base in Li01 pos=(-37329,-102,-26612)`
- **VERIFIED** — death penalties persisted in save (read back with
  `run-as com.freelancer.android cat files/save.txt`): `credits=900` (from
  1000, 10% penalty), `cargo=` empty (all 5 units lost), `deaths=1`,
  `home_system=Li01`, `home_station=Li01_08_base`, `hull=1800 shield=821`
  after respawn.
- **VERIFIED** — death screen screenshot OCR:
  `SHIP DESTROYED / Killed by ... / Credits lost: 90 / Cargo lost: 0 units /
  Respawning at Newark Station...` (`reports/evidence/session28_death.png`).
- **VERIFIED** — HUD readout on device: hull/shield/throttle bars, speed,
  target/nearest-ship panel (name/faction/attitude/distance/shield/hull),
  credits, objective line, kills/NPC count, readable at 2316x1080, 59-61 fps
  (`reports/evidence/session28_space.png`, `session28_hud_final.png`).
- **VERIFIED** — host CTest 19/19 (`trade_test` death penalty + save v6
  migration, `npc_test` player death pending/revive); `assembleDebug` exit 0.
- **VERIFIED** — no retail files modified; no unlock code; temp debug hooks
  used only for the device death trigger were removed before final build
  (source grep clean, rebuild clean).
- **IMPLEMENTED-UNVERIFIED** — physical Bluetooth/USB gamepad axes on device
  (no gamepad paired). **VERIFIED** via `adb shell input keyevent` that
  controller DPAD steering changes aircraft yaw; A/B/X/Y and generic motion
  handlers are implemented in `MainActivity` and documented in
  `docs/CONTROLLER.md`. Precise blocker for physical verification: no
  Bluetooth/USB controller available in this session.
- **NOT-STARTED** — full campaign death narrative, multiplayer, settings menu
  (out of scope).

## Rules implemented
- On player hull <= 0: explosion at player, `playerDead=true`,
  `playerRespawnPending=true`, killer + faction recorded; player death count
  incremented.
- `fldata::trade::applyDeathPenalty`: all cargo lost; 10% credits lost
  (floor); `deaths` incremented. Mission active -> failed, faction
  `random_mission_failure` rep event applied, mission cleared; mission notice
  `Mission failed: ship destroyed`.
- Save format v6 adds `home_system`, `home_station`, `deaths`; v1-v5 saves
  migrate with defaults (`Li01`, `Li01_08_base`, `0`). Saving happens while
  holding the trade mutex before the death timer, so force-killing during the
  death screen cannot duplicate or lose the penalty.
- Respawn after 3.0 s: reload home system if needed, place outside home base
  (using `findHomeSpawn`), restore hull/shield, clear death overlay.
- Last docked base becomes home base (`homeSystem`/`homeStation`) on docking.
- HUD: formatted HULL/SHIELD/THROTTLE bars, SPEED, CREDITS, target panel with
  faction/attitude/distance, nearest-ship panel when no system target selected,
  objective/mission line unchanged; touch button positions unchanged.

## Files changed
- `engine/fldata/include/fldata/trade.h`, `engine/fldata/src/trade.cpp`
  (death penalty, save v6 home/deaths fields + migration)
- `engine/fldata/include/fldata/npc.h`, `engine/fldata/src/npc.cpp`
  (playerDead/death info, `revivePlayer`, explosion on player death, HUD bar
  helper/text)
- `engine/fldata/tests/trade_test.cpp`, `engine/fldata/tests/npc_test.cpp`
- `app/src/main/cpp/main.cpp` (death timer/screen/respawn, home spawn,
  HUD credits/throttle/target panel, JNI `nativeGetDeathInfo`)
- `app/src/main/java/com/freelancer/android/MainActivity.java`
  (death overlay, controller mapping DPAD/buttons/axes)
- `docs/CONTROLLER.md`

## Evidence
- `reports/evidence/session28_space.png` — in-space HUD after launch (bars,
  speed, target, mission).
- `reports/evidence/session28_hud_final.png` — final HUD with throttle/credits
  and nearest-ship target panel.
- `reports/evidence/session28_death.png` — death screen.

## Actions
GitHub Actions green on pushed commit (host-tests 19/19 + debug APK build).
