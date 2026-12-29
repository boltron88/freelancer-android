# SESSION-0021 — TASK-0021 MP3 audio (GitHub Issue #21)

Date: 2026-12-29
Repository: `boltron88/freelancer-android`
Device: SM-S908E (arm64-v8a, Android, Adreno 730)

## Outcome

- **VERIFIED** — Compressed MPEG Layer III WAV audio (retail format tag `0x0055`) now decodes and plays on device: flight music (`music_li_space`), space ambience (`zone_field_debris`), spindle engine loop (`engine_li_fighter_loop`), throttle-driven engine pitch/gain, and docked base music (`music_bar_generic03` at Manhattan `Li01_08_base`).
- **VERIFIED** — Decoder licence recorded in `THIRD_PARTY.md` before vendoring: `lieff/minimp3` commit `928adbca79502dbeb4cd6dc8194c31c36228e221`, CC0 1.0 Universal, unmodified `third_party/minimp3/minimp3.h` + `LICENSE`.
- **VERIFIED** — Host CTest 14/14 passed, including the updated `audio_test` (synthetic MP3-in-WAV fixture, malformed MP3 rejection, stream ring-buffer pause/mute, loop gain/pitch/stop). Retail read-only scan: 1,700 WAVs = 1,620 MP3 tag `0x0055` + 80 PCM; 1,620/1,620 MP3 header probes and first-frame decodes succeeded (0 failures).
- **VERIFIED** — Debug APK built and installed on SM-S908E. Previous APK size from Actions artifact run `52417302017`: 3,326,632 bytes; new APK: 3,950,797 bytes (+624,165 bytes / +18.8%, debug build, includes minimp3 decoder).
- **VERIFIED** — `./gradlew :app:assembleDebug` `BUILD SUCCESSFUL`; device logs in `reports/evidence/SESSION-0021_*_logcat.txt`; screenshots `reports/evidence/SESSION-0021_flight_audio.png` and `reports/evidence/SESSION-0021_docked_base.png`.
- **IMPLEMENTED-UNVERIFIED** — System/base resolution is data-driven (system INI `[Music] space`, zone `music` ambience from `ambience_sounds.ini`/`gf_sounds.ini`, base INI `start_room` -> room INI `[Room_Sound] music` from `music.ini` with fallback to the first room carrying music when the start room has none). Only Li01 flight + Manhattan dock were exercised on device; other systems/bases are not device-tested.
- **NOT-STARTED** (out of this task's scope) — dialogue/comms triggers, 3D positional audio rolloff, audio focus ducking, music crossfade (base/flight switches are a hard cut), docking room ambience playback, and other-system live verification.

## Implementation

### Licence gate
- **VERIFIED** — Added the `lieff/minimp3` row to `THIRD_PARTY.md` (source, CC0 1.0, vendored commit, unmodified header). Only then vendored `third_party/minimp3/minimp3.h` and `third_party/minimp3/LICENSE`.

### Decoder (`engine/fldata/src/mp3_decoder.cpp`, `mp3_internal.h`)
- **VERIFIED** — Row decode into 16-bit PCM via `minimp3.h` (`MINIMP3_IMPLEMENTATION` + `MINIMP3_ONLY_MP3` in `mp3_decoder.cpp`). No new third-party dependencies beyond the vendored header.
- **VERIFIED** — `probeMp3Wav()` validates the RIFF/WAVE `fmt ` tag `0x0055` and checks the first MPEG frame; `decodeMp3WavPcm()` decodes a whole WAV for short SFX clips; `Mp3WavStream` decodes in 1,152-frame MPEG frames on demand and resamples to the mixer rate (48 kHz stereo float32). Malformed/garbage compressed data returns a diagnostic error, no crash.
- **VERIFIED** — `Mixer::loadClip` now accepts MP3-in-WAV and resamples decoded PCM; `audio_test` covers synthetic fixture decode (440 Hz sine peak > 0.2), malformed 0x0055 rejection, and stream decode.

### Mixer streaming, loops and scene wiring
- **VERIFIED** — `fldata::audio::Mixer` gained persistent named loops (`playLoop` / `setLoopParams` / `stopLoop`, linear interpolation pitch, engine bus) and two bounded ring-buffer stream buses (`Music`, `Ambience`; 96,000 stereo float frames = 768,000 bytes / ~0.73 MiB each, 2 s at 48 kHz). Paused streams consume nothing; muted streams drain silently; `clearStream` resets the ring.
- **VERIFIED** — Memory strategy: long music/ambience are streamed in 2-second bounded rings by a per-track decode thread (compressed file bytes in memory, e.g. `music_li_space.wav` 1,188,392 B, `zone_field_debris.wav` 790,025 B; largest retail WAV 2,045,539 B); engine loop is a preloaded PCM clip (`engine_li_fighter_loop`: 486,504 float samples ≈ 1.86 MiB). Fixed ring cost 1.46 MiB for both buses; typical Li01 flight ≈ 3.3 MiB streamed payload + stereo ring/decoder working buffers, well under the ~200 MB scene PSS.
- **VERIFIED** — `app/src/main/cpp/audio_android.cpp` loads `DATA/AUDIO/music.ini` and `DATA/AUDIO/ambience_sounds.ini` + `DATA/AUDIO/gf_sounds.ini` as separate config maps, resolves scene music/ambience from retail INIs via `fldata::Vfs` + `fldata::IniDocument`, runs the two decode threads, applies config attenuation gains (player master volume/mute/pause still multiply in `Mixer`), and logs track name/source rate/channels/queued gain/plugin.
- **VERIFIED** — `main.cpp` calls `AndroidAudio::updateScene(docked, base, systemNick, throttle)` on the scene sync path; flight resolves system music + zone ambience + `engine_li_fighter_loop` loop with gain 0.05..0.20 and pitch 0.75..1.40 proportional to throttle; docked stops the engine loop and plays base room music (Manhattan `Li01_08_base` start room `Deck` has no `Room_Sound.music`, so fallback selects `Bar` -> `music_bar_generic03`; `Li01_01_base` start `Cityscape` resolves `music_manhattan`).
- **VERIFIED** — `audio: status` logcat poll now includes `music=`, `musicQueued`, `musicFrames`, `musicErrors`, `ambience=`, `ambienceQueued`, `ambienceFrames`, `ambienceErrors`, `loops`, `engineGain`, `enginePitch`, `peak`, `scene`.

## Host verification

- **VERIFIED** — `cmake -S engine/fldata -B <tmp>/fldata-build -DCMAKE_BUILD_TYPE=Debug && cmake --build <tmp>/fldata-build -j4 && ctest --test-dir <tmp>/fldata-build --output-on-failure`: **14/14 passed**.
- **VERIFIED** — Synthetic fixture committed at `engine/fldata/tests/fixtures/sine440_0.5s_mp3.wav` (4,702 bytes, generated by `engine/fldata/tests/tools/make_mp3_fixture.sh` with ffmpeg sine + libmp3lame; no retail data).
- **VERIFIED** — Retail read-only scan command (scratch tool, not committed; read-only over `/storage/.../Freelancer/DATA/AUDIO`): `wavTotal=1700 tagMp3=1620 tagPcm=80 tagOther=0 tagBad=0; mp3ProbeOk=1620 mp3ProbeFail=0; firstFramesOk=1620 firstFramesFail=0; totalBytes=113331342 maxBytes=2045539`.

## Device verification (final APK)

Commands/setup: `adb install -r app/build/outputs/apk/debug/app-debug.apk`; flight state loaded from the existing Li01 save (`system=Li01`, free flight spawn near Manhattan) except the docked scenario used a valid checksummed save with `station=Li01_08_base` and `docked=1` (serialized by `fldata::trade::serializeSave`, no retail files changed). Game force-stopped after tests.

### Flight scene (fresh launch, throttle swipe active)
- **VERIFIED** — Logcat (`reports/evidence/SESSION-0021_flight_logcat.txt`):
  - `audio: scene flight system=Li01 base= music=music_li_space ambience=zone_field_debris`
  - `audio: music track=music_li_space file=DATA/audio/music/music_li_space.wav bytes=1188392 srcRate=22050 channels=2 queuedGain=0.50 plugin=minimp3`
  - `audio: ambience track=zone_field_debris file=DATA/audio/sounds/ambiences/zone_field_debris.wav bytes=790025 srcRate=22050 channels=2 queuedGain=0.71 plugin=minimp3`
  - `audio: clip engine_li_fighter_loop loaded DATA/audio/sounds/engines/engine_li_fighter_loop.wav (48000 Hz, 2 ch, 32 bit, 486504 samples)`
  - Status with throttle swipe held: `music=music_li_space musicQueued=96000 musicFrames=2494464 musicErrors=0 ambience=zone_field_debris ambienceQueued=95520 ambienceFrames=2494464 ambienceErrors=0 engineGain=0.20 enginePitch=1.40 peak=0.201 loops=1`.
  - Baseline idle status earlier in the same session: `engineGain=0.05 enginePitch=0.75`, frames advancing, stream=`state=4` STARTED, `errors=0`; zero dropped events.
- **VERIFIED** — Screenshot `reports/evidence/SESSION-0021_flight_audio.png` (2316x1080) shows the Li01 flight HUD/audio controls active.
- **VERIFIED** — Pause/resume: HOME paused the render/audio loop (live logcat status timestamp/frames stayed frozen at `14:09:33` across a 12 s background wait); returning to Activity recreated audio cleanly and the post-resume status logged `peak=0.103`, `musicFrames=573440`, `musicErrors=0`, `ambienceErrors=0` (`reports/evidence/SESSION-0021_pause_resume_logcat.txt`). Host test additionally verifies `setPaused` freezes stream consumption and mute outputs zero peak.

### Docked base scene
- **VERIFIED** — Logcat (`reports/evidence/SESSION-0021_docked_logcat.txt`):
  - `audio: scene docked system=Li01 base=Li01_08_base music=music_bar_generic03 ambience=`
  - `audio: music track=music_bar_generic03 file=DATA/audio/music/music_bar_generic03.wav bytes=557013 srcRate=22050 channels=2 queuedGain=0.18 plugin=minimp3`
  - `audio: status ... loops=0 ... peak=0.022 music=music_bar_generic03 musicQueued=96000 musicFrames=577536 musicErrors=0 ambience=- ambienceQueued=0 ... engineGain=0.00 enginePitch=1.00 scene=1:Li01:Li01_08_base`
- **VERIFIED** — Screenshot `reports/evidence/SESSION-0021_docked_base.png` (2316x1080) shows the Manhattan docked base screen with base music active and engine loop stopped.
- **VERIFIED** — The implementation resolves `Li01_01_base` start room `Cityscape` to `music_manhattan` from the same `Room_Sound.music` path (config + INI dump read-only check); device run on that base is not separately captured.

## Risks / notes

- **IMPLEMENTED-UNVERIFIED** — `Mp3WavStream` uses a per-track thread that decodes compressed WAV bytes held in app heap; the music switch is a hard cut (track stop/join then new thread). No audio underruns observed in Li01 (queues stayed 95–96k frames, errors=0), but long-session/many-system stress was not run.
- **IMPLEMENTED-UNVERIFIED** — Docked playback plays base room music only (no base ambience; task requested space ambience). The room fallback picks the first room with `Room_Sound.music` when the start room has none (retail Manhattan Deck case); if a mod expects silence, this fallback would play another room's music.
- **NOT-STARTED** — Dialogue/comms MP3 playback, 3D rolloff, audio focus ducking, and other-system device verification remain future tasks.

## GitHub Actions

- **VERIFIED** — Run `52423127198` on commit `361484d`: `host-tests` job passed in 18s (CMake configure/build/CTest), `build` job passed in 1m9s (debug APK + artifact upload). Overall conclusion `success`.
