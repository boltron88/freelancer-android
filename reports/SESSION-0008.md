# Session 0008 — TASK-0008 First ship on screen

Date: 2026-12-28
Task: GitHub Issue #8 / TASK-0008 (first real ship rendered in Vulkan).
Scope: one ship on screen only; no TASK-0009 work, no importer/VFS, no controls.

## Result

**VERIFIED** — `bw_fighter` renders textured, lit and slowly rotating in
perspective on the SM-S908E (Adreno 730, Vulkan 1.1.128), with depth test,
back-face culling and live on-screen overlay showing GPU, model path, load
counts, frame count and FPS. Screenshot evidence:
`reports/evidence/session-0008-ship.png`.

**VERIFIED** — Asset paths are supplied by the Activity via intent extras
(`--es model <path> --es materials <path>`) or default to the read-only retail
installation (`.../DATA/SHIPS/BORDER_WORLD/BW_FIGHTER/bw_fighter.cmp` and
`bw_ships.mat`). Scoped-storage denial is reported on screen and in logcat
without crashing; tested default launch produced
`Error: cannot open .../bw_fighter.cmp: Permission denied` (the app is not
granted broad external storage access, so device tests pushed copies into
app-private storage and passed explicit intent extras). No retail files were
written or modified.

## Device run (VERIFIED)

APK build: `./gradlew assembleDebug` exit 0; host CTest 4/4 passed.

```
FLANDROID: GPU: Adreno (TM) 730 | driver: Qualcomm Technologies Inc. Adreno Vulkan Driver (...) | Vulkan 1.1.128
FLANDROID: Swapchain created: 1080x2316 format=R8G8B8A8_UNORM images=5 presentMode=2
FLANDROID: Ship loaded: bw_fighter.cmp | parts=7 joints=6 | tris=622 draws=15 mats=9 tex=6 | fmt=dxt1 1080x2316
FLANDROID: Loaded 6 joint transforms, 12 library materials, 7 library textures
FLANDROID: FIRST FRAME presented: extent 1080x2316 draws=15 indices=1866 textures=6 modelLoaded=1
```

- **VERIFIED** — Startup surfaceChanged swapchain recreation ran (`Surface resized
  to 1080x2316, recreating swapchain`) and rendered after recreation.
- **VERIFIED** — Background/foreground (Home then re-launch) stopped the render
  thread cleanly (`Render thread stopped after 2351 presented frames`) and
  recreated surface/resources on return.
- **VERIFIED** — Sustained ~59–60 FPS (frames logged in increments of 120 over
  2 s).

## Implementation

- **VERIFIED** — `app/src/main/cpp/main.cpp`: loads `.cmp` via
  `fldata::parseModel` and `.mat` via `fldata::parseMaterialLibrary` /
  `fldata::parseTextureLibrary`; maps joints to fragments, applies fixed part
  transforms to vertices/normals, resolves material IDs and diffuse textures,
  decodes DXT1/3/5 and uncompressed textures to RGBA8, uploads vertex/index/
  texture resources, creates depth attachment, dynamic viewport/scissor,
  culling, push-constant MVP/yaw/color and per-material descriptor sets.
- **VERIFIED** — `app/src/main/cpp/shaders/ship.{vert,frag}` and generated
  `app/src/main/cpp/ship_shaders.h` (glslangValidator, no runtime shader
  compiler dependency).
- **VERIFIED** — `MainActivity.java`: path extras, default retail path, status
  overlay with GPU/model/path/counts/frames/FPS and scene error reporting.
- **IMPLEMENTED-UNVERIFIED** — Multi-ship/general animation playback; only
  static fixed-joint transforms are applied and one ship (`bw_fighter`) is
  tested on device. Other ships/materials likely work but were not tested.
- **NOT-STARTED** — TASK-0009 and later; animated textures, importer/VFS,
  touch controls.

## Commit/CI

**VERIFIED** — Code/docs committed and pushed (`add749c`); GitHub Actions run
`52211216264`: `host-tests` passed and `build` passed (debug APK + artifact
upload).
