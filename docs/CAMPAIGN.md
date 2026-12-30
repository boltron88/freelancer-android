# Campaign spike (TASK-0029 / Issue #29)

Status: scope of Issue #29 is the **M01A opening sequence** (4 objectives) plus
data-driven mission-script parsing for the campaign files. Full M01A/M01B and
M02–M13 scripting is **NOT-STARTED**.

## Scope delivered
- **VERIFIED (host)** — `fldata::campaign` parses mission scripts
  (`[Mission]`, `[NNObjective]`, `[Trigger]`, `[Dialog]`, `Line =`) from BINI
  or text INI files via the existing `IniDocument`/`Vfs` layers.
- **VERIFIED (host, retail read-only)** — `campaign_validate` reads the 14
  retail mission scripts (`M01A`, `M01B`, `M02`–`M13`):
  14 missions / 395 objectives / 2984 triggers / 231 dialog sets / 733 dialog
  lines parsed; all 395 objective ids resolve through retail resources.
- **VERIFIED (retail M01A opening)** — the first four `[NNObjective]` entries
  resolve from retail `m01a.ini` and resources:
  1. `21810` — Look for a Job in the Bar
  2. `21815` — Talk to Jun'ko Zane
  3. `21820` — Meet Jun'ko at the Equipment Dealer
  4. `21825` — Launch to Space
- **VERIFIED (device)** — spike hook in the app: while docked, the base
  panel shows the current M01A objective and a `STORY` button. Each press
  advances one objective (objective 1/4 -> 4/4); undocking/launching from
  objective 4/4 marks the opening complete. The objective is persisted in
  save v7 (`campaign_mission`, `campaign_stage`) and survives
  force-stop/relaunch.
- **VERIFIED (device)** — in-flight HUD shows the current campaign line
  (`CAMPAIGN M01A [n/4]: ...`), then `CAMPAIGN M01A: opening complete` after
  the final launch.

## Save compatibility
Save format is **v7**. v1–v6 saves migrate with campaign defaults
(`campaign_mission=M01A`, `campaign_stage=0`); v7 validates mission token and
stage range (0–4) and falls back to defaults if invalid.

## Not implemented (out of scope of this spike)
- Actual mission trigger/dialogue/cutscene execution (`[Trigger]` conditions
  and actions, THN/RTC cutscenes, voice comms, scripted NPC movement).
- M01B, M02–M13 progression, mission-matrix autopilot/manual playthroughs,
  fail states/checkpoints/level gates/ending/post-campaign transition.

## Licence
- LibreLancer (MIT) was consulted only as a read-only structural oracle for
  mission-script layout; no code copied. Recorded in `THIRD_PARTY.md` before
  use. Retail files remain read-only and are never committed.
