# STATUS

Last updated: 2026-12-28 (TASK-0002 complete)

## Current milestone
M0 — Environment, asset inventory, architecture decision.
- **VERIFIED** — Environment and asset inventory complete; full evidence in `reports/SESSION-0001.md`.
- **VERIFIED** — TASK-0002 hello-Vulkan spike complete; native ARM64 Vulkan APK builds in Termux, installs, launches and renders on SM-S908E. Evidence in `reports/SESSION-0002.md` and `reports/SESSION-0002-hello-vulkan.png`.
- **NOT-STARTED** — Architecture decision (open items remain in `memory/DECISIONS.md`).

## Verified
- **VERIFIED** — Android 16 (SDK 36), aarch64, Samsung SM-S908E, Termux 0.119.0-beta.3; 66 GiB storage free; 10 GiB RAM with 3.5 GiB available at inventory capture.
- **VERIFIED** — git 2.98.0, clang 21.1.8, cmake 4.5.2, ninja 1.13.2, OpenJDK 21.0.13.1, Gradle 9.9.4, Python 3.14.11, OpenCode v2.6.7; Android SDK, NDK 26.1.10909125 / 29.0.14206865, aapt2 and apksigner present; `zipalign` and `zip` absent.
- **VERIFIED** — OpenCode model list returned 36 entries (local/ofm/opencode); no data-use/training terms were shown.
- **VERIFIED** — Retail dirs were read-only accessed; no writes issued. Installed directory is the more complete game tree (8,432 files, 917,013,040 bytes, 0.854 GiB) versus ISO installer media (50 files, 608,539,868 bytes, 0.567 GiB).
- **VERIFIED** — GitHub Actions workflow ran successfully on "Add starter pack" (11s), but currently skips the Android build because `gradlew` is absent.
- **VERIFIED** — TASK-0002: `./gradlew assembleDebug` exit 0 (`BUILD SUCCESSFUL in 1m 19s`) in Termux with Gradle 9.9.4 / AGP 9.5.3 / JDK 21. Local Termux build needs user-level `android.aapt2FromMavenOverride` because `LD_PRELOAD` breaks the Maven aapt2 binary; not committed.
- **VERIFIED** — TASK-0002 APK is arm64-v8a only (`unzip -l`: `lib/arm64-v8a/libfreelancervk.so`), minSdk 26 / targetSdk 36, debug signed; installed with `adb install -r` and launched on SM-S908E.
- **VERIFIED** — TASK-0002 device logcat tag FLANDROID: GPU `Adreno (TM) 730`, driver `Qualcomm Technologies Inc. Adreno Vulkan Driver (Driver Build: 0c393b63cf, I94e2bd5684, 1746191168 Date: 05/02/25 Compiler Version: EV031.36.08.33 Driver Branch:  )`, Vulkan 1.1.128; swapchain 1080x2316 R8G8B8A8_UNORM, 5 images, presentMode 2; 240 frames presented over ~4 s with cycling hue.
- **VERIFIED** — TASK-0002 screenshot in `reports/SESSION-0002-hello-vulkan.png`; app force-stopped after test. No game files or proprietary assets committed.
- **IMPLEMENTED-UNVERIFIED** — Swapchain recreation on rotation/resume is coded but only the startup surfaceChanged recreation was observed.
- **NOT-STARTED** — GitHub Actions build with gradlew (Termux build succeeded, so Actions path was not verified this session); SDL3-vs-JNI decision; game data/engine work.

## Next task
Architecture decision in `memory/DECISIONS.md` remains open; await next brief from reviewer.
