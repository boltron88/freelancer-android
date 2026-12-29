# SESSION-0022 — TASK-0022 ship + equipment dealers (GitHub Issue #22)

Status labels: **VERIFIED**, **IMPLEMENTED-UNVERIFIED**, **BLOCKED**, **NOT-STARTED**.
Task executed against Issue #22 only. No retail game files were modified,
copied into the repo/APK, or written outside the read-only device data tree;
tests used synthetic fixtures plus read-only retail probes.

## Outcome
- **VERIFIED** — Ship dealer and equipment dealer work at docked Manhattan
  (`Li01_08_base` in the existing app): ship list with stats/prices and
  trade-in, buy ship and launch flying its CMP model; equip dealer lists
  primary guns and shields with data-derived stats/prices, buy/mount and
  sell; repair works; state persists across relaunch in save v4; host
  CTest **15/15** and debug arm64-v8a APK built/tested on SM-S908E.
- **VERIFIED** — Acceptance: buy ship at Manhattan and fly it; equipment
  mount changes combat stats; repair works; persisted across relaunch;
  save migration tested; ~60fps; no retail files changed; no unlock code
  used.
- **IMPLEMENTED-UNVERIFIED** — Other bases/systems use the same data-driven
  `fldata::dealer` loader, but only Li01 Manhattan dock scenarios were
  exercised on device.
- **NOT-STARTED** — Thrusters/missiles/turrets, per-hardpoint inventory
  counts, fuel/ammo rearm, reputation-gated purchases, bar/equipment rooms,
  other-base/other-system catalogs on device.

## Data sources and fields
All loaded through `fldata::Vfs`/`IniDocument` in the new
`engine/fldata/src/dealer.cpp` (`engine/fldata/include/fldata/dealer.h`).
No retail data is embedded. UI names are **nicknames**; IDS text lookup is
not implemented.

- `DATA/EQUIPMENT/market_ships.ini`: `[BaseGood] base`, `MarketGood =
  purchaseNick, ...`. Retail `Li01_08_base` has no ship packages, so ship
  offers fall back to `Li01_01_base` packages (choice documented in
  `memory/DECISIONS.md`).
- `DATA/EQUIPMENT/market_misc.ini`: `[BaseGood] base = Li01_08_base`,
  `MarketGood = nick, ...` equipment offers.
- `DATA/EQUIPMENT/goods.ini`: `[Good] category=ship` package `hull` and
  `addon = shieldNick, ...`; hull good `category=shiphull`, `ship`,
  `price`.
- `DATA/EQUIPMENT/shiparch.ini`: `[Ship] nickname`, `hold_size`, `hit_pts`,
  `DA_archetype`, `material_library`.
- `DATA/EQUIPMENT/weapon_good.ini` + `weapon_equip.ini`: gun price,
  `[Gun] projectile_archetype`, `refire_delay`, `muzzle_velocity`,
  `hp_gun_type`; `[Munition] hull_damage`, `lifetime`, `weapon_type`.
- `DATA/EQUIPMENT/st_good.ini` + `st_equip.ini`: shield price,
  `[ShieldGenerator] max_capacity`, `regeneration_rate`.
- `DATA/EQUIPMENT/misc_good.ini`: `ge_s_repair_01` price.
- Read-only retail probe output (`reports/evidence/SESSION-0022/retail_probe.txt`):
  31 ship offers for `Li01_01_base`, 10 equipment offers (4 guns, 6
  shields) for `Li01_08_base`.

## Rules / formulas (documented)
- Ship list price = hull good price + resolvable addon prices. Trade-in =
  50% of current ship's hull good price (integer `/2`), net purchase cost
  `max(list - tradeIn, 0)`. Example: `ge_fighter2` list `$17020`, current
  `bw_fighter` hull price `$15300` -> trade-in `$7650`, net `$9370`.
- Equipment sell = 50% of list price. Stock ship shield cannot be sold;
  selling an upgraded shield reverts to the ship's stock shield.
- Repair = `ceil((missingHull + missingShield) / 100)` kits times
  `ge_s_repair_01` price (`$200` on retail data).
- Simplified mount slots: one primary gun model using offers whose
  `hp_gun_type` starts with `hp_gun_special` (mounted gun replaces the
  player weapon across the existing `gunCount`, e.g. x3) and one shield
  model for capacity/regen. No per-hardpoint stock counts.
- Ship purchase sets hull/shield to the package maxima, cargo capacity to
  the new `hold_size`, mounted gun to stock catalog weapon, shield to the
  package stock shield, and reloads the player CMP on the render thread.
- Insufficient credits / cargo over new hold / no damage / stock-shield
  sell are rejected with a notice.

## Save format
- **VERIFIED** — Save is `version=4` with three new tokens `ship`,
  `equip_gun`, `equip_shield`; existing FNV-1a checksum + atomic write
  contract unchanged. v1/v2/v3 saves still parse with defaults
  (`bw_fighter`, empty equipment). Covered by `trade_test` round-trip,
  v3 migration with recomputed checksum, legacy v1 parse, corrupt/version
  rejection.

## UI / JNI
- `MainActivity.java`: docked base screen gets `SHIP DEALER` and
  `EQUIP DEALER` buttons, dealer info line (ship/hull/shield/gun damage/cargo
  + last notice), scrollable rows with BUY / BUY+MOUNT / SELL / REPAIR.
  JNI: `nativeGetDealerVersion`, `nativeGetDealerInfo`,
  `nativeGetDealerData`, `nativeDealerAction`.
- Dealer rows are rebuilt on a dealer version bump; actions save
  immediately and refresh stats/rows.

## Tests and build
- **VERIFIED** — `cmake -S engine/fldata -B build/fldata-dbg -G Ninja
  -DBUILD_TESTING=ON -DCMAKE_BUILD_TYPE=Debug && cmake --build
  build/fldata-dbg -j4 && ctest --test-dir build/fldata-dbg
  --output-on-failure` -> **15/15 passed**.
  - `dealer_test.cpp` covers synthetic ship packages/hull/addons/shield
    price, gun/shield resolution, repair kit price, trade-in/sell/purchase
    cost helpers, repair kit count, and empty Manhattan ship market.
  - `trade_test.cpp` covers v4 fields round-trip and v3/v1 migration,
    corruption and wrong-version rejection.
- **VERIFIED** — `./gradlew assembleDebug -q` -> success; APK
  `app/build/outputs/apk/debug/app-debug.apk` size **4,032,061 bytes**
  (debug, arm64-v8a; previous SESSION-0021 debug APK 3,950,797 bytes,
  +81,264 bytes).
- **VERIFIED** — Debug APK installed with `adb install -r` on SM-S908E
  (SM-S908E, Adreno 730 Vulkan 1.1.128). Test saves were generated with
  `fldata::trade::serializeSave` only to set docked test state; no retail
  file was edited.
- **VERIFIED** — `Li01` scene flight log after ship purchase:
  `combat HULL=1800 SHIELD=821`, `fps=60`, `cv_startracker.cmp` model
  reload log; `FLANDROID: dealer:` transaction lines saved in
  `reports/evidence/SESSION-0022/dealer_logcat.txt`.

## Device evidence / transactions
1. **Ship list** — seeded docked `bw_fighter` ($50000, cargo 0/35).
   Ship dealer list showed `ge_fighter2 $9370` with
   `LIST $17020 TRADE-IN $7650` and `ge_fighter $0`
   (list $7000, trade-in $7650 clamped to $0).
   Screenshot `reports/evidence/SESSION-0022/01_ship_dealer_list.png`.
2. **Buy ship + persist** — tapped BUY for `ge_fighter2`: save became
   `credits=40630`, `ship=ge_fighter2`, `equip_gun=`,
   `equip_shield=shield01_mark02_lf`, `hull=1800`, `shield=821`;
   docked HUD showed `SHIP ge_fighter2 HULL 1800/1800 SHIELD 821/821
   ... CARGO 0/30`; force-stop + relaunch restored the same state.
   Screenshot `02_ship_bought_docked.png`.
3. **Fly bought ship** — tapped LAUNCH; scene loaded with
   `combat HULL=1800 SHIELD=821`, `fps=60`, model log shows
   `cv_startracker.cmp` replacing `bw_fighter`; screenshot
   `03_ship_reloaded_space.png`.
4. **Gun buy/mount** — equipment dealer at `Li01_08_base` showed
   `co_gun01_mark01 $450 / GUN DMG 15 REFIRE 120ms`; BUY+MOUNT logged
   `Mounted co_gun01_mark01 (-$450) dmg 14.7 refire 0.12 x3`, save
   `credits=40180`, `equip_gun=co_gun01_mark01`, HUD `DMG 341 -> 44`;
   screenshot `04_equipment_buy_gun.png`.
5. **Gun sell** — SELL row `co_gun01_mark01 $225` logged sold; save
   `credits=40405`, `equip_gun=`; screenshot
   `05_equipment_sell_gun.png`.
6. **Shield buy/sell** — BUY+MOUNT `shield01_mark02_fr $2190` changed
   max capacity `821 -> 1047` (`credits=38440`,
   `equip_shield=shield01_mark02_fr`); screenshot
   `06_equipment_buy_shield.png` shows SELL row `$1095`; selling restored
   `credits=39535`, `equip_shield=shield01_mark02_lf`, cap `821`
   (`07_equipment_sell_shield.png`); stock `shield01_mark02_lf` is hidden
   from SELL rows.
7. **Repair** — seeded damaged `ge_fighter2` (`hull=900 shield=400`,
   `credits=10000`); row showed `REPAIR HULL/SHIELD $2800` (missing
   1321 -> 14 kits x $200); tap logged `Repaired 14 kits (-$2800)` and save
   became `credits=7200`, `hull=1800`, `shield=821`; screenshots
   `08_equipment_repair_row.png`, `09_equipment_repaired.png`.
8. **No crash / performance** — flight logs at `fps=60` in Li01 after
   purchase/equipment changes; game force-stopped after tests.

| Evidence | Shows |
|---|---|
| `reports/evidence/SESSION-0022/01_ship_dealer_list.png` | Ship dealer list, stats, list/trade-in/net price |
| `reports/evidence/SESSION-0022/02_ship_bought_docked.png` | Bought `ge_fighter2`, credits $40630, HUD/cargo updated |
| `reports/evidence/SESSION-0022/03_ship_reloaded_space.png` | Flight with purchased CMP, HULL 1800/1800, SHIELD 821/821 |
| `reports/evidence/SESSION-0022/04_equipment_buy_gun.png` | Mounted gun row/stat and HUD damage |
| `reports/evidence/SESSION-0022/05_equipment_sell_gun.png` | Gun sold row/state |
| `reports/evidence/SESSION-0022/06_equipment_buy_shield.png` | Upgraded shield sell row $1095 |
| `reports/evidence/SESSION-0022/07_equipment_sell_shield.png` | Shield sold/reverted to stock |
| `reports/evidence/SESSION-0022/08_equipment_repair_row.png` | Repair quote $2800 for missing hull+shield |
| `reports/evidence/SESSION-0022/09_equipment_repaired.png` | Repaired credits/hull/shield |
| `reports/evidence/SESSION-0022/dealer_logcat.txt` | Filtered `FLANDROID: dealer:` transactions |
| `reports/evidence/SESSION-0022/retail_probe.txt` | Read-only retail dealer resolution probe |

## Risks / notes
- **IMPLEMENTED-UNVERIFIED** — `Li01_08_base` ship market fallback to
  `Li01_01_base` is an app-level mapping choice (retail has no
  `Li01_08_base` ship packages). Other maps/bases may need base-nick
  mapping policy beyond this fallback.
- **IMPLEMENTED-UNVERIFIED** — Trade-in is 50% of hull good price; cheaper
  ships than the current hull value can cost `$0` (net clamped, no credits
  gained). Reviewer may prefer a different trade-in percentage.
- **IMPLEMENTED-UNVERIFIED** — Dealer notice line is at the top of the
  scroll content, so after acting on a lower row the notice can be
  off-screen until scrolling up (action rows/credits still refresh).
- **NOT-STARTED** — Thrusters/missiles/turrets, multiple hardpoint stock
  counts, IDS text names, other-base device tests, reputation gating, and
  bar/interior rooms.

## GitHub Actions
- **VERIFIED** — Run `52441401765` on commit `a43ed4d`: `host-tests`
  passed in 23s (CMake configure/build/CTest 15/15), `build` passed in
  1m43s (debug APK + artifact upload). Overall conclusion `success`.
