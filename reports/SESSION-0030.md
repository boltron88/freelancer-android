# SESSION-0030 — TASK-0030 settings, controls, pause/title (GitHub Issue #30)

Date: 2026-12-30
Status labels: VERIFIED = reproduced on SM-S908E or host tests;
IMPLEMENTED-UNVERIFIED = code present/compiled but effect not measured;
BLOCKED = cannot proceed; NOT-STARTED = untouched.

## Summary
- **VERIFIED** — Versioned text settings file `settings.txt` (default
  `version=1`) with all requested fields: master/music/sfx volume, mute,
  resolution scale, MSAA on/off, starfield density, HUD scale, invert Y,
  touch sensitivity, auto-aim assist strength, left-handed preset, custom
  touch layout (4 buttons: drag x/y, pinch size). Safe clamps (render scale
  0.5–1.0, MSAA defaults off, volumes 0–1, etc.), corrupt-file backup to
  `settings.txt.bad` + reset to defaults preserving `save.txt`.
- **VERIFIED** — Legacy v0 settings keys (`volume`, `muted`,
  `graphics_scale`, `starfield_density`) migrate and are accepted; host
  `settings_test` asserts this. Import of old save-owned audio fields
  (`save.txt` v7 `audio_volume`/`audio_muted`) into a missing settings file
  is **IMPLEMENTED-UNVERIFIED** (path compiled and present; checksum-guarded
  save fixture not mutated on device to avoid corrupting the test save).
- **VERIFIED** — Settings screen UI with sliders, checkboxes, Reset Settings
  confirmation dialog. Values persisted across force-stop/relaunch; corrupt
  settings file (`garbage`) recovered to defaults on device and `save.txt`
  remained intact. Reset Settings restored all defaults (master/music/sfx
  0.8, muted=0, scale=1.0, MSAA=0, star density=1.0, HUD 1.0, invert=0,
  sensitivity=1.0, aim assist=0.35, right-handed defaults) and preserved the
  save (`credits=2000`).
- **VERIFIED** — Graphics live apply on SM-S908E: changed resolution scale
  to 50% and enabled 2x MSAA through settings UI; renderer recreated targets
  and gameplay ran at ~60 fps, no crash/ANR. Reset settings back to 1.0x /
  1x MSAA and verified ~60 fps again. Unsupported-MSAA fallback path is
  **IMPLEMENTED-UNVERIFIED** (device supports 2x; fallback not forced).
- **VERIFIED** (persistence/live wiring) / **IMPLEMENTED-UNVERIFIED**
  (audible/visual magnitude) — starfield density bucket filter (set to 9%
  in settings on device and persisted), HUD scale (`setHudScale` adjusts
  marker/text size), invert Y and touch sensitivity applied in native input
  path, auto-aim assist steering factor applied toward selected target.
  Device tests verified UI/persistence and no regressions; exact perceptual
  effect of HUD scale/invert/sensitivity/aim assist was not measured.
- **VERIFIED** — Touch layout edit mode: opened from Settings, dragged FIRE
  button (x/y changed from 0.86/0.72 to 0.6268/0.4637, `layout_custom=1`
  persisted), Left/Right handed preset toggled (`left_handed=1`, buttons
  mirrored to x=0.14, defaults restored on reset). Pinch resize is
  **IMPLEMENTED-UNVERIFIED** on physical multi-touch (implementation uses
  Android `ScaleGestureDetector`/touch listener; adb single-pointer cannot
  synthesize a reliable two-finger pinch here).
- **VERIFIED** — Pause menu (Resume / Settings / Quit to title), Android
  BACK opens pause (manifest opts out of predictive back so legacy
  `onBackPressed` works on targetSdk 36), Settings from pause returns to
  pause on Done, Quit to Title shows title overlay. Title stub has
  Continue and New Game with honest `Campaign start state: DEFERRED`
  label. New Game confirmation dialog actually resets `save.txt` (credits
  2000, Li01) while leaving `settings.txt` intact; Cancel/Reset Save paths
  confirmed. Campaign start remains deferred by design.
- **VERIFIED** — No retail files modified/committed; no unlock code; no
  proprietary assets added. Audio mixer buses/mute wired; actual loudness
  change per slider is **IMPLEMENTED-UNVERIFIED** (no acoustic capture).

## Changes
- `engine/fldata/include/fldata/settings.h`, `src/settings.cpp`,
  `tests/settings_test.cpp`: versioned settings model, parse/serialize,
  clamps, legacy migration, corrupt backup/reset preserving save, atomic
  temp+rename save, host assertions.
- `engine/fldata/CMakeLists.txt`: builds `settings.cpp` and
  `settings_test`.
- `engine/fldata/include/fldata/audio.h`, `src/audio.cpp`,
  `app/src/main/cpp/audio_android.{h,cpp}`: audio master/music/sfx volume
  buses + mute controls used by settings.
- `app/src/main/cpp/main.cpp`: settings load/save on `nativeSetSavePath`
  (separate `settings.txt`), JNI `nativeGetSettings`/`nativeSetSetting`/
  `nativeResetSettings`/`nativeGetSettingsNotice`, live apply for audio,
  graphics dirty flag (swapchain/targets recreate for render scale/MSAA),
  starfield bucket filter, HUD/pause freeze (`g_paused`), input
  sensitivity/invertY, aim assist factor, New Game reset preserving
  settings, graphics config reset recovery.
- `app/src/main/java/com/freelancer/android/MainActivity.java`:
  settings overlay UI rows, overlay controls, touch layout edit mode
  (drag + pinch size, done/cancel, handedness), title stub with
  Continue/New Game confirmation, pause menu, settings notice display,
  native bindings.
- `app/src/main/AndroidManifest.xml`: `enableOnBackInvokedCallback="false"`
  so BACK reaches pause flow on targetSdk 36.
- `reports/screenshots/session-0030/`: device screenshots listed below.
- `memory/STATUS.md`, `memory/FEATURES.md`, `memory/DECISIONS.md`.

## Device evidence (SM-S908E, Android, arm64-v8a debug APK)
Screenshots under `reports/screenshots/session-0030/`:
- `title_final.png` — title stub with Continue/New Game and honest campaign
  deferred note.
- `newgame_confirm.png` — New Game reset-save confirmation dialog.
- `after_newgame.png` — after New Game confirm: gameplay with fresh save
  (credits 2000) while settings remain.
- `pause_back_final.png` — pause overlay opened via Android BACK after
  clean relaunch (Resume/Settings/Quit to title).
- `settings_final.png` — settings screen default values (volumes, mute,
  resolution scale slider).
- `settings_scrolled_final.png` — scrolled settings (HUD scale, Invert Y,
  Left-handed, touch sensitivity, auto-aim assist strength, controller
  mapping note).
- `settings_reset.png` — Reset Settings confirmation dialog.
- `settings_reset_done.png` — after Reset Settings, defaults restored.
- `layout_edit_final.png` — touch layout edit bar + draggable buttons.
- `layout_dragged.png` — FIRE dragged; persisted `btn0_x=0.6268`,
  `btn0_y=0.4637`, `layout_custom=1`.
- `layout_left.png` — left-handed preset mirrored buttons;
  `left_handed=1`, x=0.14.
- `msaa_on.png` — MSAA 2x enabled + resolution scale 50% in settings.
- `gameplay_msaa.png` — gameplay at 50% scale + 2x MSAA (~60 fps).
- `corrupt_recovered.png` — app launched after `settings.txt` replaced with
  `garbage`: settings recreated at `version=1` defaults; save preserved.
- `quit_to_title.png` — Quit to title from pause.
- `gameplay_60fps.png` — final default settings gameplay log overlay
  `fps=61` (min 59.6), draw/tris counters intact.

Commands checked:
- `cmake --build build-host --parallel` (then `ctest --test-dir build-host
  --output-on-failure`): **21/21 passed**, including new `settings_test`.
- `./gradlew assembleDebug --offline`: **BUILD SUCCESSFUL**.
- `adb install -r app/build/outputs/apk/debug/app-debug.apk`: Success.
- On-device settings persistence, corrupt reset, reset-settings preserving
  save, New Game reset, layout drag/handedness, MSAA/scale live apply,
  pause via button and BACK, title Continue/New Game confirm flows
  reproduced with adb (screenshots above).
- `run-as com.freelancer.android cat files/settings.txt` confirmed
  versioned file and fields; `files/save.txt` preserved `credits=2000`
  across settings reset/new-game resets as expected.

## Open / deferred (honest)
- Pinch resize touch layout: **IMPLEMENTED-UNVERIFIED** on physical
  multi-touch (host/adb limitation).
- Audible audio slider/mute effect, HUD scale visual size, invert-Y/sensitivity
  feel and aim-assist steering strength: **IMPLEMENTED-UNVERIFIED** for
  perceptual magnitude; persistence/wiring verified.
- Save-owned legacy audio migration into `settings.txt`:
  **IMPLEMENTED-UNVERIFIED** on device.
- Unsupported MSAA fallback path: **IMPLEMENTED-UNVERIFIED** (device
  supports 2x; fallback code not exercised).
- Campaign start state interpreter/dialogue: **NOT-STARTED** (deferred per
  brief; title says so honestly).
- Physical gamepad/keyboard full rebinding: **NOT-STARTED** (out of scope;
  existing controller mapping doc untouched).
- Full accessibility/audio focus ducking/base room ambience etc remain
  NOT-STARTED (outside Issue #30 scope).

## GitHub Actions
- **VERIFIED** — run `52677285036` on commit `2a20514`: `host-tests` passed (CMake build + CTest **21/21**) and `build` passed (debug APK + artifact upload).
