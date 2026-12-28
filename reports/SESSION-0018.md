# SESSION-0018 — TASK-0018 commodity trading + credits + save persistence

Status labels: **VERIFIED** / **IMPLEMENTED-UNVERIFIED** / **BLOCKED** / **NOT-STARTED**.

## Summary
- **VERIFIED** — Real commodity market data is parsed from the
  read-only retail `DATA/EQUIPMENT/goods.ini` and
  `DATA/EQUIPMENT/market_commodities.ini`; Manhattan (`Li01_08_base`)
  displays its real prices (`commodity_boron $156`,
  `commodity_beryllium $960`, `commodity_scrap_metal $20`) and
  Li01_06 displays its real prices (`commodity_food $50`,
  `commodity_oxygen $5`, `commodity_water $15`).
- **VERIFIED** — On SM-S908E, BUY at Manhattan debited 156 credits
  (`$2000 -> $1844`, cargo `0/35 -> 1/35`, owned 1 boron); BUY food
  at Li01_06 debited 50 credits (`$1844 -> $1794`, cargo `2/35`);
  SELL food at Manhattan credited 50 credits (`$1794 -> $1844`,
  cargo `1/35`, owned 0). HUD notice text reports each transaction.
- **VERIFIED** — Credits/cargo persist across force-stop + relaunch:
  after buying boron, force-stop + relaunch restored the docked
  Manhattan panel with `Credits: $1844 Cargo: 1/35` and `owned 1`.
  Docked position/station also restored.
- **VERIFIED** — Save corruption is handled: unit tests cover invalid
  checksum, malformed/truncated fields, bad version, invalid cargo,
  and cargo over capacity. On device, corrupting the checksum in
  `files/save.txt` and relaunching logged
  `save: corrupt save rejected (backup .../save.txt.corrupt), starting new game`,
  renamed the corrupt file to `save.txt.corrupt`, and wrote a fresh
  valid save with `credits=2000`, empty cargo.
- **VERIFIED** — Host CTest `12/12` passed including new `trade_test`;
  arm64-v8a debug APK builds and installs. Regression checks during
  this session: flight/dock/launch and the 60 fps HUD remained working
  (`fps=60` observed in space telemetry), no crash on dock/launch/
  force-stop/relaunch.
- **VERIFIED** — No unlock code was used or stored. No retail files
  are committed; evidence consists of app screenshots only.
- **IMPLEMENTED-UNVERIFIED** — Full base/commodity UI polish,
  scrolling all commodities on every base, and long-distance flight
  regression beyond the Manhattan <-> Li01_06 trip were not separately
  exhaustively tested; `trade_test` covers all trade error branches.
- **NOT-STARTED** — ship/equipment dealer transactions, missions/job
  board, reputation pricing, contraband/police, multiplayer economy
  (out of scope per Issue #18).

## Implementation
- `engine/fldata/include/fldata/trade.h` (new) and
  `engine/fldata/src/trade.cpp` (new):
  - `loadMarket()` resolves a base nickname against `market_commodities.ini`
    `[BaseGood] base = ...` blocks and joins each `MarketGood` with
    `goods.ini`; price is `round(goods.price * multiplier)`.
    `baseSells` (can buy) vs `baseBuys` (can sell) follows the
    `MarketGood` flag. Only `commodity_*` goods are included.
  - `loadStartingCredits()` reads the new-character package money from
    `DATA/CHARACTERS/newcharacter.ini` (retail value 2000);
    `loadCargoCapacity()` reads `hold_size` for `bw_fighter` from
    `DATA/SHIPS/shiparch.ini` (retail value 35).
  - `buy()` / `sell()` validate quantity, market side, credits, cargo
    capacity, and owned quantity, returning explicit `TradeError`s.
  - `serializeSave()` / `parseSave()` use a versioned line format
    (`version=1` through `shield`, plus an FNV-1a `checksum`), strict
    field count/duplicate checks, token validation, and cargo bounds.
- `app/src/main/cpp/main.cpp`:
  - Player credits/cargo/system/position/yaw/pitch/hull/shield are
    synchronized with flight state and saved atomically
    (`save.txt.tmp` -> rename) on dock/launch/trade changes and every
    5 s in flight.
  - On startup the save is parsed and applied; docked saves restore
    the base panel directly; corrupt saves are backed up to
    `save.txt.corrupt` and a new game starts with notice
    `Save corrupted - started new game`.
  - New JNI: `nativeSetSavePath`, `nativeGetTradeSummary`,
    `nativeGetMarketVersion`, `nativeGetMarketData`, `nativeTrade`.
- `app/src/main/java/com/freelancer/android/MainActivity.java`:
  - Base panel now hosts a commodity dealer: credits/cargo summary,
    one row per commodity with price, owned count, BUY and SELL
    buttons with explicit high-contrast colors, scrollable rows, and
    per-transaction notices. Save path is `getFilesDir()/save.txt`.
- `engine/fldata/tests/trade_test.cpp` (new), `engine/fldata/CMakeLists.txt`.

## Device evidence (SM-S908E, Android arm64-v8a)
| Screenshot | Shows |
|---|---|
| `reports/evidence/SESSION-0018/01_manhattan_market_newgame.png` | Manhattan `Li01_08_base`, `Credits: $2000 Cargo: 0/35`, real prices boron `$156`, beryllium `$960`, scrap metal `$20` |
| `reports/evidence/SESSION-0018/02_manhattan_buy_boron.png` | `Bought 1 commodity_boron for $156`; `Credits: $1844 Cargo: 1/35`; boron owned 1 |
| `reports/evidence/SESSION-0018/03_manhattan_persist_after_relaunch.png` | Force-stop + relaunch restored docked Manhattan with `Credits: $1844 Cargo: 1/35` and `owned 1` |
| `reports/evidence/SESSION-0018/04_li0106_buy_food.png` | Docked `Li01_06_base`, `Bought 1 commodity_food for $50`; `Credits: $1794 Cargo: 2/35` |
| `reports/evidence/SESSION-0018/05_manhattan_sell_food.png` | Docked Manhattan, `Sold 1 commodity food for $50`; `Credits: $1844 Cargo: 1/35`; food owned 0 |

Save file observed on device after trades (via
`adb shell run-as com.freelancer.android cat files/save.txt`):
```
version=1
credits=1794
cargo=commodity_boron:1;commodity_food:1
system=Li01
docked=1
station=Li01_06_base
...
checksum=d4f6efcb3d8d989b
```
Corruption test log:
`FLANDROID: save: corrupt save rejected (backup /data/user/0/com.freelancer.android/files/save.txt.corrupt), starting new game`.

## Host checks
- **VERIFIED** — `cmake --build build-host --parallel` succeeds.
- **VERIFIED** — `ctest --test-dir build-host --output-on-failure`:
  `100% tests passed, 0 tests failed out of 12` (includes
  `trade_test`).
- **VERIFIED** — `./gradlew assembleDebug` succeeds; APK installed on
  SM-S908E via `adb install -r`.
- **VERIFIED** — retail data directories were only read for parsing
  during tests; no retail files modified or committed.

## Changed files
- `engine/fldata/include/fldata/trade.h` (new)
- `engine/fldata/src/trade.cpp` (new)
- `engine/fldata/tests/trade_test.cpp` (new)
- `engine/fldata/CMakeLists.txt`
- `app/src/main/cpp/main.cpp`
- `app/src/main/java/com/freelancer/android/MainActivity.java`
- `reports/SESSION-0018.md`
- `reports/evidence/SESSION-0018/*.png` (5 screenshots)
- `memory/STATUS.md`, `memory/FEATURES.md`

## GitHub Actions
- **VERIFIED** — Run `52400758574` on commit `d77400c` (`TASK-0018:
  commodity trading, credits, save persistence`): `host-tests` passed
  (`12/12` CTest including `trade_test`) and `build` passed (debug APK +
  artifact upload), conclusion `success`.
