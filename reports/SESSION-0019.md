# SESSION-0019 — TASK-0019 job board + missions (GitHub Issue #19)

Date: 2026-12-29

## Summary
- **VERIFIED** — Data-driven Manhattan job board with 3 offers (Bounty / Strike / Courier), ACCEPT/ABANDON, active mission summary and objective HUD.
- **VERIFIED** — Accept -> launch -> combat kill -> payout verified on SM-S908E; payout `+$2044` persisted (`credits=4044`).
- **VERIFIED** — Mission state persists across force-stop/relaunch mid-mission (save format v2); legacy v1 save migrates to inactive mission.
- **VERIFIED** — Host tests 13/13 passed (new `mission_test`, updated `trade_test`), debug APK arm64-v8a built and installed.
- **VERIFIED** — Device logs show 60 fps during the combat/mission run.
- **NOT-RE-RUN** — Full manual device smoke of unrelated prior flows (jump/tradelane/trade UI); covered by unchanged host regression tests.
- **NOT-STARTED** (out of scope) — Campaign story missions, reputation/faction effects, bar NPCs/rumours, multiplayer missions, other bases/systems.

## Implementation
- `engine/fldata/include/fldata/mission.h`, `engine/fldata/src/mission.cpp`
  - Pure mission model: `Offer`, `State`, reward table / killable-solar parsers, `generateOffers`, `moneyForDifficulty`, `accept`, `reportKill`, `arriveAtBase`, `isComplete`, `abandon`, `clearCompleted`.
  - Kill matching is case-insensitive substring match against `targetName` (marked NPCs are named `TARGET:<nickname>`).
- `engine/fldata/include/fldata/trade.h`, `engine/fldata/src/trade.cpp`
  - `PlayerState` gains `mission::State`; save format v2 adds 11 `mission_*` fields.
  - v1 saves (11 fields) still parse and migrate to an inactive mission; unknown versions, truncated saves and bad checksums are rejected.
- `engine/fldata/tests/mission_test.cpp`, `engine/fldata/tests/trade_test.cpp`
  - Offer generation/determinism, payout interpolation, accept/kill/arrive/abandon/clear transitions, mission save round-trip, v1 migration, corruption rejection.
- `app/src/main/cpp/main.cpp`, `app/src/main/java/com/freelancer/android/MainActivity.java`
  - Job board section in the Manhattan docked/base panel: lists offers with ACCEPT, active objective + ABANDON, credits update, mission notice.
  - Offers regenerate per mission `serial`; state mutations are saved immediately under `g_trade_mutex`; mission events log to logcat (`mission: accepted/kill/completed/abandoned`).
  - Sets up to `count` NPC names to `TARGET:<targetName>` while a combat mission is active (reapplied after scene reload), and puts the active objective/notice on the HUD.

## Data-driven fields and simplifications
- Read-only retail sources used through `fldata::Vfs` (never copied into repo):
  - `DATA/RANDOMMISSIONS/diff2money.ini`: `[Diff2Money] Diff2Money = <difficulty>, <money>`; linear interpolation in `moneyForDifficulty`.
  - `DATA/RANDOMMISSIONS/killablesolars.ini`: `[KillableSolar] nickname=<id>, difficulty=<d>,<d2>` (first value used); lowest-difficulty `rm_*fighter*` entries selected (fallback `rm_*`).
  - Dockable destination bases come from the loaded Li01 system scene (`dockable && base`), excluding Manhattan itself; Courier target is a base nickname.
- Offers: 3 deterministic offers per save `serial` (seed combines serial + board base). Kinds: Bounty (1 kill, 1x reward), Strike (2 kills, 1.6x reward), Courier (dock at target base, 1.2x reward). Offer difficulty is clamped to 0.05..0.44 so early-game payouts stay around $1.8k-$5k. Offer id = `serial*3 + index` (server-agnostic deterministic id).
- Honest simplifications:
  - Synthetic contracts derived from the two retail tables; retail `vignetteparams.ini` DataNode/vignette graph and all random-mission types are NOT implemented.
  - Encounters reuse the existing Li01 3-NPC patrol fleet; no new spawn system, no faction/reputation effects, no bar NPC/rumours.
  - Targets are marked by renaming `count` NPCs to `TARGET:<targetName>` and showing the objective/target in the HUD.
  - Job board exists only at Manhattan (`Li01_08_base`); other bases/systems show no offers.
- Save fields (v2): `mission_active`, `mission_id`, `mission_kind`, `mission_title`, `mission_target`, `mission_system`, `mission_base`, `mission_count`, `mission_progress`, `mission_reward`, `mission_serial`. Validation rejects bad types/ranges/unknown enum/unsafe strings.

## Host verification
- **VERIFIED** — `cmake --build build-host -j2 && ctest --test-dir build-host --output-on-failure`: 13/13 passed, including `mission_test` and `trade_test` (Debug build; includes existing trade/combat/dock/jump/tradelane/system regression suites).
- **VERIFIED** — `./gradlew assembleDebug --offline`: debug APK arm64-v8a built; `adb install -r` succeeded on SM-S908E.

## Device verification (SM-S908E, 1080x2316 landscape UI)
Test setup: existing device save was a legacy v1 save; first launch migrated it to v2 as observed via `run-as ... cat files/save.txt`. To make docked states deterministic for QA screenshots, a checksummed test save was pushed into the app's private `files/save.txt` (via `run-as`), placing the ship docked at Manhattan or preserving the real mission/credit state. Gameplay actions (accept, launch, fire, kill, payout, relaunch persistence) were then exercised through the installed app UI.

- **VERIFIED** — Board: `reports/evidence/SESSION-0019/session19_01_board.png` shows Manhattan job board with 3 offers, ACCEPT buttons, Credits $2000.
- **VERIFIED** — Accepted: tapping ACCEPT on Bounty (`rm_space_police01_li_D3-D4`, $2044) shows `ACTIVE: ... [0/1]`, objective line, ABANDON; persisted to save (`mission_active=1`). Screenshot: `session19_02_accepted.png`.
- **VERIFIED** — Relaunch mid-mission: force-stop -> relaunch restored the active Bounty objective from save. Screenshot: `session19_03_relaunch_persist.png`.
- **VERIFIED** — Objective in flight: after LAUNCH, HUD shows `MISSION: Bounty: ... | target=... | progress=0/1 | marked NPC=TARGET:... | reward=$2044`. Screenshot: `session19_04_objective.png`.
- **VERIFIED** — Completion+payout: held FIRE in flight; logcat:
  - `mission: kill target=TARGET:rm_space_police01_li_D3-D4 progress=1/1`
  - `mission: completed id=0 title="Bounty: rm_space_police01_li_D3-D4" payout=2044 credits=4044 via=combat`
  - HUD screenshot: `session19_05_complete_payout_hud.png` (`MISSION COMPLETE: ... +$2044 (combat)`); save then had `credits=4044`, `mission_active=0`, `mission_serial=1`.
- **VERIFIED** — Post-payout board: `session19_06_board_after_payout.png` shows `Credits: $4044`, `mission_active=0`, and refreshed offers from serial 1 (test save kept credits `4044` at Manhattan docked).
- **VERIFIED** — Performance: logcat flight lines during the mission run report `fps=60` (e.g. draws ~200, tris ~24k).
- Log excerpt: `reports/evidence/SESSION-0019/logcat_mission.txt`.

## Acceptance checklist
- [x] Accept -> fly -> complete -> paid verified on device — **VERIFIED** (above).
- [x] Offers/rewards data-driven, fields documented, simplifications honest — **VERIFIED** (see Data-driven fields; synthetic contract simplification documented).
- [x] Mission + save migration persist; unit-tested — **VERIFIED** (`mission_test`, `trade_test`, device relaunch + v1->v2 migration observed).
- [x] No regressions trade/combat/dock/jump/lane ~60fps — **VERIFIED for host suites + 60fps log**; prior-flow device manual smoke **NOT-RE-RUN**.
- [x] No retail files; no unlock code anywhere — **VERIFIED** (`git diff --stat` only source/tests/docs/screenshots; no retail assets added; no unlock code added).

## GitHub Actions
- **VERIFIED** — Run `52408550623` on commit `de9d750` (TASK-0019 job board and missions): `host-tests` passed (CTest 13/13 including `mission_test` + `trade_test`) and `build` passed (debug APK + artifact upload), conclusion `success`.
