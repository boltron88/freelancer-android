# SESSION-0031 — TASK-0031 Campaign Interpreter (GitHub Issue #31)

Date: 2026-12-30 · Device: SM-S908E (Android) · Result: VERIFIED

## Task and TASK-0029 carry-overs
- **VERIFIED** — Replaced the `STORY`-button objective advance with a bounded
  trigger interpreter (`fldata::campaign::Interpreter`) driving the M01A
  opening from retail `m01a.ini` conditions/actions; no cheat button remains.
- **VERIFIED** — Dialogue text is resolved at runtime from retail resources
  and displayed with its speaker: popup titles/bodies (21891/21925,
  21892/21930, 21893/21935) and Jun'ko's mission offer (title 21800, body
  21805, speaker `juni` from `[Char] npc` in the RTC file, shown as `JUNI`).
- **VERIFIED** — New Game start state is loaded from `newcharacter.ini`
  (`newgame` loader): package `ge_fighter`, ship/loadout, `money = 2000`,
  base `Li01_01_Base` (Planet Manhattan); New Game resets save and docks at
  Manhattan. No `DEFERRED` label remains in title/menu.
- **VERIFIED** — TASK-0029 GitHub Actions result recorded: run `52655193052`
  on commit `eb13eb7` green (`host-tests` 20/20 and `build`). Current Actions
  result recorded below once run completes.
- **VERIFIED** — Old saves without campaign fields load unchanged:
  save format v8 adds `campaign_objective`, `campaign_triggers`,
  `campaign_pending`; v1–v7 parsers still accepted, v7 stage maps to its
  existing objective text; host `trade_test` full suite passes 21/21.

## Implementation
- `engine/fldata/include/fldata/campaign.h`, `src/campaign.cpp`:
  `Trigger::initState`; interpreter state (objective, active trigger set,
  RTC specs, offer, dialogue cue); condition matching for
  `Cnd_True/BaseEnter/BaseExit/LocEnter/CharSelect/PopUpDialog/MsnResponse/RTCDone/SpaceEnter/SpaceExit`;
  actions `Act_ActTrig/DeactTrig/SetNNObj/PopUpDialog/SetTitle/AddRTC/RemoveRTC/SetOffer/SetShipAndLoadout/RelocatePlayer`;
  bounded unknown-verb tracking; offer speaker/title/body resolution;
  `presentOffer`, `actionSpecs`, `openingStage`, `serializeActive/restoreActive`.
- `engine/fldata/src/newgame.cpp` + header: parses `DATA/CHARACTERS/newcharacter.ini`
  `[Package]` ship/loadout/money and `[Faction] base/package`.
- `engine/fldata/src/trade.cpp` + header: save v8 fields with v7→v8 migration;
  updated `trade_test`.
- `engine/fldata/tools/campaign_census.cpp`: read-only retail census of
  condition/action verbs with totals and M01A counts (`campaign_census` target).
- `app/src/main/cpp/main.cpp`: loads M01A mission/newcharacter from scene VFS;
  initializes/restores interpreter from PlayerState; dispatches `BaseEnter`,
  `BaseExit`, auto `LocEnter Bar`, and synthetic `Cityscape` on offer accept;
  `nativeCampaignAction` codes (1 talk, 2 offer, 3 close popup, 4 accept,
  5 decline); `nativeGetCampaignDialogue`, `nativeGetCampaignActions`,
  `nativeGetCampaignInfo`; HUD objective sync; new game uses newcharacter data
  and save now restores docked fresh start.
- `app/src/main/java/com/freelancer/android/MainActivity.java`: removes
  `STORY` button; adds trigger-driven campaign action buttons recreated from
  native action specs; adds dialogue/offer overlay with speaker/title/body,
  CLOSE or ACCEPT/DECLINE buttons; title/New Game text updated; refresh hook in
  trade UI polling.

## Trigger verb census (VERIFIED host, retail read-only)
Command: `./build-host/campaign_census "$FREELANCER_ROOT"` (evidence
`reports/evidence/session31_census.txt`).
- 14 missions, 395 objectives, 2984 triggers, 231 dialog sets, 733 dialog lines,
  395/395 objective ids resolved; M01A: 17 objectives, 254 triggers, 24 dialog
  sets, 80 dialog lines.
- Full condition/action verb counts retained in evidence file; documented
  implemented subset and NOT-STARTED remaining verbs in `docs/CAMPAIGN.md`.
  No LibreLancer oracle code used this session; no code copied; no new
  third-party dependency (`THIRD_PARTY.md` unchanged).

## Verification
- **VERIFIED (host)** — `cmake -S engine/fldata -B build-host && cmake --build build-host --parallel`
  clean warnings-free; `ctest --output-on-failure` **21/21 passed**
  (`campaign_test` extended for trigger flow, speaker, popup sequence, save
  restore; `trade_test` v8 round-trip + v1–v7 migration).
- **VERIFIED (build)** — `./gradlew assembleDebug --offline` exit 0.
- **VERIFIED (device SM-S908E)** — Installed APK; fresh launch/Continue title
  overlay showed docked Manhattan opening popup; New Game confirm reset save
  and docked at `Li01_01_Base` with `docked=1 station=Li01_01_Base`,
  `campaign_mission=M01A`, newcharacter ship/credits shown:
  `Ship ge_fighter`, `Credits 2000`.
  Observed sequence by screenshot + logcat:
  1. Objectives and Base Navigation popup (21891/21925), Close.
  2. Room and Base Navigation popup (21892/21930), Close; objective bar
     2/4 `Talk to Jun'ko Zane`, action `TALK TO JUN'KO IN BAR`.
  3. Talk action -> objective 3/4 `Meet Jun'ko at the Equipment Dealer`,
     action `EQUIPMENT DEALER: JUN'KO OFFER`.
  4. Offer shows `JUNI — MISSION 1` + retail objective/briefing text; Decline
     returns to equipment objective with re-offer action still available;
     re-offer works; Accept produces popup 21893/21935 (`Saving and Status`).
  5. Close popup -> objective 4/4 `Launch to Space`; Launch -> `BaseExit` ->
     objective `mlog_meetking`, `opening complete`, in-flight HUD line
     `CAMPAIGN M01A: opening complete`.
  6. Force-stop/relaunch after reaching complete stage: save reloads
     `campaign_stage=4 campaign_objective=mlog_meetking`, HUD still
     `opening complete`; screenshot `step9_save_resume.png`.
- **VERIFIED (old save)** — Existing v8 save survived reinstall/relaunch;
  v7 and earlier migration covered by host tests (device v7 file not needed for
  default path).
- **NOT-STARTED** — M01B/M02–M13 progression, THN/RTC cutscene playback,
  character models/animation/voice sync, mission combat/fail states after
  launch, full dialogue set playback beyond RTC popup/offer ids.

## Screenshots (`reports/screenshots/session-0031/`)
- `clean_launch.png` — title screen updated text + underlying M01A opening popup.
- `step1_objectives_popup.png` — Objectives and Base Navigation popup.
- `step2_room_navigation_popup.png` — Room Navigation popup after Close.
- `step3_bar_objective.png` — bar objective 2/4 + trigger-driven TALK action.
- `offer_juni_speaker.png` — equipment offer with JUNI speaker and retail text.
- `step_decline_reoffer_available.png` — Decline result, re-offer action visible.
- `step_reoffer_juni.png` — re-offer after Decline.
- `step_accept_objective_popup.png` — Accept triggers popup 21893/21935.
- `step7_launch_objective.png` — objective 4/4 Launch to Space.
- `step_launch_complete.png` — after Launch in space, opening complete.
- `step9_save_resume.png` — relaunch after force-stop resumes complete save.

## Files changed
- `engine/fldata/include/fldata/campaign.h`, `src/campaign.cpp`
- `engine/fldata/include/fldata/newgame.h`, `src/newgame.cpp` (new)
- `engine/fldata/tools/campaign_census.cpp` (new)
- `engine/fldata/include/fldata/trade.h`, `src/trade.cpp`
- `engine/fldata/tests/campaign_test.cpp`, `tests/trade_test.cpp`
- `engine/fldata/CMakeLists.txt`
- `app/src/main/cpp/main.cpp`, `app/src/main/java/com/freelancer/android/MainActivity.java`
- `docs/CAMPAIGN.md`, `memory/STATUS.md`, `memory/FEATURES.md`
- `reports/evidence/session31_census.txt`, `session31_validate.txt`
- `reports/screenshots/session-0031/` (11 PNGs)

## GitHub Actions
- **VERIFIED** — Run `52694432551` on commit `8924301`: `host-tests` success
  (CMake build + CTest 21/21) and `build` success (debug APK + artifact).
- TASK-0029 run `52655193052` on commit `eb13eb7`: `host-tests` success
  (20/20), `build` success.
