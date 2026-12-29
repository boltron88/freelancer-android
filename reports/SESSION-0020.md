# SESSION-0020 — TASK-0020 native audio (GitHub Issue #20)

Date: 2026-12-29

## Summary
- **VERIFIED** — PCM WAV decoder in `fldata::audio` handles 8/16-bit (plus 24/32-bit) mono/stereo PCM with bounds checks and malformed diagnostics; 8 synthetic/malformed tests pass.
- **VERIFIED** — Native AAudio output opens and runs at 48 kHz stereo float on SM-S908E (`AAudio stream open rate=48000 channels=2 format=2 state=2`; started `state=3`, playing `state=4`), pulling from the fldata mixer callback.
- **VERIFIED** — Retail sound configs parsed through BINI reader: `interface_sounds.ini` 60 entries, `engine_sounds.ini` 124 entries, `sounds.ini` 206 entries (390 total); 8 configured PCM clips plus direct UI click loaded, MP3-in-WAV entries rejected with one diagnostic each.
- **VERIFIED** — Events wired and audible: player weapon fire (`fire_laser1`), NPC weapon fire (`fire_laser2`, positional attenuation/pan via listener pos/right), dock/undock (`ui_open_tcd`/`ui_dump_tcd`), mission completion (`ui_gain_level`), UI buttons (`2pop01.wav`). Device logcat showed `playedEvents>0`, `active=1`, `peak=0.1–0.24`, `missingEvents=0`, `dropped=0`, `state=4`.
- **VERIFIED** — Mute toggle and VOL-/VOL+ UI controls present; state persisted in save format v3 (`audio_volume`, `audio_muted`), survived force-stop/relaunch (SOUND OFF / VOL 70% restored), and was restored to SOUND ON / VOL 80%.
- **VERIFIED** — Lifecycle: `onPause` pauses audio (`state=5`/destroy), `onResume` restarts stream on new surface; no crash on HOME -> resume.
- **VERIFIED** — Host CTest 14/14 passed (new `audio_test`, updated `trade_test` v3 round-trip); debug APK arm64-v8a built, installed and exercised on device.
- **DEFERRED (honest)** — Engine loop, ambient and music beds are NOT implemented: retail `engine_sounds.ini` has no non-silent PCM loop (its PCM entry maps to `null.wav`), and retail music/ambience/engine WAVs are MPEG-1 Layer III compressed WAV (`WAVE_FORMAT_MPEGLAYER3`, tag `0x0055`), which the PCM-only decoder reports as unsupported. Adding an MP3 decoder dependency is out of scope for this task.
- **NOT-STARTED** — Retained compressed-audio decoding, 3D rolloff curves beyond linear distance attenuation, per-category volume sliders, dialogue/comms playback, audio focus ducking.

## Implementation
- `engine/fldata/include/fldata/audio.h`, `engine/fldata/src/audio.cpp`
  - `decodeWav`: RIFF/WAVE chunk walker with overflow/length checks; PCM 8-bit unsigned and 16/24/32-bit signed; 1/2 channels; rejects truncated headers/chunks, missing fmt/data, bad format tags (including MP3 `0x0055`), invalid sample rate/channel count/block alignment, unaligned data, and empty/oversized data with explicit error strings.
  - `SoundConfig`: parses BINI/INI `[Sound]` sections (`nickname`, `file`, `attenuation`, `range`) from retail configs.
  - `Mixer`: resamples decoded clips to 48 kHz stereo float, preloads/runs up to 16 one-shot voices, distance attenuation + right-vector stereo pan from listener, master volume, mute, pause; muted/paused rendering outputs silence while still advancing one-shot cursors (prevents voice overflow and stale bursts); diagnostics stats (`playedEvents`, missing, dropped, active, peak).
- `engine/fldata/tests/audio_test.cpp`
  - Synthetic 8-bit/16-bit mono/stereo decode, malformed/truncated/unsupported cases, config parse/lookup, mixer render/positional pan/volume/mute/pause, voice cap drop accounting.
- `engine/fldata/include/fldata/trade.h`, `engine/fldata/src/trade.cpp`, `engine/fldata/tests/trade_test.cpp`
  - Save format v3 adds `audio_volume` (validated 0..1) and `audio_muted` (0/1); v1/v2 saves still migrate with defaults. `trade_test` covers v3 round-trip.
- `app/src/main/cpp/audio_android.h`, `app/src/main/cpp/audio_android.cpp`
  - AAudio output callback + error callback, 48 kHz stereo float, low-latency request with fallback; lazy config-driven clip loading via Vfs (`DATA/` root); `play`, `setListener`, `setPaused`, `setMuted`, `setVolume`, `logStatus`, `shutdown`; logcat tag `FLAUDIO`.
  - Wired event nicknames: `fire_laser1`, `fire_laser2`, `ui_gain_level`, `ui_use_shield_battery_success` (`ui_open_tcd.wav`), `ui_use_nanobots_success` (`ui_dump_tcd.wav`), direct `ui_click` (`2pop01.wav`); preload sanity also exercises `ui_effects_test`/`tl_ring_whoosh` PCM and logs `hud_button_select`/`engine_playership` via config (MP3 skip diagnostic / null.wav silence).
- `app/src/main/cpp/main.cpp`
  - Initializes audio after scene/save load with persisted volume/mute; updates listener each fixed step; maps NPC events (`player fire`, `npc fire <name>` positional); dock transitions and `completeMissionLocked` trigger sounds; 10 s audio status log; shutdown on render thread cleanup; JNI audio getters/setters pause/resume/UI click.
- `app/src/main/java/com/freelancer/android/MainActivity.java`
  - In-flight audio row: `SOUND ON/OFF`, `VOL-`, `VOL+ N%`; UI clicks/TARGET/DOCK/LAUNCH play UI click; state reads/writes through native save; `onPause` pauses audio, `onResume` resumes.
- `app/src/main/cpp/CMakeLists.txt`: builds `audio_android.cpp`, links `aaudio`.

## Retail format audit (read-only, no assets copied)
- **VERIFIED** — Header scan of 1,700 `.wav` files under retail `DATA/AUDIO`:
  - 1,408 MPEG Layer III tag `0x0055`, 1 ch, 22,050 Hz
  - 168 MPEG Layer III tag `0x0055`, 2 ch, 22,050 Hz
  - 44 MPEG Layer III tag `0x0055`, 1 ch, 11,025 Hz
  - 79 PCM tag `0x0001`, 16-bit, 1 ch, 22,050 Hz
  - 1 PCM tag `0x0001`, 8-bit, 1 ch, 8,000 Hz (`null.wav`)
- **VERIFIED** — All 79 PCM16 files are weapon/UI/effect sounds (e.g. `fire_laser1.wav`, `ui_gain_level.wav`, `ui_open_tcd.wav`, `ui_dump_tcd.wav`, `2pop01.wav`); music/ambience/engine files are MP3-in-WAV and are skipped with explicit diagnostics.

## Host verification
- **VERIFIED** — `cmake -S engine/fldata -B build-host -DCMAKE_BUILD_TYPE=Debug && cmake --build build-host && ctest --test-dir build-host --output-on-failure`: 14/14 passed (includes new `audio_test`).
- **VERIFIED** — `./gradlew :app:assembleDebug --console=plain`: debug APK built successfully.

## Device verification (SM-S908E)
- **VERIFIED** — Install/launch logs: AAudio stream open/start, 390 config entries, preloaded 8 config clips + direct `ui_click` = 9 clips; MP3 diagnostic logged once for `hud_button_select` (`WAV: unsupported format 0x0055 (MPEG Layer III)`).
- **VERIFIED** — Screenshot `reports/evidence/SESSION-0020_space_audio_controls.png` shows flight action bar with `SOUND ON`, `VOL-`, `VOL+ 80%`.
- **VERIFIED** — Mute/volume taps: tapping `SOUND ON` -> `SOUND OFF` and `VOL-` -> `VOL 70%`; screenshots `reports/evidence/SESSION-0020_audio_muted_70.png`; save file showed `version=3`, `audio_volume=0.7...`, `audio_muted=1`; force-stop/relaunch restored `SOUND OFF` / `VOL 70%`.
- **VERIFIED** — Restored to unmuted 80% (`audio_volume=0.800000012`, `audio_muted=0`) and relaunch confirmed `SOUND ON` / `VOL+ 80%`.
- **VERIFIED** — Active output: logcat status lines showed `state=4 active=1 peak=0.101–0.263 playedEvents>0 missingEvents=0 dropped=0` during flight including fire inputs.
- **VERIFIED** — Lifecycle HOME -> resume: logcat showed paused (`state=5`/shutdown) then re-init and stream restart; no crash. Game force-stopped after testing.
- **NOT-RE-RUN** — Full manual smoke of unrelated docking/trade/jump flows on device (host regression suites passed; audio events were triggered via flight UI/dock state and mission path on device).

## Acceptance checklist
- [x] Native AAudio PCM WAV playback works on SM-S908E — **VERIFIED** (stream open/start/state=4, active voices/peak, screenshots + logs).
- [x] WAV decode tests synthetic + malformed — **VERIFIED** (`audio_test`, 14/14 CTest).
- [x] Sound configs parsed from retail tree — **VERIFIED** (interface 60 + engine 124 + sounds 206 = 390 entries).
- [x] Events wired (weapon fire, docking/UI, mission) with positional volume — **VERIFIED** (device logs + code); engine loop/music **DEFERRED** honestly (MP3-in-WAV, no PCM loop).
- [x] Mute/volume persisted — **VERIFIED** (save v3 round-trip + device relaunch).
- [x] Lifecycle pause/resume — **VERIFIED** (HOME/resume logcat).
- [x] No retail assets or unlock codes committed — **VERIFIED** (`git diff --stat` source/tests/docs/screenshots only).

## GitHub Actions
- **VERIFIED** — Run `52417302017` on commit `668e5a0` (TASK-0020 native audio): `host-tests` passed (CTest 14/14 including `audio_test` + `trade_test`) and `build` passed (debug APK + artifact upload), conclusion `success`.
