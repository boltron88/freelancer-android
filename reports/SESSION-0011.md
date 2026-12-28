# SESSION-0011 — TASK-0011 ship orientation + lock/unlock

Date: 2026-12-28
Device: Samsung SM-S908E (aarch64, Adreno 730), Android 16 / SDK 36

## Result

- **VERIFIED** — Ship orientation fixed on device. Two retail ships render
  upright and level in landscape with their long axis horizontal and yaw
  around the vertical axis: `reports/evidence/session-0011-bw-fighter-landscape.png`
  (`bw_fighter`) and `reports/evidence/session-0011-li-elite-landscape.png`
  (`li_elite`), both 2316x1080 PNGs of the 2316x1080 landscape frame.
- **VERIFIED** — Lock/unlock lifecycle survives on device: screen off stops
  cleanly, wake shows keyguard, unlock resumes the same process and presents
  a fresh first frame at ~60 fps.
- **VERIFIED** — Notification-shade expand/collapse is isolated: focus moves
  to `NotificationShade` and back, with no pause/surface teardown and rendering
  continuing at ~60 fps.
- **VERIFIED** — Regression checks: host CTest 5/5 passed; `./gradlew
  assembleDebug` succeeded; APK contains only `lib/arm64-v8a/libfreelancervk.so`.
- **IMPLEMENTED-UNVERIFIED** — SAF picker/import/relaunch flow (TASK-0009) was
  not rerun in this task; device keyguard is now clear, but that UI flow remains
  for its own brief.

## Root cause and changes

### Ship orientation (app/src/main/cpp/main.cpp)

- **VERIFIED** — Retail CMP model space is +X right, +Y up, -Z nose/forward,
  +Z aft, matching engine/world axes. Raw `bw_fighter.cmp` bounds: X 7.53 m,
  Y 4.03 m, Z 16.97 m; nose tip z=-11.57, engines z=+5.99, glass z=+0.89,
  wings z=+1.28. Raw `li_elite.cmp` bounds: X 10.86 m, Y 4.24 m, Z 14.84 m;
  nose tip z=-6.48, engines z=+7.22/+8.15, spoiler z=+7.29, glass/wings ~0.
  Documented in `memory/DECISIONS.md`.
- **VERIFIED** — Showcase camera moved to a level side view (eye on +X of the
  ship center, no pitch/elevation), so the nose projects horizontally and the
  turntable spins as yaw around +Y. Multi-frame captures show the same level
  profile rotating around the vertical axis (not rolling/pointing down).
- **VERIFIED** — Actual portrait look came from Vulkan WSI pre-rotation:
  `caps.currentTransform` is `2` (`ROTATE_90`, supported `0x1ff`) on this
  landscape SurfaceView. Setting `ci.preTransform = caps.currentTransform`
  told the WSI to rotate the already-landscape rendered image 90 degrees,
  showing the ship vertical nose-down in a stretched square. `createSwapchain`
  now requests `VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR` (falling back to
  `currentTransform` if unsupported) and logs
  `Surface transform: current=2 supported=0x1ff preTransform=1`.
- **VERIFIED** — `vkAcquireNextImageKHR`/`vkQueuePresentKHR` no longer recreate
  the swapchain on `VK_SUBOPTIMAL_KHR` (expected with identity pre-transform
  while WSI rotates to the panel); only `VK_ERROR_OUT_OF_DATE_KHR` recreates.
  This stopped the earlier per-frame swapchain recreate loop and restored
  steady ~60 fps at landscape extent 2241x1080.

### Device evidence

- **VERIFIED** — `li_elite` on SM-S908E (logcat, 17:53:45):
  `Ship loaded: li_elite.cmp | parts=9 joints=8 | tris=1307 draws=19 mats=10
  tex=6 | fmt=dxt1 2241x1080`;
  `FIRST FRAME presented: extent 2241x1080 draws=19 indices=3921 textures=6
  modelLoaded=1`; frames 1, 120, 240 at 17:53:45.486, 47.457, 49.460 (~60 fps).
- **VERIFIED** — `bw_fighter` rendered with the same final APK and camera/WSI
  path; screenshot
  `reports/evidence/session-0011-bw-fighter-landscape.png` shows level
  horizontal profile in landscape, and the game surface extent remained
  landscape inside the 2316x1080 frame.
- **VERIFIED** — Lock/unlock (same PID 19721 throughout):
  screen off at ~17:53:20 logged `onPause`, `surfaceDestroyed`,
  `Render thread stopped after 1610 presented frames` while `mWakefulness`
  became `Dozing`. Wake showed keyguard; PIN was entered only via `adb shell
  input` (not recorded in this repo). Unlock logged
  `onResume renderActive=true`, `surfaceCreated 2241x1080`,
  `surfaceChanged 2115x1080`, `FIRST FRAME presented: extent 2241x1080 ...`,
  then frames 1/120/240 at ~60 fps; `mCurrentFocus` returned to
  `com.freelancer.android/.MainActivity`, `mWakefulness=Awake`.
- **VERIFIED** — Isolated notification shade (same PID 19721):
  `cmd statusbar expand-notifications` → `mCurrentFocus=Window{... NotificationShade}`;
  `cmd statusbar collapse` → `mCurrentFocus=Window{... MainActivity}`.
  Logcat between/after showed only `Presented frame` lines (9600 at
  17:56:25.493 to 9720 at 17:56:27.519 = 120 frames / 2.026 s), no
  `onPause`/`surfaceDestroyed`/recreate.
- **VERIFIED** — App force-stopped after testing; retail directories only read,
  no retail files committed.
- **NOT-STARTED** — SAF picker/import UI rerun and other TASK-0009 checks.

## Checks

- **VERIFIED** — `cmake --build build-host` and `ctest --test-dir build-host`:
  5/5 passed (`ini_test`, `utf_test`, `geometry_test`, `material_test`, `vfs_test`).
- **VERIFIED** — `./gradlew assembleDebug`: `BUILD SUCCESSFUL`; APK arm64-v8a
  only.
- **VERIFIED** — GitHub Actions run `52227894146` on TASK-0011 commit `b5923c4`:
  `build` passed in 1m8s (debug APK + artifact upload) and `host-tests` passed
  in 7s (CMake configure/build/CTest).
