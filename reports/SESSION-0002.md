# SESSION-0002 — TASK-0002 hello-Vulkan spike

Date: 2026-12-28
Executor: OpenCode in Termux on SM-S908E (free model only)
Task: GitHub issue #2 (TASK-0002 hello-Vulkan spike)
Result: **VERIFIED** — native ARM64 Vulkan APK builds in Termux, installs,
launches, and presents an animated solid-colour swapchain on the device.

## Scope
Minimal Android project in repo root, Java activity with SurfaceView,
C++/CMake `arm64-v8a` Vulkan library, FLANDROID logcat tag and in-app
overlay with GPU/driver info. No game data, engine, or importer added.

## Implementation
- **VERIFIED** — Gradle wrapper pinned to Gradle 9.9.4, Android Gradle
  Plugin 9.5.3, compileSdk/targetSdk 36, minSdk 26, NDK 29.0.14206865,
  CMake 3.22.1 + Ninja from installed SDK.
- **VERIFIED** — `app/src/main/java/com/freelancer/android/MainActivity.java`
  hosts a `SurfaceView` and a `TextView` overlay; JNI callbacks pass the
  `Surface` and size changes to native code, and a UI-thread poll updates
  the overlay with GPU string and presented-frame count.
- **VERIFIED** — `app/src/main/cpp/main.cpp` creates a Vulkan 1.1 instance,
  Android surface, physical-device/queue selection, logical device,
  swapchain, render pass, image views, framebuffers, command buffer and
  sync objects. It clears the swapchain image to an HSV-cycling solid
  colour and presents at vsync (~60 fps observed).
- **VERIFIED** — Driver info read at runtime with
  `vkGetPhysicalDeviceProperties2` resolved via `vkGetInstanceProcAddr`
  (needed because the minSdk 26 stub `libvulkan.so` only exports Vulkan
  1.0 symbols). `VK_KHR_driver_properties` is enabled when advertised.

## Build — Termux
- **VERIFIED** — Command: `./gradlew assembleDebug`
  - Exit code: `0`
  - Result: `BUILD SUCCESSFUL in 1m 19s`
  - APK: `app/build/outputs/apk/debug/app-debug.apk` (1.9 MiB)
- **VERIFIED** — APK contains only `lib/arm64-v8a/libfreelancervk.so`
  (`unzip -l`); `aapt2 dump badging` reports package
  `com.freelancer.android`, minSdk 26, targetSdk 36, launchable activity
  `.MainActivity`. `apksigner verify --print-certs` confirms debug signing.
- **VERIFIED** — Exact intermediate failures encountered and resolved
  (reported rather than hidden):
  1. `:app:processDebugResources` failed with
     `AAPT2 aapt2-9.5.3-16666295-linux_arm64 Daemon #0: Daemon startup failed`.
     Cause: Termux's `LD_PRELOAD` (libtermux-exec) breaks the Maven
     Linux-arm64 aapt2 binary on Android. Resolved locally with a
     user-level (not committed) `~/.gradle/gradle.properties` entry:
     `android.aapt2FromMavenOverride=/data/data/com.termux/files/home/android-sdk/build-tools/36.0.0/aapt2`.
  2. `:app:buildCMakeDebug[arm64-v8a]` failed to link with
     `ld.lld: error: undefined symbol: vkGetPhysicalDeviceProperties2`
     (minSdk 26 Vulkan stubs). Resolved by loading the symbol through
     `vkGetInstanceProcAddr`.
- **VERIFIED** — GitHub Actions fallback was not required, but after push
  the existing workflow (JDK 17, unchanged) ran `./gradlew assembleDebug`
  and succeeded in 1m22s (run 52189491266), uploading the APK artifact.
  No workflow edits were needed.

## Device test — SM-S908E
- **VERIFIED** — `adb install -r app/build/outputs/apk/debug/app-debug.apk`
  succeeded; `adb shell am start -W -n com.freelancer.android/.MainActivity`
  launched the activity.
- **VERIFIED** — GPU/driver string recorded from the device:
  `GPU: Adreno (TM) 730 | driver: Qualcomm Technologies Inc. Adreno Vulkan Driver (Driver Build: 0c393b63cf, I94e2bd5684, 1746191168 Date: 05/02/25 Compiler Version: EV031.36.08.33 Driver Branch:  ) | driverVersion: 0x80267062 | Vulkan 1.1.128 | vendor 0x5143 device 0x7030001`
- **VERIFIED** — Final logcat evidence (tag `FLANDROID`):
  - `Swapchain created: 1080x2316 format=R8G8B8A8_UNORM (37) images=5 presentMode=2`
  - `Presented frame 1 (extent 1080x2316, hue 0.015)`
  - `Presented frame 120 (extent 1080x2316, hue 0.502)`
  - `Presented frame 240 (extent 1080x2316, hue 0.003)`
  - 240 presented frames over ~4 s (~60 fps); no Vulkan/AndroidRuntime
    errors in the captured log.
- **VERIFIED** — Screenshot committed as
  `reports/SESSION-0002-hello-vulkan.png` (in-app overlay shows GPU
  string and frame counter). Two screenshots one second apart had
  different SHA-256 hashes (`vk_a.png` vs `vk_b.png`/committed capture),
  confirming the clear colour changes over time.
- **VERIFIED** — After the test the app was force-stopped; lock-screen
  and stay-awake settings changed for headless testing were restored.

## Observations (not a decision)
- Raw JNI + `SurfaceView` + `ANativeWindow` worked with no SDL3
  dependency; SDL3 was not evaluated here. Final platform-layer choice
  remains out of scope / NOT-STARTED.

## Out of scope / next
- **NOT-STARTED** — Game-data import, asset parsing, engine, gameplay,
  settings, SDL3-vs-JNI decision.
- **IMPLEMENTED-UNVERIFIED** — Swapchain recreation on surface size
  change was exercised once at startup (initial `surfaceChanged` logged
  a recreation); rotation/resume not explicitly tested.
