# Campaign interpreter (TASK-0031 / Issue #31, TASK-0032 / Issue #32)

Status: bounded trigger interpreter for the **M01A opening and Li01 space
slice through the trade-lane section**. Full campaign playback (M01A after
`mlog_meettransports`, M01B, M02–M13), THN/RTC cutscene playback, 3D NPC
models/animation, voice sync, full fail states/checkpoints are **NOT-STARTED**.
Prior TASK-0029 parser still reads all 14 retail mission scripts.

## TASK-0032 space slice (VERIFIED on SM-S908E)
- M01A space runtime lives in `fldata::campaign::Interpreter`: spawns mission
  ships/formations/ObjLists, runs space comms/timers/positions and evaluates
  space trigger conditions/actions, with `rt.*` runtime save/restore tokens.
- Device run advanced from `mlog_21830` through comm/NN objectives `mlog_tl1`
  and `mlog_docktl`, entered trade lane `lane=260917` at Ring 146, and completed
  the 6-ring transit with objective `mlog_meettransports` after `TLExited`.
- Mid-mission save/load verified on device (reinstall/restart restored
  `mlog_docktl` at position `-7615,0,-43011` with triggers/ships intact).
- Evidence: `reports/SESSION-0032.md` and
  `reports/screenshots/session-0032/`.
- Remaining after the lane section (escort rendezvous, later M01A beats,
  mission success/fail and checkpoints) is **IMPLEMENTED-UNVERIFIED** or
  **NOT-STARTED**.

## Data-driven pieces now VERIFIED on device
- **M01A opening is trigger-driven** (no `STORY` cheat button): `newcharacter.ini`
  supplies starting package `ge_fighter`, ship/loadout, `money=2000`, base
  `Li01_01_Base`; save v8 stores campaign objective/triggers/pending dialogue
  (v1–v7 migration preserved, old saves show their existing stage objective).
- **Interpreter** (`fldata::campaign::Interpreter`) evaluates active triggers
  from `InitState = ACTIVE/INACTIVE` and dispatches events:
  `BaseEnter`, `BaseExit`, `LocEnter`, `CharSelect`, `PopUpDialogClose`,
  `MsnResponse`, `RTCDone`, `SpaceEnter/SpaceExit`.
- **Implemented condition verbs** (subset used by M01A opening): `Cnd_True`,
  `Cnd_BaseEnter`, `Cnd_BaseExit`, `Cnd_LocEnter`, `Cnd_CharSelect`,
  `Cnd_PopUpDialog`, `Cnd_MsnResponse`, `Cnd_RTCDone`, `Cnd_SpaceEnter`,
  `Cnd_SpaceExit`. Other retail conditions are parsed and counted but
  return false (**NOT-STARTED**, listed in census).
- **Implemented action verbs** (subset): `Act_ActTrig`, `Act_DeactTrig`,
  `Act_SetNNObj`, `Act_PopUpDialog` (title/text ids), `Act_SetTitle`,
  `Act_AddRTC`, `Act_RemoveRTC`, `Act_SetOffer`, `Act_SetShipAndLoadout`,
  `Act_RelocatePlayer`. Unimplemented verbs are recorded as unknown/bounded
  no-ops; full list in `reports/evidence/session31_census.txt`.
- **Dialogue/subtitles** resolve at runtime from retail resources: popup
  title/body ids (e.g. 21891/21925, 21892/21930, 21893/21935) and mission
  offer title/body (21800/21805) with speaker nickname from RTC `[Char] npc`
  (`juni`, shown as `JUNI`). No retail text is committed or embedded.
- **M01A opening verified on SM-S908E**: fresh launch/New Game resets save and
  starts docked at Planet Manhattan (`Li01_01_Base`); popup Objectives and
  Base Navigation -> Room Navigation -> bar objective (2/4) -> talk to Jun'ko
  -> equipment dealer offer (JUNI — MISSION 1) -> accept/decline/re-offer ->
  acceptance popup Saving and Status -> launch objective (4/4) -> launch
  triggers `BaseExit` and opening complete objective (`mlog_meetking`,
  opening complete). Save v8 survives force-stop/relaunch with stage 4 and
  opening-complete HUD line.
- **Dialogue cards** use the same overlay for mission offer and popup text;
  accept/decline and close actions dispatch `MsnResponse`/`PopUpDialogClose`.

## Census (retail, read-only; `tools/campaign_census`)
Run: `./build-host/campaign_census "$FREELANCER_ROOT"` — evidence
`reports/evidence/session31_census.txt`.
- 14 missions, 395 objectives, 2984 triggers, 231 dialog sets, 733 dialog lines,
  395/395 objective ids resolved.
- Full condition/action verb census with M01A counts is in the evidence file;
  M01A uses 254 triggers. Only the subset above is executed; all remaining
  verbs are **NOT-STARTED** and reported as unknown/unsupported.

## Still NOT-STARTED (out of scope for TASK-0031)
- M01B and M02–M13 progression, mission fail states/checkpoints/ending;
- THN/RTC cutscene playback, character models/animation/voice sync;
- Space combat objectives, jump gates/tradelane scripting, reputation/loadout
  actions beyond the M01A opening subset;
- Full dialogue set (`[Dialog]`) playback outside RTC offer/popup ids;
- Real-time condition waiting (`Cnd_Timer`, `Cnd_Dist*`, etc.).
