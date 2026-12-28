# SESSION-0017 — TASK-0017 NPC patrol + weapons (GitHub Issue #17)

Date: 2026-12-29
Device: SM-S908E (Adreno 730), debug APK arm64-v8a installed over ADB loopback.

## Scope delivered
- **VERIFIED** — Posted/wired deadline implementations landed as one task:
  - `engine/fldata/include/fldata/npc.h`, `engine/fldata/src/npc.cpp`:
    pure NPC patrol + weapon simulation library.
  - `engine/fldata/tests/npc_test.cpp`: synthetic catalog/world tests.
  - `app/src/main/cpp/main.cpp`: Li01 NPC scene integration, Vulkan draws
    for NPC ship models, red NPC projectiles, cyan player projectiles,
    orange explosion placeholder, HUD/log bridge, player respawn hook.
  - `app/src/main/java/com/freelancer/android/MainActivity.java`: `FIRE`
    hold button (touch down/up), combat HUD view, native bridge calls.
- **VERIFIED** — Retail INI parsing (read-only from device retail data, no
  retail files copied into repo):
  - `DATA/SHIPS/shiparch.ini` `[Ship]`: `bw_fighter` / `li_elite` hull,
    model archetype and material library.
  - `DATA/SHIPS/loadouts.ini` `[Loadout]`: `fc_ou_bw_fighter_loadout01`
    (equip guns + shield).
  - `DATA/EQUIPMENT/weapon_equip.ini` `[Gun]` / `[Munition]`:
    `fc_ou_gun02_mark01` refire 0.25 s, muzzle velocity 600, lifetime 1 s,
    hull damage 113.8 per shot.
  - `DATA/EQUIPMENT/st_equip.ini` `[ShieldGenerator]`: NPC shield capacity
    1124, regen rate 1.
- **VERIFIED** — Patrol routes are generated around the existing spawn
  system objects in Li01: two patrol groups (3 NPCs total: Alpha/Bravo/
  Charlie formation offsets, 2-way circular routes with 2 waypoints each),
  obstacle avoidance against cached system object radii, steering back to
  route after break-off, and 8 s respawn timer after a kill.
- **VERIFIED** — Combat rules in `fldata::npc`:
  - NPC gun: refire 0.25 s, muzzle 600, lifetime 1 s, hull damage 113.8;
    NPC fires at the player when inside 600 m and inside its forward arc.
  - Player weapon values use the retail `bw_fighter` / 
    `fc_ou_bw_fighter_loadout01` loadout (`fc_ou_gun02_mark01`): refire
    0.25 s, muzzle 600, lifetime 1 s, hull damage 113.8 per shot, 2 guns,
    with a 60-degree touch aim-convergence assist because there is no
    mouse crosshair;
    projectile moves at `muzzle_velocity` for `lifetime`.
  - Shield absorbs all damage first, then hull; shield delay/regen; player
    hull 1800 / shield 1124 (NPC shield can be 1124 with hull 1800 from
    `li_elite` shiparch).
  - NPC death: `explode <name>` + `kill <name>` events logged, dead NPC
    removed from render immediately, explosion placeholder for 0.8 s,
    respawn after 8 s (`npc respawn <name>` event), kills/respawns counters.
  - Player death: hull <= 0 logs `player destroyed at Manhattan` then
    `player respawn`, resets hull/shield and raises `playerRespawnPending`
    plus a player-position explosion; renderer resets flight pose to the
    Li01 Manhattan-approach spawn pose captured at initial scene load.
- **VERIFIED** — Host tests: CMake Debug build + CTest
  `11/11` passed (`npc_test` included; synthetic parser/patrol/combat/
  shield/projectile/explosion/respawn/player-death assertions).
- **VERIFIED** — `./gradlew assembleDebug` succeeds and `.apk` installs.

## Runtime evidence (SM-S908E)
- **VERIFIED** — Fresh Li01 spawn (normal launch):
  - `reports/evidence/SESSION-0017_01_spawn.png`: NPC HUD shows
    `HULL 1800 SHIELD 1124`, `NPCs 3/3 alive`, 0 kills/respawns, Li01
    Manhattan approach scene with 3 patrol ships and station.
  - `reports/evidence/SESSION-0017_02_engaged.png`: NPCs patrol/engage and
    fire red projectiles; shield drops.
- **VERIFIED** — `FIRE` hold input through ADB at button center:
  - `reports/evidence/SESSION-0017_03_firing.png`: cyan player bolts, red
    NPC projectiles, HUD `Shots P... N... Hits P... N...`, shield damage.
  - `reports/evidence/SESSION-0017_04_explosion.png`: orange placeholder
    visible at an NPC kill position, with cyan/red projectiles on screen.
  - `reports/evidence/SESSION-0017_05_kill.png`,
    `SESSION-0017_06_killed.png`: kill counter increments and dead NPC is
    removed from the live count/models.
  - `reports/evidence/SESSION-0017_07_respawn.png`: respawn event scheduled
    after 8 s; `NPCs 3/3 alive`, `KILLS 3 RESPAWNS 3`, `fps=60`
    (`frames=3558 elapsed~59.6 s`); HUD and log agree.
  - `reports/evidence/SESSION-0017_combat_log.txt`: logcat excerpt with
    `npc: explode ...`, `npc: kill ...`, `npc: npc respawn ...`,
    `npc: player fire ...`, `npc: hit ...` events and 60 fps lines.
- **VERIFIED** — Performance on SM-S908E: 60 fps reported during combat
  (`fps=60`, 59.6 s / 3558 frames), draws ~227–230 with NPC models and
  projectiles (pre-NPC scene ~220), no Vulkan errors/crash.
- **VERIFIED** — Unit test covers NPC kill explosion flag, 8 s respawn and
  player death/respawn request. **IMPLEMENTED-UNVERIFIED** on-device:
  player hull reaching 0 was not waited out on SM-S908E (only host test
  exercises player death); renderer reset hook is code-reviewed and the
  combat log confirms player shield/hull damage.
- **IMPLEMENTED-UNVERIFIED** — NPC aim/convergence tuning and weapon damage
  balance beyond the Li01 liberty patrol slice; only 2 NPC ship types /
  route pair are spawned in Li01 for this task. Other systems and combat
  encounters are **NOT-STARTED**.

## Regression checks
- **VERIFIED** — `devNearLane=true` Li01 tradelane smoke: release APK launched,
  target selected lane, ENTER LANE pressed; `Tradelane enter` logged and
  screenshot saved (`reports/evidence/SESSION-0017_08_lane_smoke.png`);
  no crash.
- **VERIFIED** — `devNearGate=true` Li01 jump smoke: TARGET + JUMP pressed,
  log shows jump sequence to Li02 and scene reload; no crash.
- **VERIFIED** — Lifecycle: HOME then relaunch recreated surface/scene
  (`Surface created`, scene reload, no crash).
- **VERIFIED** — Dock targeting smoke at spawn: TARGET selected `Li01_08`
  station (`dockable=YES`, `range=2548m`, `inDockRange=NO (<=1000m)`), DOCK
  press left `phase=Free` because spawn is outside the existing 1000 m dock
  range (`reports/evidence/SESSION-0017_09_dock_smoke.png`); docking engine
  unit tests still pass (not modified by this task). Full docking approach
  path was not re-flown this session.
- **VERIFIED** — CMake CTest 11/11 passed after final code edits
  (`jump_test`, `tradelane_test`, `docking_test`, `material_test`,
  `geometry_test`, `system_test`, `vfs_test`, `ini_test`, `utf_test`,
  `flight_test`, `npc_test`).

## Files changed
- `engine/fldata/include/fldata/npc.h` (new)
- `engine/fldata/src/npc.cpp` (new)
- `engine/fldata/tests/npc_test.cpp` (new)
- `engine/fldata/CMakeLists.txt`
- `app/src/main/cpp/main.cpp`
- `app/src/main/java/com/freelancer/android/MainActivity.java`
- `reports/SESSION-0017.md`
- `reports/evidence/SESSION-0017*` (9 screenshots + combat log)
- `memory/STATUS.md`, `memory/FEATURES.md`, `memory/DECISIONS.md`

## GitHub Actions
- **VERIFIED** — Run `52392846239` on commit `78307f0` (`TASK-0017: Li01
  NPC patrols, ship weapons, combat HUD`): `host-tests` passed (CTest
  11/11) and `build` passed (debug APK + artifact upload).
