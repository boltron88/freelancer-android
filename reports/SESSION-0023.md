# SESSION-0023 — TASK-0023 real names (GitHub Issue #23)

Status labels: **VERIFIED**, **IMPLEMENTED-UNVERIFIED**, **BLOCKED**, **NOT-STARTED**.
Executed Issue #23 only. Retail files were read-only; no retail file was copied
into the repo/APK. Resource DLLs were parsed as PE `.rsrc` data only; no DLL
code was loaded or executed.

## Oracle licence (recorded before use)
- **VERIFIED** — `THIRD_PARTY.md` records `treewyrm/freelancer` docs
  `docs/modules/RESOURCE.md` (MIT) before implementation; format reference
  only, no code copied.

## Implementation
- **VERIFIED** — New `engine/fldata/include/fldata/resource.h` /
  `engine/fldata/src/resource.cpp`:
  - Reads `EXE/freelancer.ini` `[Resources] DLL = ...` in order (7 retail
    libraries) through `Vfs::readFile`; PE resource directory is bounds
    checked and parsed directly from bytes.
  - Parses `RT_STRING` (type 6) UTF-16LE string tables using
    `(blockId-1)*16 + slot` resource IDs; parses `RT_HTML`/infocard (type 23)
    entries (raw HTML/UTF-8 bytes) and tracks infocard presence.
  - Language selection prefers 1033, falls back to neutral 0 when 1033 is
    absent; global resource IDs are `libraryIndex*65536 + localId`.
  - Exact ID -> DLL -> string mapping (verified against retail data):
    library order from `freelancer.ini` `[Resources]` is 0 `resources.dll`,
    1 `InfoCards.dll`, 2 `MiscText.dll`, 3 `NameResources.dll`,
    4 `EquipResources.dll`, 5 `OfferBribeResources.dll`,
    6 `MiscTextInfo2.dll`; `localId = (RT_STRING block_id - 1) * 16 + slot`.
    Type 6 `RT_STRING` entries are UTF-16LE names (empty slots skipped);
    type 23 `RT_HTML` entries are infocards (ids_info presence tracked, HTML
    not rendered). Verified samples: `196609 = New York`,
    `196768 = Battleship Missouri`; per-category counts below distinguish
    names (type 6) and infocards (type 23).
  - `resolveCommodityName` handles retail `goods.ini` `commodity` goods that
    omit `ids_name` by normalized nickname-to-loaded-name matching, with
    nickname fallback.
- **VERIFIED** — Data plumbing:
  - `system.cpp` already exposed `SystemObject.idsName`; HUD/base/target
    screens now resolve it via the resource resolver.
  - `fldata::trade::Commodity` carries `idsName` + `idsInfo` from `goods.ini`
    when present.
  - `fldata::dealer::ShipOffer` / `EquipOffer` and loaded ship/equipment
    entries carry `idsName` + `idsInfo` from `shiparch.ini` / goods files.
  - `fldata::mission::KillableSolar` parses `string_id`; `main.cpp` maps
    `329680 + string_id` into `OfferBribeResources.dll` strings so combat
    Bounty/Strike targets display real names (e.g. `Observation Post`) instead
    of raw `rm_*` nicknames, including inside mission descriptions.
  - Base/target/HUD labels, trader rows and transaction notices, ship dealer
    rows, equipment rows, mission board offers/active missions now display
    resolved names; fallback chain is resolved name -> nickname -> decimal
    ids number (last case when nickname is empty). Resolved strings are
    cached once in memory at scene init.
  - Corrected hardcoded `Manhattan` strings for the Li01 job board to the
    actual resource name for `Li01_08_base` (`Newark Station`) and system
    `Li01` (`New York`). Existing historical notes that called
    `Li01_08_base` "Manhattan" were mislabeled; `Li01_01_Base` is Planet
    Manhattan (`ids_name=196766`) and `Li01_08_base` is Newark Station
    (`ids_name=196773`), both **VERIFIED** from parsed strings.

## Verification
- **VERIFIED** — Host tests: CTest **16/16 passed** in debug build
  (`build/fldata-dbg`), including new synthetic `resource_test` (PE string
  table UTF-16LE decoding, 1033/neutral language fallback, infocard presence,
  freelancer.ini DLL list parsing, commodity name matching/fallback) and
  updated `mission_test` (`string_id` parsing).
- **VERIFIED** — Retail read-only validation via
  `engine/fldata/build/resource_validate` (full output in
  `reports/evidence/SESSION-0023/resource_validate.txt`):
  - 7 libraries, `names=13121`, `infocards=5307`, `warnings=0`;
    samples `196768 = Battleship Missouri`, `196609 = New York`.
  - `commodities entries 40`, `ids_name_fields 0/40` (retail goods.ini omits
    it), `name_match 40/40`.
  - `system_objects ids_name 2886/2891 ids_info 2648/2748`
  - `bases ids_name 261/261 ids_info 257/258`
  - `ships ids_name 69/69 ids_info 68/69`
  - `equipment ids_name 655/655 ids_info 655/655`
- **VERIFIED** — Device SM-S908E (serial via adb loopback, APK debug arm64-v8a
  built exit 0, installed):
  - Native startup log: `names: libraries=7 names=13121 infocards=5307
    warnings=0 load_ms=517 | systems 53/53 bases 197/197`; next relaunch
    `load_ms=295` (cached for session). `dumpsys meminfo` after startup:
    TOTAL PSS = 211,327 KB (Native Heap 37,339 KB line; TOTAL RSS 304,584
    KB). HUD screenshot reports `fps=60`; v4 save persisted across relaunch
    (flight save restored and loaded).
  - Trader screenshot: real names `Beryllium`, `Scrap Metal`, `Hydrocarbons`,
    `Oxygen` (raw nicknames only in brackets) —
    `reports/evidence/SESSION-0023/01_trader_commodities.png`.
  - Ship dealer: `Starflier`, `StarTracker` (OCR also `Starflier $0`) —
    `reports/evidence/SESSION-0023/02_ship_dealer.png`.
  - Equipment dealer: `Justice Mk I`, `Justice Mk II` —
    `reports/evidence/SESSION-0023/03_equip_dealer.png`.
  - Job board at Newark Station: heading `JOB BOARD - Newark Station
    (Li01_08_base) | New York`, offer `Bounty: Observation Post` —
    `reports/evidence/SESSION-0023/04_job_board.png` (crop OCR confirms the
    offer name).
  - HUD target/base: `MISSION: none (job board at Newark Station)`,
    `Target: Newark Station [largestation1/STATION] base=Newark Station
    ids_name=196773` — `reports/evidence/SESSION-0023/05_hud_target.png`.
- **IMPLEMENTED-UNVERIFIED** — Other systems/bases use the same resolver path
  but were not device-tested beyond Li01 (Newark Station / Planet Manhattan);
  infocard full HTML rendering is not added (only names are displayed;
  ids_info fields are carried for future use).
- **NOT-STARTED** — Infocard description panels, localized languages other
  than 1033/neutral, and non-Li01 dealer/market UI verification.

## CI
- **VERIFIED** — GitHub Actions run `52454787905` on TASK-0023 commit
  `fa0bd76`: `host-tests` passed (CTest 16/16) and `build` passed (debug
  arm64-v8a APK + artifact upload).

## Skipped / risk
- Infocard HTML bodies are not rendered or sanitized for display; only
  presence is tracked (no UI consumer yet).
- The `329680 + string_id` OfferBribeResources mapping follows the retail
  `freelancer.ini` resource order recorded in `THIRD_PARTY.md`; mods that
  reorder resource DLLs would need a data-driven library-index lookup.
