# Session 0010 — TASK-0010 rendering fixes

Date: 2026-12-28
Task: GitHub Issue #10 / TASK-0010.
Device: Samsung SM-S908E (Adreno 730), Android 16 / SDK 36, arm64-v8a.

## Result

- **VERIFIED** — Ship renders upright and exterior-visible on device after
  negating projection Y (`m[5] = -f` in `mat4Perspective`). Before the change
  the ship was vertically inverted and back-face culling exposed the inside;
  after the change the textured exterior is upright. Evidence:
  `reports/evidence/session-0010-landscape.png`.
- **VERIFIED** — App runs in landscape (`android:screenOrientation=
  "sensorLandscape"`), Surface extent `2115x1080` inside a `2316x1080`
  landscape display. On-screen diagnostics overlay is readable and the
  `Import folder` button is fully visible (not clipped by nav bar/cutout).
- **VERIFIED** — While checking landscape I found a SESSION-0009 regression:
  the diagnostics overlay was hidden because the `SurfaceView` was added above
  it; `surfaceView` now goes into the root at index 0, and
  `root.setFitsSystemWindows(true)` keeps the edge-to-edge window content out
  from under system bars.
- **VERIFIED** — Host CTest 5/5 passed after fresh CMake configure/build;
  `./gradlew assembleDebug` exit 0 (`BUILD SUCCESSFUL in 1m 7s`); debug APK
  installed with `adb install -r` over existing app data.

## Issue #10 items

### 1. Upside-down / inside-out model — VERIFIED FIXED

`app/src/main/cpp/main.cpp`: projection now maps world +Y to Vulkan NDC -Y
(`m[5] = -f`). This both restores screen uprightness (Vulkan framebuffer Y is
down) and restores the expected front-face winding for `frontFace =
VK_FRONT_FACE_COUNTER_CLOCKWISE`, so back-face culling keeps the exterior.

Offline retail `bw_fighter.cmp` winding check (`geometry_validate`-style host
probe): 1150 triangles total; 1088 have triangle winding agreeing with vertex
normals, 47 opposite, 15 degenerate. Not a repo test; one-off probe run.

### 2. Portrait-only to landscape lock — VERIFIED

`app/src/main/AndroidManifest.xml`: added
`android:screenOrientation="sensorLandscape"`. Device logcat shows landscape
extent `2115x1080`; screenshot `reports/evidence/session-0010-landscape.png` is
2316x1080 with overlay text and `Import folder` fully readable.

### 3. Lifecycle survive app switching — PARTIAL

Code added:
- `MainActivity.java`: logs `onResume`, `onPause`, `onDestroy`,
  `surfaceCreated`, `surfaceChanged`, `surfaceDestroyed` under tag `FLANDROID`.
- `main.cpp`: logs `Surface created/changed/destroyed`, `Stopping render
  thread`; existing stop log still reports presented frame count.
- `main.cpp`: `vkAcquireNextImageKHR` now waits 100 ms per attempt and loops
  while `g_running` instead of `UINT64_MAX`, so a surface destroy while waiting
  for an image cannot block `stopThread()` join indefinitely.
  **IMPLEMENTED-UNVERIFIED** for the rare acquire-timeout path; no hang was
  observed on device.

**VERIFIED — Home/relaunch cycles (new APK):** 3 consecutive Home →
re-launch cycles each logged:
`onPause` → `surfaceDestroyed` → `Surface destroyed` → `Stopping render
thread` → `Render thread stopped after N presented frames` → `onResume
renderActive=true` → `surfaceCreated 2115x1080` → new swapchain →
`FIRST FRAME presented`. Final run presented 120 frames (~60 FPS). Logs at
17:20:33, 17:20:37, 17:20:41.

**VERIFIED — Recents cycle (new APK):** `input keyevent 187` (APP_SWITCH)
then relaunch: `onPause` at 17:20:50.780, render thread stopped after 2386
frames, `onResume`/`surfaceCreated` at 17:20:51.249–.274, new swapchain and
frames 1→120 presented. No crash, no black screen.

**VERIFIED — screen off stops cleanly (new APK):** `input keyevent 26` (power
off): `onPause` 17:21:01.702 → `surfaceDestroyed` 17:21:01.716 → `Stopping
render thread` → `Render thread stopped after 3013 presented frames` at
17:21:01.739. No crash.

**BLOCKED — lock/unlock resume check:** after screen off, turning the display
on left `mCurrentFocus=Window{... UnintentionalLcdOn}` and after swipe
`mCurrentFocus=Window{... Bouncer}` (secure PIN keypad, same as SESSION-0009).
No PIN available, so unlock and post-unlock resume could not be exercised on
this build. What would unblock: enter the device PIN once while ADB stays
authorized, then power off → on → unlock → check `onResume`/`surfaceCreated`/
`FIRST FRAME`.

**IMPLEMENTED-UNVERIFIED — notification shade:** `cmd statusbar
expand-notifications` / `collapse` was sent but overlapped the recents test in
the same step, so its pause/resume effect was not isolated. No crash or black
screen occurred. Needs a clean isolated retest after unlock.

**User-reported app-switch failure not reproduced:** exact steps tried on
pre-fix build `0863da4` and new build: Home (`KEYCODE_HOME`) → relaunch, Home
→ Settings → relaunch, recents (`KEYCODE_APP_SWITCH`) → relaunch, power off
(stop). All logged clean stop and frames re-presented; no crash/black screen
observed. The acquire-timeout loop above is defensive hardening, not a
confirmed fix for a reproduced failure.

## Files changed

- `app/src/main/cpp/main.cpp` — projection Y flip, bounded acquire timeout,
  lifecycle logs.
- `app/src/main/AndroidManifest.xml` — `sensorLandscape`.
- `app/src/main/java/com/freelancer/android/MainActivity.java` — lifecycle
  logs, SurfaceView z-order fix, `fitsSystemWindows`.
- `reports/evidence/session-0010-landscape.png` — device landscape screenshot.
- `memory/STATUS.md`, `memory/FEATURES.md` — milestone/feature notes.

## Commit / CI

- **VERIFIED** — Code, report, screenshot and memory updates committed and
  pushed as `e30f53b`; GitHub Actions run `52223975668` passed both
  `host-tests` (CTest 5/5) and `build` (debug APK + artifact upload).
