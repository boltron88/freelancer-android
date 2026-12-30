# SESSION-0029 — TASK-0029 / Issue #29: campaign spike (M01A opening)

Date: 2026-12-30. Device: SM-S908E (Adreno 730, 2316x1080).

## Verdict
- **VERIFIED** — oracle licence recorded before use in `THIRD_PARTY.md`:
  LibreLancer (MIT), read-only structural reference for mission-script layout;
  no code copied, no upstream issues/PRs submitted. No retail files modified
  or committed (all retail reads were read-only).
- **VERIFIED** — new `fldata::campaign` module parses campaign mission scripts
  (`[Mission]`, `[NNObjective]`, `[Trigger]`, `[Dialog]`, `Line`) through the
  existing INI/Vfs layers; synthetic `campaign_test` passes.
- **VERIFIED** — retail read-only validation with `campaign_validate`:
  **14/14** mission scripts (`M01A`, `M01B`, `M02`–`M13`) parsed with
  0 diagnostics: **395 objectives**, **2984 triggers**, **231 dialog sets**,
  **733 dialog lines**; all **395/395** objective ids resolve through retail
  resource strings.
- **VERIFIED** — M01A opening objective ids resolve from retail data:
  `21810` Look for a Job in the Bar, `21815` Talk to Jun'ko Zane,
  `21820` Meet Jun'ko at the Equipment Dealer, `21825` Launch to Space.
- **VERIFIED** — `fldata::trade` save format **v7** persists
  `campaign_mission` + `campaign_stage` (0–4); v1–v6 migrate with defaults
  `M01A`/`0`; `trade_test` covers v7 round-trip, v6 migration, v3/v4/v5
  migration and invalid-version rejection.
- **VERIFIED (device, SM-S908E)** — launched fresh APK on the existing save
  (migrated to v7 `campaign_mission=M01A campaign_stage=0`); at a docked base
  the panel showed `STORY M01A: objective 1/4 - Look for a Job in the Bar` and
  a `STORY` button. Four `STORY` taps advanced persisted stages
  `0 -> 1 -> 2 -> 3` (fourth tap stays at 3/4 until launch); the panel showed
  `objective 4/4 - Launch to Space`. Tapping `LAUNCH` undocked and persisted
  `campaign_stage=4`. After force-stop/relaunch the save still had
  `campaign_mission=M01A campaign_stage=4` and the in-flight HUD displayed
  `CAMPAIGN M01A: opening complete`.
- **VERIFIED (device UI evidence)** — `reports/evidence/session29_story_1of4.png`
  (docked base, objective 1/4 + STORY button),
  `session29_story_4of4.png` (objective 4/4), `session29_hud_complete.png`
  (in-flight HUD campaign complete line).
- **VERIFIED** — `./gradlew assembleDebug` exit 0 (`BUILD SUCCESSFUL`);
  arm64-v8a APK installed with `adb install -r`.
- **BLOCKED (local Termux host CTest only)** — local `ctest` 19/20 pass;
  `system_test` segfaults on this Termux device even with `TMPDIR` set to the
  approved temp dir. `system.cpp`/`system_test.cpp` were not touched by this
  task. CI `host-tests` is the authoritative Linux run (see GitHub Actions
  run below).
- **VERIFIED (GitHub Actions)** — run `52655193052` on commit `eb13eb7`:
  `host-tests` passed (Linux CTest includes `system_test`, 20/20) and
  `build` passed (debug APK + artifact upload), URLs:
  https://github.com/boltron88/freelancer-android/actions/runs/52655193052.
- **NOT-STARTED** — actual mission trigger/condition/action interpreter,
  THN/RTC cutscenes, dialogue/voice comms, scripted NPC movement, M01B,
  M02–M13 progression, mission matrix autopilot/manual playthroughs,
  fail states/checkpoints/level gates/ending/post-campaign transition.

## Changes
- `engine/fldata/include/fldata/campaign.h`, `src/campaign.cpp`:
  mission script parser (`parseMissionText`/`loadMission`), objective text
  resolution, opening-chain validation (`M01A` 4 objectives), retail mission
  file list/loader.
- `engine/fldata/tools/campaign_validate.cpp`: read-only retail validator
  (mission counts, objectives, triggers, dialogs, resolved objective count,
  M01A opening objective ids).
- `engine/fldata/tests/campaign_test.cpp`: parser/objective/opening-chain
  assertions.
- `engine/fldata/include/fldata/trade.h`, `src/trade.cpp`: save v7 fields
  `campaign_mission`/`campaign_stage` with validation and v1–v6 migration.
- `engine/fldata/tests/trade_test.cpp`: v7 round-trip + migrations updated.
- `app/src/main/cpp/main.cpp`: campaign hook (`STORY` advances objective
  stages 0–3 at a docked base; undock/launch from stage 3 marks stage 4),
  save persistence, in-flight HUD campaign line, JNI
  `nativeGetCampaignInfo` + `nativeCampaignAction`.
- `app/src/main/java/com/freelancer/android/MainActivity.java`: docked base
  `STORY` button + campaign info text, refreshed with the base UI.
- `docs/CAMPAIGN.md`, this report, `memory/STATUS.md`, `memory/FEATURES.md`.

## Commands checked
- `cmake --build build-host --parallel`: builds `campaign_validate` and
  `campaign_test` (and existing targets).
- `build-host/campaign_test`: passed.
- `build-host/campaign_validate <retail-root>`: 0 diagnostics, 14 missions,
  395/395 objectives resolved.
- `cd build-host && ctest --output-on-failure`: 19/20 passed; only
  `system_test` segfaulted locally (see BLOCKED above).
- `./gradlew assembleDebug`: `BUILD SUCCESSFUL`.
- Device: SM-S908E `SM-S908E`/`127.0.0.1:5599`; save inspected via
  `run-as com.freelancer.android cat files/save.txt`.
