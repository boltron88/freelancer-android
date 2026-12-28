# SESSION-0012 — TASK-0012 flyable space scene

Device: SM-S908E (Android, arm64-v8a), `127.0.0.1:5599`.
Task: GitHub Issue #12 — flyable space scene with touch flight controls,
procedural starfield, real station reference, fixed-timestep unit-tested
flight math, in-flight screenshots, no regression of lifecycle/orientation.

## What changed
- `engine/fldata/include/fldata/flight.h`: fixed-timestep flight model
  (`kFixedDt = 1/120 s`, 30–250 m/s, yaw/pitch/roll rates, auto-bank,
  forward/right/up basis for rendering).
- `engine/fldata/tests/flight_test.cpp` + CMake registration: 6th CTest case
  covering forward vector, fixed-step integration, throttle clamp, steering,
  pitch clamp and roll decay.
- `app/src/main/cpp/main.cpp`:
  - Refactored ship loader into `appendModel()` and added `loadScene()` that
    loads `bw_fighter.cmp` (player ship) and
    `DATA/SOLAR/DOCKABLE/trading_outpost_lod.cmp` with
    `DATA/SOLAR/solar_mat_dockable02.mat` (station reference).
  - Procedural 900-star starfield (1800 triangles, opposite-winding triangles,
    rendered with rotation-only view matrix) in the same Vulkan scene.
  - Flight steps in the render loop with a fixed 1/120 s accumulator clamped
    to 0.25 s per frame; chase camera follows ship position/basis; station is
    rendered at `(550, 40, -1800) m`; fragment push constants extended to
    128 bytes with a 3x4 normal-basis matrix for arbitrary ship orientation.
  - Periodic `flight:` log line for verification; scene load log reports
    per-model and total triangle counts.
- `app/src/main/java/com/freelancer/android/MainActivity.java`:
  - Touch controls: drag left zone (68% width) for steer/X+Y, drag right zone
    for throttle; multi-touch tracked per pointer; native input via
    `nativeSetInput()`; release zeros input (throttle holds speed).
  - Overlay includes live flight telemetry (`nativeGetFlightInfo()`) and
    control hint.
- No retail files copied into repo/APK; no unlock code recorded anywhere.

## Build and tests — VERIFIED
- Host regression: `cmake -S engine/fldata -B build-host -DCMAKE_BUILD_TYPE=Debug && cmake --build build-host --parallel 6 && ctest --test-dir build-host --output-on-failure`
  → **6/6 tests passed** (`flight_test` included).
- Android: `./gradlew assembleDebug` exit 0, APK installed on device.

## Device verification — VERIFIED
- Startup scene log:
  `Scene loaded: ship bw_fighter.cmp (parts=7 joints=6, 622 tris) | station trading_outpost_lod.cmp (5402 tris, r=260.6 m) | stars=900 | total=7824 tris draws=54 mats=32 tex=14 | 2115x1080`
  `FIRST FRAME presented: extent 2115x1080 draws=54 indices=23472 textures=14 modelLoaded=1`
- In-flight screenshots (all with scene, ship, station and HUD overlay):
  - `reports/evidence/session12-initial.png` — initial chase view, speed 30 m/s.
  - `reports/evidence/session12-throttle.png` — mid throttle drag on right zone.
  - `reports/evidence/session12-turn.png` — left-zone steer drag, yaw/pitch
    applied, station visible as reference.
- Touch flight telemetry from logcat during the same run:
  - cruise: `speed=30 m/s pos=(0, 0, -418) ...`
  - throttle drag: `speed=67 m/s pos=(0, 0, -499) ...`
  - throttle held: `speed=103 m/s pos=(0, 0, -689) ...`
  - steer drag: `speed=103 m/s pos=(92, 41, -850) yaw=1.08 pitch=0.41 roll=-0.11`
  All from one PID 5935.
- Performance (measured, not aspirational): `Presented frame 840` at
  18:38:22.809 through `Presented frame 1200` at 18:38:28.812 =
  360 frames / 6.003 s ≈ **60.0 fps** (extent 2115x1080, 7,824 triangles,
  54 draws). Target ~60 fps met in this scene.
- Lifecycle check (same build): after HOME, logcat showed
  `surfaceDestroyed` at 18:38:29.836, relaunch
  `surfaceCreated 2115x1080` at 18:38:30.769 and
  `FIRST FRAME presented: extent 2115x1080` at 18:38:30.981; landscape
  orientation and surface extent remained 2115x1080. App force-stopped after
  testing.
- Device lock/unlock transitions from TASK-0011 were **NOT re-run** this
  session; their code path was not touched. Orientation config (`sensorLandscape`,
  configChanges) unchanged.

## GitHub Actions — VERIFIED
- Commit `38fd25a`: run `52233255500` completed **success**
  (`host-tests: success`, `build: success`). Report-only follow-up commit
  re-runs the same workflow.
