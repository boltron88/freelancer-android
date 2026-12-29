# SESSION 0025 — Factions and reputation (GitHub Issue #25)

Date: 2026-12-29
Device: SM-S908E (Android, arm64-v8a)
Branch: master

## Scope
Build faction/reputation from retail data: `initialworld.ini` + `faction_prop.ini` + `empathy.ini`
(plus `mbases.ini` base ownership and `newcharacter.ini` starting faction), reputation deltas on
mission completion and NPC kills, attitude gating docking and NPC combat hostility, rep-based market
pricing, bar bribe, and v5 save migration. State stays in `engine/fldata`; existing save path,
mission hooks and NPC hooks are reused.

## What changed
- **New `fldata::faction`** (`engine/fldata/include/fldata/faction.h`, `src/faction.cpp`):
  - Parses `initialworld.ini` `[Group]` reputation relations, `empathy.ini` `event`/`empathy_rate`,
    `faction_prop.ini` `legality`, `mbases.ini` `local_faction`, `newcharacter.ini` `rep_group`.
  - Reputation clamped to `[-1, 1]`; attitude `FRIENDLY >= 0.6`, `HOSTILE <= -0.6`, else `NEUTRAL`.
  - Event/change application propagates empathy deltas to related factions.
  - Price multiplier `clamp(1 - 0.15 * rep, 0.85, 1.15)`.
  - Bribe cost `500 + round(500 * (1 - rep))`; bribe delta `+0.10`.
- **Save v5** (`engine/fldata/src/trade.cpp`): adds `mission_faction` and
  `reputation=faction:rep;...`; parser accepts v1-v4 and migrates missing fields to defaults.
  `PlayerState::reputation` added; commodity buy/sell accept optional price multiplier.
- **Missions** (`mission.h/.cpp`): offers/state carry board faction; accept copies it;
  `completeMissionLocked` applies `random_mission_success`; abandon applies
  `random_mission_abortion`; player death applies `random_mission_failure`.
- **NPCs** (`npc.h/.cpp`): NPCs carry `faction` (`li_p_grp` patrol, `li_n_grp` elite) and
  `hostile`; pursuit and firing are gated on `hostile`. App refreshes `hostile` each frame from
  attitude toward the NPC faction. Kill events apply `object_destruction`.
- **App/UI** (`main.cpp`, `MainActivity.java`):
  - Loads faction DB from imported retail data at scene init; logs counts and starting faction.
  - New games / migrated saves without reputation get `startingReputation()`.
  - Docking request denied for hostile base faction (notice + log).
  - Commodity market, ship/equipment dealer and repair prices use base-faction multiplier;
    trade applies `+0.001 * qty` trade rep delta.
  - Base/target HUD shows faction attitude, rep and price multiplier.
  - Docked bar row + `BAR: BRIBE` button call new JNI `nativeGetBarInfo` / `nativeRequestBribe`;
    deducts cost, adds bribe delta, saves, refreshes market/dealer versions.

## Verification (VERIFIED)
- **Host CTest 17/17** (`cd engine/fldata && cmake --build build -j4 && ctest --test-dir build --output-on-failure`):
  includes new `faction_test` (parsing, empathy propagation, clamping, attitude boundaries,
  pricing bounds, bribe cost) plus updated `trade_test` (v5 round-trip + v1-v4 migration +
  price multiplier) and `npc_test` (hostile-gated combat behavior).
- **Retail-data probe (read-only)**: parsed 55 factions, 194 bases, starting faction `co_ic_grp`
  from device retail data; sample relations/events/empathy propagation matched expectations.
- **APK**: `./gradlew :app:assembleDebug` exit 0; installed on SM-S908E.
- **On-device SM-S908E**:
  - Startup log: `factions: loaded=55 bases=194 player=co_ic_grp`.
  - Docked at `Li01_08_base` (Newark Station / Interspace Commerce) with seeded save:
    neutral rep +0.00 shows `prices x1.00` and bribe cost `$1000`
    (`evidence/SESSION-0025/faction_neutral_prices.png`).
  - Tapped `BAR: BRIBE`: credits 5000 -> 4000, rep 0.00 -> +0.10, prices x1.00 -> x0.99,
    notice `Bribed Interspace Commerce: reputation +0.10 (-$1000)`; save file persisted
    `co_ic_grp:0.100000001`
    (`evidence/SESSION-0025/faction_bribed_rep.png`).
  - Hostile base faction (`co_ic_grp=-0.9` seeded): docked panel shows `HOSTILE rep=-0.90`
    and `prices x1.13`, bribe cost $1450 (`evidence/SESSION-0025/faction_hostile_docked.png`).
  - After launch with hostile factions `co_ic_grp/li_p_grp/li_n_grp=-0.9`, NPCs fired on player
    (HUD `N 104 shots / N 50 hits`, player took damage) confirming attitude-gated combat
    (`evidence/SESSION-0025/faction_hostile_combat.png`).
  - Pressing DOCK at hostile base was rejected:
    log `Docking denied: hostile with Interspace Commerce (base=Li01_08_base rep=-0.90)` and
    HUD notice visible (`evidence/SESSION-0025/faction_dock_denied.png`).
  - Seeded active courier mission with faction `co_ic_grp` docked at destination completed:
    payout +$1000 and `random_mission_success` raised `co_ic_grp` 0.00 -> +0.14
    (empathy event value from retail `empathy.ini`), persisted to save
    (`evidence/SESSION-0025/faction_mission_rep.png`).
- App force-stopped after device testing. Local LLM ports 8082/8092 closed before tests.

## IMPLEMENTED-UNVERIFIED
- NPC kill rep delta on device (`object_destruction` event path exists in event loop and unit-tested
  via faction empathy test, but no on-device kill was performed in this session).
- Market commodity row rep-pricing end-to-end on device was exercised through dealer/bar and HUD
  multiplier; direct BUY/SELL with rep multiplier is covered by `trade_test`, not re-bought on device
  in this session (device bar test used credits for bribe).
- Retail-exact mission/vignette reputation values beyond `empathy.ini` event rates; per-ship faction
  mapping beyond Li01 patrol/elite loadout split.

## NOT-STARTED / out of scope
- Bar NPCs, rumours, dialogue, full faction UI listing, campaign-story faction consequences,
  other systems' faction traffic/encounters, wages/fines/contraband scans.
- The bribe cost/delta constants are local design values (documented in `faction.h`), not extracted
  from retail scripts.

## GitHub Actions
- Run `52503676638` on TASK-0025 commit `0b75ba0`: `host-tests` passed and `build` passed
  (debug APK + artifact upload).
