# DECISIONS

Record architecture decisions here with date, options considered, evidence,
and who decided. Do not silently reverse a decision; supersede it explicitly.

## Standing constraints (user, 2026-12-28)
- Android only, native ARM64, C++ engine, Vulkan renderer.
- No Termux/Wine/Proton/Box64/Winlator dependency in the shipped APK.
- No proprietary assets in repo or APK; user imports own game data.
- Multiplayer is a required objective, not optional.
- Budget: free only (models, tooling, CI).
- Full game is the destination (see FEATURES.md tiers); milestone gates
  define the order.

## Model-space axes (decided 2026-12-28, TASK-0011)
- Freelancer CMP model space: +X right, +Y up, -Z forward (nose), +Z aft.
  Verified from retail geometry/joints: `bw_fighter` engines at z=+5.99,
  glass +0.89, wings +1.28, nose tip z=-11.57; `li_elite` engines
  z=+7.22/+8.15, spoiler +7.28, glass/wings ~0, nose tip z=-6.47.
- Engine/world axes match CMP (+X right, +Y up, -Z forward), so the
  model-to-world basis change is identity. Turntable rotation is yaw
  around world +Y; showcase camera sits on the ship's right side (+X,
  level, no pitch) so the nose projects horizontally.
- Vulkan WSI: create the swapchain with `preTransform = IDENTITY` on Android
  (SM-S908E reports `currentTransform = ROTATE_90`) and ignore
  `VK_SUBOPTIMAL_KHR` on acquire/present, recreating only on
  `VK_ERROR_OUT_OF_DATE_KHR`. The WSI/compositor handles panel rotation
  without rotating the landscape-rendered scene.

## Open decisions
- Engine approach: Freelancer-Decomp adaptation vs Librelancer-as-oracle
  hybrid vs clean native C++ (evaluate in M0; re-freelancer to vet).
- Platform layer: SDL3 vs raw Kotlin/JNI.
- Build host: Termux on-device vs GitHub Actions (Actions is the fallback
  and free; Termux proof is desirable, not blocking).
- Licence for original code in this repo.

## TASK-0013 — Li01 system scene (2026-12-28)
- System resolution: `universe.ini` `[System] nickname` -> `file` relative to
  `DATA/UNIVERSE/`; archetypes resolved `solararch.ini` then `shiparch.ini`;
  all paths normalized relative to imported data root. No Li01-only path
  hardcoding beyond the spawn system/target choice.
- Geometry sharing: one unique-model template per model path; per-object
  instances stored as transforms and expanded into draw records sharing
  vertex/index buffer ranges. Materials/textures shared in an `AssetStore`
  keyed by library path + material/texture identity.
- Depth/culling: near 5 / far 300,000 units (Li01 span ~230k diagonal),
  D32 depth candidate, per-frame frustum sphere cull + distance reject.
- LOD: LOD0 only (existing geometry extraction's first level); distance LOD
  switching deferred. `.sph` planets/sun are generated UV spheres from the
  retail `Radius`/`Sides`/`M*` leaves; sun/hazard materials with unresolved
  names use a white fallback.
- Sky remains procedural starfield; system starsphere deferred.
- Spawn choice for Li01: near `Li01_08` Manhattan station, offset
  `(0, 300, 2400)` from its position, facing -Z.

## TASK-0016 — Tradelanes (2026-12-29)
- Ring links are data-driven from `Li01.ini` `prev_ring`/`next_ring` plus
  `TRADELANE_RING` archetype type; graph builder rejects missing,
  asymmetric, dangling and cyclic links into `unresolved` rather than
  inventing routes.
- Lane direction on entry picks the neighbour most aligned with ship
  forward (both endpoints auto-take the only neighbour); transit passes ring
  centres, ramps speed to 4500 m/s, exits 350 m past the final ring along
  the lane direction.
- `fldata/tradelane.h` pure state machine (`Idle/Align/Transit`, 0.35 s
  align, mount range 900 m, 350 m exit offset) with `tradelane_test`
  synthetic + optional retail Li01 graph check; `EXIT LANE` cancels at
  current pose; surface loss safely resets lane state on scene reload.
- Test-only launch extra `devNearLane=true` spawns 600 m before the first
  Li01 lane start ring facing along the lane.

## TASK-0017 — NPC patrol + weapons (2026-12-29)
- NPC stats/loadouts/weapons/shields are read from retail INI through
  `fldata::Vfs` (never copied into the repo); the Li01 slice uses shiparch
  types `li_fighter` / `li_elite`, player `bw_fighter`, with
  `loadouts.ini`, `weapon_equip.ini` and `st_equip.ini` values.
- Patrols are lightweight pure state in `fldata::npc` (3 NPCs, 2 circular
  two-waypoint routes around cached system objects, obstacle radii, 800 m
  engage, 600 m fire); the Vulkan renderer draws the existing ship CMP
  meshes with per-frame transforms and two tiny shared octahedron meshes
  for projectiles/explosions. No new texture or asset files were added.
- Player FIRE is hold-to-fire; because there is no mouse crosshair, player
  bolts converge on the nearest hostile inside a 60-degree forward cone
  (and fall back to straight forward otherwise).
- NPC death removes the ship immediately, shows an orange octahedron
  explosion placeholder for 0.8 s, respawns after 8 s at the route start;
  player death (TASK-0028) shows a 3 s `SHIP DESTROYED` overlay, loses all
  cargo and 10% credits (floor), fails any active mission with the
  `random_mission_failure` rep event, persists `deaths`/home base in save v6,
  then respawns outside the last docked base with hull/shield restored.

## TASK-0019 — job board + missions (2026-12-29)
- `fldata/mission.h/.cpp` is pure mission state/offer logic with no
  renderer/Android dependency. Offers are data-driven from read-only
  retail `DATA/RANDOMMISSIONS/diff2money.ini` (Difficulty -> Money) and
  `killablesolars.ini` (nickname + difficulty), selecting the lowest-
  difficulty `rm_*fighter*` entries (fallback `rm_*`) and clamping offer
  difficulty to 0.05..0.44 so early-ship payouts stay in the $1.8k-$5k
  range; Courier destinations are dockable Li01 bases excluding the
  board base. No retail files or strings are copied into the repo.
- Honest simplification: the 3 offers per save serial are synthetic
  Bounty/Strike/Courier contracts built from those tables (not the retail
  vignetteparams/DataNode mission graph), and encounters reuse the
  existing 3-NPC Li01 patrol fleet (no new spawn system). Mission targets
  are distinguished by renaming `targetCount` NPCs to
  `TARGET:<targetName>` plus an objective/marker line in the HUD.
- Job board is available only when docked at Manhattan
  (`Li01_08_base`); accept/abandon actions and kill/dock completions are
  processed on the render thread under `g_tradeMutex`, save immediately,
  and log `mission:` events to logcat.
- Save format is now version 2 with 11 mission fields; version 1 saves
  (11 fields, no mission) still parse and migrate to an inactive mission.
  Unknown versions / corrupted checksums remain rejected.
- Out of scope kept NOT-STARTED: campaign story missions, reputation and
  faction effects, bar NPCs/rumours, multiplayer missions, other bases.

## TASK-0021 — MP3-in-WAV audio (2026-12-29)
- Decoder: `lieff/minimp3` commit `928adbca79502dbeb4cd6dc8194c31c36228e221`
  (CC0 1.0), unmodified `third_party/minimp3/minimp3.h`; licence recorded in
  `THIRD_PARTY.md` before vendoring. Header compiled with
  `MINIMP3_IMPLEMENTATION` + `MINIMP3_ONLY_MP3` inside `fldata`.
- Retail compressed audio is RIFF/WAVE `fmt ` tag `0x0055` (MP3 payload).
  `fldata::audio` handles it through `Mp3WavStream`: streamed 1,152-frame
  row decode + linear resample to 48 kHz stereo float32, fed into a bounded
  96,000-frame (0.73 MiB) stereo ring per music/ambience bus; short SFX/engine
  loops preload as decoded PCM clips.
- `AndroidAudio` resolves everything from read-only retail configs via
  `Vfs`/`IniDocument`: flight music from system INI `[Music] space` +
  zone `music` from `ambience_sounds.ini`/`gf_sounds.ini` (`music.ini` for
  tracks); docked base music from base INI `start_room` -> room INI
  `[Room_Sound] music`; if the start room defines no music, fall back to the
  first base room that does (Manhattan `Deck` has none, `Bar` ->
  `music_bar_generic03`; `Li01_01_base` `Cityscape` -> `music_manhattan`).
- Engine loop uses `engine_li_fighter_loop` with throttle-mapped gain
  (0.05..0.20) and playback pitch (0.75..1.40); docked stops it. Scene
  track changes are hard cuts.
- Out of scope / NOT-STARTED: dialogue/comms playback, base room ambience,
  3D rolloff, audio focus ducking, other-system device verification.

## TASK-0022 — Ship and equipment dealers (2026-12-29)
- Data sources are read-only retail INIs via `fldata::Vfs`/`IniDocument`
  (`fldata::dealer`); no game data copied into repo/APK. Files/fields:
  `market_ships.ini`/`market_misc.ini` `[BaseGood] base` + `MarketGood`
  nicknames; `goods.ini` ship package `category=ship` `hull`/`addon`
  shield, hull good `category=shiphull` `ship`/`price`; `shiparch.ini`
  `hold_size`/`hit_pts`/`DA_archetype`/`material_library`;
  `weapon_good.ini`/`weapon_equip.ini` gun `projectile_archetype`,
  `refire_delay`, `muzzle_velocity`, `hp_gun_type`, munition
  `hull_damage`/`lifetime`/`weapon_type`; `st_good.ini`/`st_equip.ini`
  shield `max_capacity`/`regeneration_rate`; `misc_good.ini`
  `ge_s_repair_01` price.
- `Li01_08_base` (the app's Manhattan station nick) has no ship packages
  in retail `market_ships.ini`; ship offers fall back to `Li01_01_base`
  packages. Equipment offers use `Li01_08_base` `market_misc.ini`
  directly. Other bases use the same loader data-driven
  (IMPLEMENTED-UNVERIFIED beyond Li01 Manhattan).
- Pricing: ship list = hull good price + resolvable addon prices; trade-in
  = 50% of the current ship's hull good price (integer `/2`), net purchase
  cost `max(list - trade-in, 0)`. Equipment sell = 50% of list price.
  Repair cost = `ceil((missing hull + missing shield)/100)` kits times
  `ge_s_repair_01` price. UI names are nicknames (no IDS text lookup).
- Mount simplification: one primary gun slot model (`hp_gun_type`
  `hp_gun_special*` offers only; mounted gun replaces player weapon across
  all existing gun hardpoints, preserving stock `gunCount` e.g. x3) and one
  shield model. Thrusters, missiles/turrets, per-hardpoint inventory and
  ship cargo transfer UI are out of scope. Stock shield of a ship is not
  sellable; selling an upgraded shield reverts to the ship's stock shield.
- Save format stays backward compatible at `version=4`: adds `ship`,
  `equip_gun`, `equip_shield`; v1-v3 parse with defaults
  (`bw_fighter`, empty equipment). Save remains strict checksummed
  FNV-1a with atomic writes; corruption still rejected.
- TASK-0023 real names: resource DLLs are parsed as read-only PE `.rsrc`
  bytes (never loaded/executed). `fldata::resource::loadNameResolver` reads
  `EXE/freelancer.ini` `[Resources]` DLL list in order: index 0
  `resources.dll`, then `InfoCards.dll` (1), `MiscText.dll` (2),
  `NameResources.dll` (3), `EquipResources.dll` (4),
  `OfferBribeResources.dll` (5), `MiscTextInfo2.dll` (6). Global ID =
  `library_index * 65536 + local_id`, where `local_id = (RT_STRING block_id
  - 1) * 16 + slot`; type 6 RT_STRING UTF-16LE entries are names, type 23
  RT_HTML entries are infocards (presence tracked; HTML not rendered).
  Language 1033 preferred, neutral 0 fallback only when 1033 absent.
  Resolved names cached in memory at scene init; fallback chain is resolved
  name -> nickname -> decimal ids number. KillableSolar `string_id` maps to
  `OfferBribeResources` `329680 + string_id`; retail commodity goods lack
  `ids_name` and match normalized nickname against loaded names (40/40).
- Ship purchase clears mounted gun to stock catalog weapon and sets the
  package stock shield, resets hull/shield to maxima and cargo capacity
  from the new ship, and requests a render-thread scene/model reload
  (`cv_startracker.cmp` for `ge_fighter2`); state persists across
  relaunch. Stock shield nick is persisted so relaunch resolves the same
  package shield.
- TASK-0024 nav maps: `fldata::loadUniverse` parses `DATA/UNIVERSE/universe.ini` `[System]` entries (`nickname`, `file`, `pos`, `strid_name`) and reads each system INI read-only to build unique directed jump edges from `[Object]` `goto` first tokens (53 systems with positions, 178 edges on retail data). `fldata::projectMapPoint` defines uniform aspect-fit projection (center + span -> canvas). Native snapshots system objects (tradelane rings excluded) and player pose into a pipe-delimited string protected by `g_mapMutex`; `MapView` is a Java Canvas overlay with mode toggle, pan, tap-to-target (`nativeMapSetTarget` atomic applied under `g_flightMutex`) and pinch zoom. Names reuse the TASK-0023 name resolver. Map state is not persisted; route autopilot, visited tracking and reputation colours remain out of scope.
- NPC facing: `fldata::npc::facingMatrices` builds the model matrix with columns `[right, up2, -forward]` (local `-Z` nose) and a row-major rotation matrix for normal transforms; forward is the horizontal turn-limited route heading, so NPCs face their travel direction. The earlier renderer transposed the NPC model rotation matrix; system-object `objectModelMatrixRaw` was already column-major and unchanged. Synthetic `npc_test` covers arbitrary forward axes, matrix/normal consistency and bend-turn alignment.
- TASK-0026 population: `fldata::population::loadSystemPopulation` parses each system's zones/EncounterParameters and resolves encounter formations through `shipclasses.ini`, `npcships.ini`, `faction_prop.ini` and `formations.ini` (plus `shiparch.ini` validation); unresolved references are counted and kept in `Stats::unresolvedRefs`, never silently dropped. Runtime `population::Spawner` owns active zones around the player with density soft cap, repop/relief timers, weighted encounter/faction selection, zone_creation_distance gating and formation offsets; the legacy 3-NPC synthetic spawner remains only as a load-failure fallback. Hard cap is `npc::kMaxNpcs = 16` for the S22 Ultra. Auto-aim computes projectile intercept against moving NPC velocity. Reputation panel lives in the docked base panel and reads `nativeGetReputationData()` sorted by standing; kill deltas reuse `g_factions.applyEvent(..., "object_destruction")` so empathy propagation matches TASK-0025.

- TASK-0027 bar NPCs: `fldata::bar` parses retail `DATA/MISSIONS/mbases.ini` [MBase]/[BaseFaction]/[GF_NPC] data at dock; no retail text is committed. Names/affiliations/rumours/bribe templates resolve via `resource::NameResolver` at runtime. Rumour selection per NPC is deterministic from FNV-1a(base nickname, visit number) xor NPC nickname; dock visits increment the bar version. Bribe template `%d0` and `%F0v1` placeholders are formatted with the live TASK-0025 bribe cost and resolved faction name; NPC bribe buttons call the shared `nativeRequestBribeFaction` helper so credit/rep/save behavior matches the base bar bribe. Tests use synthetic mbases fixtures; device verification at Newark only.

## TASK-0030 settings/controls
- Settings live in a separate versioned text file `settings.txt` next to
  `save.txt`; Reset Settings and corrupt-config recovery preserve saves.
  Legacy v0 settings keys migrate; old save audio values can seed a missing
  settings file.
- Touch layout persists normalized x/y/size for 4 main buttons plus a
  left/right-handed preset; custom layout wins over preset on load.
- Title/pause overlays are Java views over the single native render loop;
  BACK opens pause (manifest opts out of predictive back on targetSdk 36).
  New Game confirms and resets save/ship state only; campaign start remains
  deferred and is labelled as such.
