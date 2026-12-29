# SESSION 0027 — Bar NPCs and rumours (GitHub Issue #27)

Date: 2026-12-30
Device: SM-S908E (Android, arm64-v8a)
Branch: master

## Scope
Parse retail `DATA/MISSIONS/mbases.ini` bar rooms/NPCs for the docked base, resolve
real NPC names, affiliations, rooms, mission offers, rumours and bribe offers at
runtime from the resource string tables, select one rumour per NPC deterministically
per base/visit, show them in the docked base panel, and wire NPC bribe buttons to the
existing TASK-0025 faction bribe logic.

## What changed
- **New `fldata::bar`** (`engine/fldata/include/fldata/bar.h`,
  `engine/fldata/src/bar.cpp`, wired into `engine/fldata/CMakeLists.txt`):
  - Parses `[MBase]` / `[BaseFaction]` / `[GF_NPC]` sections from
    `DATA/MISSIONS/mbases.ini`: room, nickname, individual name id, affiliation
    faction, mission-offer flags/type, rumour ids, and `bribe` faction/cost/info ids.
  - Deterministic FNV-1a seeding from `(base nickname, visit number)` xor NPC
    nickname selects one resolved rumour per NPC per dock visit. No retail text is
    stored in the repo; all names/rumours/bribe templates resolve through
    `fldata::resource::NameResolver` at runtime.
- **Native bridge** (`app/src/main/cpp/main.cpp`): `nativeGetBarVersion`,
  `nativeGetBarNpcs` (active base, visit counter, notice, serialized bar rows with
  room/NPC/affiliation/missions/rumour/bribe fields) and
  `nativeRequestBribeFaction` reusing the TASK-0025 faction bribe calculation and
  reputation mutation. Bribe offer templates format target faction and live cost.
  Log line `FLANDROID: bar: base=... visit=... npcs=...` at dock.
- **Android UI** (`app/src/main/java/com/freelancer/android/MainActivity.java`):
  bar NPC section in the docked base scroll panel with NPC name/affiliation,
  mission availability/type, quoted rumour, and BRIBE offer text/button per bribe
  offer; refreshes when docked/bar version changes; notice line included.
- **Resource infocard text** (`resource.h/.cpp`): `NameResolver::infocardText`
  stores plain-text extraction of RT_HTML/RDL payloads for runtime infocard text
  (used where bar text is infocard-backed; no markup/asset files added).
- **Tests** (`engine/fldata/tests/bar_test.cpp`, CTest `bar_test`): synthetic
  `mbases.ini` fixture checking room/NPC parsing, affiliation/name resolution,
  mission-offer flags, deterministic visit-based rumour selection, bribe offers,
  missing-data behavior, and real-data probe reported separately below.

## Verification
- **VERIFIED** — host build + CTest 19/19 passed, including new `bar_test`
  (`100% tests passed out of 19`, `bar_test` 0.12 s).
- **VERIFIED** — `./gradlew :app:assembleDebug` exit 0; debug APK installed on
  SM-S908E; app launched docked at Newark Station (`Li01_08_base`), logcat:
  `FLANDROID: bar: base=Li01_08_base visit=1 npcs=13`.
- **VERIFIED** — device screenshots:
  - `reports/evidence/session27_bar_detail.png` — Newark bar NPC card with real
    name/affiliation and real rumour quote.
  - `reports/evidence/session27_bar_panel.png` — docked base panel with bar
    section, real NPC quote, bribe offer text and BRIBE button, rep/credits.
  - `reports/evidence/session27_bar_bribe.png` — real Liberty Police bribe offer
    template formatted with live faction/cost and BRIBE button.
  - `reports/evidence/session27_bar_bribe_paid.png` — after tapping BRIBE:
    credits `$3000 -> $2342` (cost `$658`), Interspace Commerce rep
    `+0.14 -> +0.17` in panel/HUD, save persisted `docked=1 station=Li01_08_base`.
- **VERIFIED** — flight HUD logcat while docked: `fps=60 draws=293 tris=26345`,
  `pop=16/16`; render loop unchanged, no framerate regression observed.
- **VERIFIED** — no retail files modified/committed; device retail dirs untouched.
- **IMPLEMENTED-UNVERIFIED** — exact retail mission/vignette dialogue variants
  and other bases/systems beyond the Newark probe (loader is data-driven; synthetic
  test covers non-Newark fixture); 3D bar interior/characters, voice lines and
  campaign NPC scripting are out of scope/NOT-STARTED as stated in the issue.
- **NOT-STARTED** — 3D bar interior/characters, voice lines, campaign NPC scripting.

## Commits / CI
- **VERIFIED** — commit `9891f36` (TASK-0027) pushed to `main`; GitHub Actions run `52626771240` green: `host-tests` passed (CTest 19/19) and `build` passed (debug APK + artifact upload).
- **VERIFIED** — GitHub Actions result confirmed for final memory/report record commit after push.

## Acceptance checklist
- [x] Bar NPCs + real rumour text at Newark (and data-driven elsewhere) — VERIFIED
      at Newark on device; general path IMPLEMENTED-UNVERIFIED beyond Newark.
- [x] Deterministic per base/visit seeding documented; no retail text committed
      (runtime resolution only) — VERIFIED in `bar.cpp`/`bar_test`.
- [x] Synthetic tests parsing/selection; device screenshots bar panel + rumour,
      logcat — VERIFIED.
- [x] Bribe integration consistent with TASK-0025 — VERIFIED (credits/rep updated
      through shared helper; UI button calls `nativeRequestBribeFaction`).
- [x] No regressions; ~60fps; no retail files; no unlock code — VERIFIED 60 fps
      logcat; CTest 19/19; no retail files/unlock added.
