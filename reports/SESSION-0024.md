# Session 0024 — TASK-0024 nav map + NPC facing (GitHub Issue #24)

Date: 2026-12-29
Status legend: **VERIFIED** / **IMPLEMENTED-UNVERIFIED** / **BLOCKED** / **NOT-STARTED**

## Scope executed
- NPC model orientation fixed so NPCs face their travel direction (renderer model matrix was multiplying columns where the shared convention is column-major 4x4).
- System map and universe map overlay with real object/system names, jump connections, pan, pinch zoom and tap-to-target.
- Out of scope untouched: route autopilot, exploration/visited persistence, reputation colours.

## Implementation
- `engine/fldata/include/fldata/npc.h`, `engine/fldata/src/npc.cpp`: added `fldata::npc::facingMatrices(forward, model, rot)` producing a column-major model matrix `[right, up2, -forward]` (local -Z nose) and matching row-major rotation for normals.
- `app/src/main/cpp/main.cpp`: NPC instance now uses `facingMatrices` (model columns correct, no transpose); `buildSystemMapSnapshot` exports player pose + system objects (tradelane rings omitted); `buildUniverseMapSnapshot` exports `loadUniverse` systems/edges; JNI `nativeSetMapOpen`, `nativeGetMapData`, `nativeMapSetTarget`; map target request applied under `g_flightMutex` to `g_targetIndex`.
- `engine/fldata/include/fldata/system.h`, `engine/fldata/src/system.cpp`: `UniverseSystem`/`UniverseGraph`, `loadUniverse` (parses `DATA/UNIVERSE/universe.ini` `[System]` fields and each system INI `[Object]` `goto` first token; deduplicated directed edges; retail: **53 systems with positions, 178 edges**), `projectMapPoint` aspect-fit projection.
- `app/src/main/java/com/freelancer/android/MapView.java` (new): full-screen opaque Canvas overlay; `SYSTEM`/`UNIVERSE` toggle, `CLOSE`, real-name labels, system markers (station/planet/gate/hole/star/other), jump connection lines, current-system highlight, player marker, drag pan, pinch zoom, tap nearest object -> `nativeMapSetTarget`.
- `app/src/main/java/com/freelancer/android/MainActivity.java`: added MAP button to action bar, attached `MapView` above combat/base layers, opens/closes map with `nativeSetMapOpen`, refreshes snapshot from status poll, closes map when docking.
- `engine/fldata/tests/npc_test.cpp`: tests identity/arbitrary forward matrices, model-vs-normal consistency, and route-bend travel alignment / turn-rate smoothness.
- `engine/fldata/tests/system_test.cpp`: tests universe graph parse (system positions, jump edges, dedup) and `projectMapPoint` center/axes/aspect bounds.

## Verification
- **VERIFIED** — Host debug build CTest **16/16 passed** (`reports/evidence/SESSION-0024/tests.txt`), including the new `npc_test` and `system_test` assertions.
- **VERIFIED** — Retail read-only universe graph via `fldata::loadUniverse`: 53 systems with positions and names resolved, 178 unique directed jump edges (`reports/evidence/SESSION-0024/universe_graph.txt`).
- **VERIFIED** — Debug ARM64 APK built (`./gradlew :app:assembleDebug`, exit 0), installed and launched on SM-S908E.
- **VERIFIED** — Device maps: MAP button opens New York system map with real labels (`02_system_map.png`), UNIVERSE toggle shows all systems with real names and jump connections, New York highlighted (`03_universe_map.png`), drag pan works (`06_system_pan.png`).
- **VERIFIED** — Tap-to-target: tapping `Aggressor` on system map shows selection ring (`04_system_selected.png`); closing map returns to flight with target HUD changed to the tapped object and HUD shows 60 fps (`05_target_after_map.png`, cropped target line: `[MISSION_SATELLITE]`, matching Aggressor object).
- **VERIFIED** — Regression: game launches, renders, flight HUD shows `FPS=60`, existing buttons/target/dock flow visible; no native crash in logcat.
- **IMPLEMENTED-UNVERIFIED** — Pinch zoom gesture implemented with two-pointer tracking; no physical two-finger adb gesture was executed on device (pan and taps were device-tested).
- **IMPLEMENTED-UNVERIFIED** — NPC facing has deterministic synthetic orientation/turn tests and device flight run, but no isolated close-up NPC visual screenshot was captured; the model matrix fix is covered by matrix consistency tests.
- **NOT-STARTED** — Route autopilot, visited/exploration persistence, reputation colours (explicitly out of scope).
- **BLOCKED** — None.

## Files
- Code/tests as listed above; evidence in `reports/evidence/SESSION-0024/`.
- Git commit: `73af3c3` (TASK-0024: nav maps with real names and NPC facing).
- **VERIFIED** — GitHub Actions run `52460362991` on `73af3c3`: `host-tests` success (26s, CTest 16/16), `build` success (debug APK + artifact upload).
