# FEATURES — full-game completion checklist

Status per item: VERIFIED / IMPLEMENTED-UNVERIFIED / BLOCKED / NOT-STARTED.
Never delete items to make progress look better; mark BLOCKED with reason.

Tiers: T1 vertical slice · T2 playable sandbox · T3 campaign complete ·
T4 full parity (only tier that may be called "the full game") · T5 FLHDE.

Content coverage is data-derived: generate counts from imported game data
(systems, bases, gates/holes, lanes, fields, wrecks, ships, items,
commodities, factions, missions) with verified/total per category.

## M0–M1 Foundations
- [ ] Environment/toolchain verdict (Termux + GitHub Actions)
- [ ] Asset inventory of both retail directories (read-only)
- [ ] Architecture decision recorded in DECISIONS.md
- [ ] Hello-Vulkan debug APK builds, installs, renders on S22 Ultra

## M2–M3 Vertical slice (T1)
- [ ] SAF game-data importer: detect version/patch/language/mod/FLHDE,
      stable error codes, transactional import
      (TASK-0009: SAF folder picker, required-file validation, storage check,
       progress/cancel, staged copy + fldata spot-parse, atomic swap, persisted
       URI permission IMPLEMENTED-UNVERIFIED; device UI test
       IMPLEMENTED-UNVERIFIED (keyguard PIN blocker cleared in TASK-0011, UI
       flow not rerun); version/patch/language/mod/FLHDE detection and stable
       error codes NOT-STARTED)
- [ ] Case-insensitive VFS with overlay precedence
      (TASK-0009: base case-insensitive VFS over imported tree VERIFIED by host
       tests and on-device seeded-tree ship load; overlay precedence NOT-STARTED)
- [ ] Parse INI/UTF/CMP/3DB/MAT; render one real ship/station textured
      (text + BINI INI parser VERIFIED TASK-0003/TASK-0004; UTF parser
       VERIFIED TASK-0005; CMP/3DB geometry extraction VERIFIED TASK-0006;
       MAT material + DDS/Targa texture decoding VERIFIED TASK-0007;
       first real ship (`bw_fighter`) textured/lit/rotating in Vulkan
       VERIFIED TASK-0008; default ship path over VFS VERIFIED TASK-0009;
       upright/exterior ship + landscape layout/overlay VERIFIED TASK-0010
       (`reports/evidence/session-0010-landscape.png`); Home/recents/screen-off
       lifecycle transitions VERIFIED TASK-0010; side-view level ship
       orientation, WSI pre-rotation fix and two-ship landscape screenshots
       (`session-0011-bw-fighter-landscape.png`,
       `session-0011-li-elite-landscape.png`) VERIFIED TASK-0011; lock/unlock
       resume and isolated notification-shade check VERIFIED TASK-0011; SAF
       import UI device test IMPLEMENTED-UNVERIFIED (keyguard blocker cleared,
       not rerun); TASK-0012 flyable space scene VERIFIED on SM-S908E: ship +
       real station `trading_outpost_lod.cmp` + 900-star starfield,
       7,824 tris/54 draws, measured ~60 fps, touch steer+throttle with live
       telemetry (`reports/SESSION-0012.md`, `reports/evidence/session12-*.png`);
       TASK-0013 Li01 (New York) system load VERIFIED on SM-S908E:
       140/140 objects, 32 unique models, 168 materials, 109 textures
       (14.4 MB), shared geometry/material/texture instancing, true object
       transforms, LOD0, sphere `.sph` planets/sun, procedural stars retained,
       near=5/far=300,000 with frustum+distance culling, spawn near
       `Li01_08` Manhattan station, HUD nearest-object distance, 59.98 fps
       over 10.004 s, `reports/SESSION-0013.md`,
       `reports/evidence/session13-spawn.png`,
       `reports/evidence/session13-approach.png`; TASK-0014 targeting +
       docking vertical slice VERIFIED on SM-S908E: dockable derived from
       INI (`type=STATION` + `berth`/`moor*` `docking_sphere`), `TARGET`
       cycles nearest dockables with projected bracket and honest target
       fields, `DOCK` in 500 m hull range -> Docking -> Docked stub base
       screen (`Li01_08_base`) -> `LAUNCH` -> Free outside station
       (`reports/SESSION-0014.md`,
       `reports/evidence/session14_01_target.png` through
       `session14_06_after_launch.png`), `docking_test` CTest 8/8 passed;
       TASK-0016 tradelane travel Li01 VERIFIED (ring graph, target/HUD,
       forward/reverse transit, early exit, regression checks; see
       `reports/SESSION-0016.md`); full docking path animation, base
       interiors, tradelane disruption/NPC traffic, AI/missions/audio/other
       system spawn UI NOT-STARTED; animated/palette textures, ship picker
       and general ship animation NOT-STARTED)
- [ ] Touch orbit/fly; in-app diagnostics log
      (touch flight VERIFIED TASK-0012; TASK-0030 touch layout edit drag +
       left/right handed preset VERIFIED, pinch resize IMPLEMENTED-UNVERIFIED;
       orbit/picker NOT-STARTED; diagnostics log IMPLEMENTED-UNVERIFIED)

## Front end
- [ ] Intro, main menu, new/load game, options, credits, pause,
      death/respawn, MP character creation, server browser
      (TASK-0028: death screen/penalties/respawn at home base VERIFIED;
       main menu/save-slot UI/MP NOT-STARTED; `reports/SESSION-0028.md`;
       TASK-0030 title stub Continue/New Game confirm + pause menu
       (Resume/Settings/Quit-to-title) VERIFIED on SM-S908E; TASK-0031
       New Game resets save and starts M01A at Planet Manhattan with
       `newcharacter.ini` package/credits/base VERIFIED; full main
       menu/load slots/credits/MP NOT-STARTED; `reports/SESSION-0030.md`,
       `reports/SESSION-0031.md`)

## Flight & navigation
- [ ] Touch/controller/KBM flight, strafe, reverse, engine kill,
      afterburner, cruise + disruption, trade lanes + disruption,
      jump gates/holes, autopilot, formation, docking, landing,
      nav maps, waypoints, scanning, tractor, loot, jettison
      (TASK-0014: touch flight + targeting + dock request/base stub/launch
       vertical slice VERIFIED; TASK-0015: jump gate/hole goto data, range
       guard, fade transition, scene unload/reload with AssetStore cache,
       arrival at exit gate, return jump Li01<->Li02, load-failure return
       VERIFIED; TASK-0016: tradelane ring graph from INI (Li01: 78 rings,
       10 lanes), target/marker/HUD lane fields, ENTER LANE forward/reverse
       transit with exit past far ring, EXIT LANE early exit, controls
       restored, lifecycle mid-transit safely cancels/reloads VERIFIED on
       SM-S908E (`reports/SESSION-0016.md`); full docking path animation,
       formations, autopilot, landing, lane disruption/NPC traffic, other
       systems' lanes, other jump gates/holes, waypoints, scanning,
       tractor, loot, jettison NOT-STARTED; TASK-0024 nav maps VERIFIED:
       system map with real object/system names and pan/tap-to-target,
       universe map with 53 real system names and 178 jump connections,
       singleton overlay; pinch zoom IMPLEMENTED-UNVERIFIED on physical
       multi-touch; route autopilot, visited persistence and reputation
       colours out of scope; see `reports/SESSION-0024.md`; TASK-0028
       controller mapping documented in `docs/CONTROLLER.md`, DPAD steering
       verified via adb; physical gamepad axes IMPLEMENTED-UNVERIFIED)

## Combat & damage
- [ ] Guns/turrets, missiles, torpedoes, mines, countermeasures,
      shields, hull/component damage, fuses/debris, explosions,
      collisions, hazards, cloaking, HUD, NPC AI, difficulty scaling
      (TASK-0017 Li01 slice VERIFIED: NPC patrol guns, red/cyan projectiles,
      shield-then-hull damage, orange explosion placeholder, kill/respawn
      8 s events, player HUD, FIRE hold; see `reports/SESSION-0017.md`;
      missiles/mines/fuses/debris/other NPC types NOT-STARTED;
      TASK-0028 HUD bars/target/credits/throttle readable landscape VERIFIED,
      player death screen/penalties/respawn VERIFIED; see
      `reports/SESSION-0028.md`)

## Universe simulation
- [ ] Encounters, patrols, traders, police contraband scans,
      faction reputation + bribes, level/net-worth, statistics,
      news/rumours, wreck salvage, mining
      (TASK-0017 Li01 slice VERIFIED: 3 Liberty patrol NPCs on 2 circular
      routes with obstacle avoidance; TASK-0024 NPC facing travel direction
      VERIFIED by `npc_test` orientation/turn-angle checks and device flight
      regression; TASK-0025 faction reputation VERIFIED in `fldata::faction`
      and device: attitude gates NPC hostility and docking, market/dealer
      prices scale 0.85..1.15 by rep, bar bribe +0.10 rep, mission success
      delta, save v5 + v1-v4 migration; see `reports/SESSION-0025.md`;
      TASK-0026 retail encounter population VERIFIED in `fldata::population`:
      zone/encounter/formation/tables parse across 52/53 systems, spawner
      density/repop/despawn/formation/hostile+trader+patrol routes with
      16-NPC cap, rep panel with real names/bars, on-device NPC-kill delta
      and Outcast hostility; see `reports/SESSION-0026.md`; TASK-0027 bar NPCs
      VERIFIED at Newark: `fldata::bar` parses mbases rooms/NPCs/rumour ids/bribes,
      deterministic per-base/visit rumour selection, runtime name/rumour/bribe
      resolution, device bar panel + rumour + BRIBE button (rep/credits updated);
      see `reports/SESSION-0027.md`; exact retail mission/vignette rep curves,
      per-ship faction overrides and police contraband scans
      NOT-STARTED/IMPLEMENTED-UNVERIFIED)

## Bases & economy (T2)
- [ ] Bar/ship/equipment/commodity rooms, NPC dialogue, job board,
      repair/rearm, ship purchase/trade-in, mount rules, trading,
      random missions (all types), post-campaign free play
      (TASK-0018 commodity trading VERIFIED for Li01 Manhattan + Li01_06
      data-driven prices, BUY/SELL and credits/cargo save persistence;
      TASK-0019 job board + mission vertical slice VERIFIED for Li01
      Manhattan: 3 deterministic Bounty/Strike/Courier offers from retail
      diff2money/killablesolars tables, ACCEPT/ABANDON, marked NPC targets,
      objective HUD, combat/dock completion, payout, mission save v2 +
      v1 migration; TASK-0025 faction/reputation effects VERIFIED for
      mission success/abort/failure events, NPC kill events wired, bar
      bribe button and rep-based pricing, save v5; see
      `reports/SESSION-0025.md`; TASK-0027 bar NPCs + real rumours + NPC
      bribe offers VERIFIED at Newark (Li01_08_base) and data-driven parser;
      see `reports/SESSION-0027.md`; other-system boards, random vignette
      mission types, other-base bar NPCs verification and campaign story
      missions NOT-STARTED/IMPLEMENTED-UNVERIFIED; TASK-0022 ship dealer + equipment dealer
      VERIFIED at docked Manhattan (`Li01_08_base`, ship offers fallback
      to `Li01_01_base`): data-driven ship packages/hull/hold/price,
      50% hull-price trade-in, loadout reset + render-thread CMP reload,
      primary gun mount (`hp_gun_special*`) and shield mount, 50% sell of
      mounted non-stock gear, repair kits, persisted in save v4; see
      `reports/SESSION-0022.md`; other bases/systems catalogs, per-hardpoint
      mount rules, thrusters/missiles, fuel/ammo rearm, reputation gating,
      and bar/equipment rooms NOT-STARTED; TASK-0023 real names VERIFIED:
      PE resource-only DLL parser resolves RT_STRING names/RT_HTML infocards
      from freelancer.ini `[Resources]` DLLs (7 libraries, 13,121 names,
      5,307 infocards) and wires real names into trader commodities, ship
      and equipment dealer rows, HUD target/base labels, and job-board/
      active mission text (including KillableSolar `string_id` target names);
      corrected Li01 job-board labels to Newark Station (`Li01_08_base`) /
      New York; infocard HTML panels, other languages and non-Li01 UI
      verification NOT-STARTED; see `reports/SESSION-0018.md`,
      `reports/SESSION-0019.md`, `reports/SESSION-0022.md` and
      `reports/SESSION-0023.md`)

## Campaign (T3)
- [ ] Intro + M01A/M01B, M02–M13: objectives, triggers, THN/RTC
      cutscenes, dialogue/comms, fail states, checkpoints, level gates,
      ending, post-campaign transition
      (TASK-0029 campaign spike VERIFIED scope: `fldata::campaign` parses
      14/14 retail mission scripts — 395 objectives / 2984 triggers /
      231 dialog sets / 733 dialog lines, 395/395 objective ids resolved;
      TASK-0031 bounded trigger interpreter replaces STORY button:
      M01A opening popup/room/bar/offer/decline/re-offer/accept/launch
      flow trigger-driven on SM-S908E, dialogue cards resolved from
      retail resources with speaker (`juni`), new-game start state from
      `newcharacter.ini`, save v8 campaign fields with v1-v7 migration;
      verb census in `reports/evidence/session31_census.txt`; see
      `docs/CAMPAIGN.md`, `reports/SESSION-0031.md`. TASK-0032 M01A space
      slice VERIFIED on SM-S908E through Li01 trade-lane section: spawns,
      comm/NN objectives mlog_21830 → mlog_tl1 → mlog_docktl, Ring146 lane
      entry TLEntered and lane exit mlog_meettransports; mid-mission save/load
      verified; see `reports/SESSION-0032.md` and `reports/screenshots/session-0032/`.
      Remaining beats after mlog_meettransports, M01B, M02–M13,
      THN/RTC cutscenes, voices, full fail states/checkpoints and
      post-campaign transition NOT-STARTED)
- [ ] Mission matrix: autopilot test + manual playthrough each

## Audio & presentation
- [ ] Dynamic music, SFX, dialogue, comms, ambient, video playback,
      particles, nebulae, starspheres, planets, lighting, HUD fidelity
      - [~] TASK-0020 native AAudio PCM SFX complete and verified on device
        (weapon fire/NPC positional fire, dock/undock, mission complete, UI
        click; mute/volume persisted in save v3; lifecycle pause/resume).
      - [~] TASK-0021 MP3-in-WAV music/ambience/engine decode and playback
        complete and verified on device (minimp3 CC0, flight music
        `music_li_space`, space ambience `zone_field_debris`, engine loop
        `engine_li_fighter_loop` with throttle pitch/gain, Manhattan docked
        `music_bar_generic03`; 1,620/1,620 retail MP3 WAV probes OK; host
        CTest 14/14). TASK-0030 master/music/sfx volume + mute settings
        persisted and wired to audio buses (audible loudness magnitude
        IMPLEMENTED-UNVERIFIED). Dialogue/comms MP3, base room ambience, other-system
        device runs, 3D rolloff and audio focus ducking are NOT-STARTED or
        IMPLEMENTED-UNVERIFIED; video/particles/lighting/HUD fidelity
        NOT-STARTED.

## Multiplayer (required, T4)
- [ ] Server browser, direct connect, persistent characters, chat,
      grouping, player trading, PvP, co-op missions, reconnect,
      vanilla-server compatibility verified (not assumed)

## Mods & FLHDE (T5)
- [ ] Overlay mod support + activation order, FLHDE
      download/verify/install/rollback, HD assets, QoL toggles
      (default: original behaviour)

## Android completeness
- [ ] Full settings, accessibility, suspend/resume, save
      export/import/backup (atomic writes + corruption detection),
      crash diagnostics, storage management, safe graphics defaults
      + config reset preserving saves, ASTC texture cache/streaming,
      soak + performance budgets per scene type
      (TASK-0018 app-private save `save.txt`: atomic tmp+rename, FNV-1a
      checksum, corrupt backup/restart unit-tested and device-verified;
      export/import/backup UI and multiple save slots NOT-STARTED; TASK-0030
      settings screen + versioned `settings.txt` persistence/clamps/legacy-key
      migration VERIFIED, corrupt settings reset preserving saves VERIFIED,
      safe graphics defaults + live render-scale/MSAA apply VERIFIED, Reset
      Settings preserving saves VERIFIED; HUD scale/invert-Y/sensitivity/
      aim-assist persistence+wiring VERIFIED, perceptual magnitude
      IMPLEMENTED-UNVERIFIED; full accessibility/soak NOT-STARTED;
      `reports/SESSION-0030.md`)
