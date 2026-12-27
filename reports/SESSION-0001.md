# SESSION-0001 — TASK-0001 environment inventory

Date: 2026-12-28
**VERIFIED** — Scope executed: TASK-0001 only. No toolchains installed, no engine code, no scaffolding, no architecture decision.

## 1. Device and Termux facts

- **VERIFIED** — Android 16 (SDK 36) on Samsung SM-S908E; build fingerprint `samsung/b0qxxx/b0q:16/BP2A.250605.031.A3/S908EXXSEGZK5:user/release-keys`.
- **VERIFIED** — Termux app version `0.119.0-beta.3` (GitHub release, app versionCode 1022, package `com.termux`); `termux-tools` version `1.45.0`.
- **VERIFIED** — CPU architecture from `uname -m`: `aarch64`; kernel `Linux localhost 5.10.236-android12-9-31998796-abS908EXXSEGZK5 #1 SMP PREEMPT Fri Nov 20 03:30:44 UTC 2026 aarch64 Android`; supported ABIs `arm64-v8a,armeabi-v7a,armeabi`.
- **VERIFIED** — Free storage at capture (`df -h /storage/emulated/0`): `66G` available of `223G` (`71%` used).
- **VERIFIED** — RAM at capture (`free -h`): `10Gi` total, `3.5Gi` available; swap `11Gi` total, `6.7Gi` free. Exact `/proc/meminfo`: `MemTotal: 11473792 kB`.

Trimmed exact command output (selected lines; ellipses mark omitted output):

```text
$ getprop ro.build.version.release; getprop ro.build.version.sdk; getprop ro.product.model; getprop ro.build.fingerprint; echo "TERMUX_VERSION=${TERMUX_VERSION:-}"
16
36
SM-S908E
samsung/b0qxxx/b0q:16/BP2A.250605.031.A3/S908EXXSEGZK5:user/release-keys
TERMUX_VERSION=0.119.0-beta.3

$ termux-info
...
TERMUX_APP__APP_VERSION_NAME=0.119.0-beta.3
TERMUX_APP__PACKAGE_NAME=com.termux
...
termux-tools version:
1.45.0
Android version:
16
Kernel build information:
Linux localhost 5.10.236-android12-9-31998796-abS908EXXSEGZK5 #1 SMP PREEMPT Fri Nov 20 03:30:44 UTC 2026 aarch64 Android
Device manufacturer:
samsung
Device model:
SM-S908E
Supported ABIs:
SUPPORTED_ABIS: arm64-v8a,armeabi-v7a,armeabi
...

$ uname -m; uname -a
aarch64
Linux localhost 5.10.236-android12-9-31998796-abS908EXXSEGZK5 #1 SMP PREEMPT Fri Nov 20 03:30:44 UTC 2026 aarch64 Android

$ df -h /storage/emulated/0
Filesystem      Size Used Avail Use% Mounted on
/dev/block/dm-58 223G 157G   66G  71% /storage/emulated/0/Android/obb
/dev/fuse        223G 157G   66G  71% /storage/emulated

$ free -h
               total        used        free      shared  buff/cache   available
Mem:            10Gi       7.4Gi       1.1Gi        37Mi       3.0Gi       3.5Gi
Swap:           11Gi       5.3Gi       6.7Gi
```

## 2. Installed tools

All requested tools are present (**VERIFIED**):

| Tool | Version | Path |
|---|---|---|
| git | 2.98.0 | `/data/data/com.termux/files/usr/bin/git` |
| clang / clang++ | 21.1.8 (target `aarch64-unknown-linux-android24`) | `/data/data/com.termux/files/usr/bin/clang` |
| cmake | 4.5.2 | `/data/data/com.termux/files/usr/bin/cmake` |
| ninja | 1.13.2 | `/data/data/com.termux/files/usr/bin/ninja` |
| java / javac | OpenJDK 21.0.13.1 (2026-11-17) | `/data/data/com.termux/files/usr/lib/jvm/java-21-openjdk/bin/java` |
| gradle | 9.9.4 | `/data/data/com.termux/files/usr/bin/gradle` |
| python3 | 3.14.11 | `/data/data/com.termux/files/usr/bin/python3` |
| opencode | v2.6.7 | `/data/data/com.termux/files/usr/bin/opencode` |

Additional relevant tools/environment (**VERIFIED**):

- **VERIFIED** — Android SDK at `~/android-sdk` (`ANDROID_HOME` and `ANDROID_SDK_ROOT` both set to it); NDKs installed: `26.1.10909125` and `29.0.14206865` (`ANDROID_NDK_HOME=~/android-sdk/ndk/29.0.14206865`).
- **VERIFIED** — SDK build-tools installed: `34.0.0`, `34.0.4`, `35.0.0`, `35.0.2`, `36.0.0`, `37.0.0`; platforms: `android-33`, `android-34`, `android-35`, `android-36`, `android-37.2`.
- **VERIFIED** — `aapt2` `2.20-android-16.0.0_r4`, `apksigner` `0.9`, `adb` `1.0.41` present; `adb devices` lists `127.0.0.1:5599 device`.
- **VERIFIED** — `gh` `2.108.0` installed and authenticated with `repo` and `workflow` scopes (token redacted).
- **VERIFIED** — `zipalign` and `zip` are ABSENT (`command -v` returned nothing / `zip: command not found`).
- **VERIFIED** — GitHub Actions: `.github/workflows/build.yml` runs on `ubuntu-latest` and skips the Android build when `gradlew` is absent. `gh run list --limit 3` showed one run: `completed success Add starter pack Build APK main push 52181442047 11s 2026-12-27T22:30:12Z`; that run did not build an APK because the repo has no `gradlew` yet.

Selected exact version lines (trimmed from `--version` outputs):

```text
git version 2.98.0
clang version 21.1.8
Target: aarch64-unknown-linux-android24
cmake version 4.5.2
1.13.2
openjdk version "21.0.13.1" 2026-11-17
Gradle 9.9.4
Python 3.14.11
opencode v2.6.7
gh version 2.108.0
Android Debug Bridge version 1.0.41
```

## 3. Free models shown by OpenCode

- **VERIFIED** — `opencode models` returned 36 entries (the CLI model-registry listing for this OpenCode install):

```text
local/qwen3-1.7b
ofm/~recursive/flint-latest:free
ofm/big-pickle
ofm/combo:recommended-free
ofm/deepseek-v4.1-flash-free
ofm/flint-v1.1-free
ofm/hy4-flash-free
ofm/iceman-free
ofm/jev-1.13-free
ofm/kilo-auto/free
ofm/liquid/lfm-3-1.7b:free
ofm/mimo-v2.6-flash-free
ofm/muse-ember-1.1-free
ofm/nemotron-3.5-lightning-free
ofm/nemotron-3.5-super-vl-free
ofm/nvidia/nemotron-3-nano-omni-30b-a3b-reasoning:free
ofm/nvidia/nemotron-3-ultra-550b-a55b:free
ofm/nvidia/nemotron-3.5-lightning:free
ofm/nvidia/nemotron-3.5-super-vl:free
ofm/openrouter/free
ofm/particle-ai/particle-1:free
ofm/prime-intellect/intellect-4:free
ofm/recursive/flint-v1.1:free
ofm/reflection/beam-contributor
ofm/scaledown/toolcall:free
ofm/stealth/glyph-cluster
ofm/upstage/solar-mini-4-5-free
opencode/big-pickle
opencode/deepseek-v4.1-flash-free
opencode/flint-v1.1-free
opencode/hy4-flash-free
opencode/iceman-free
opencode/mimo-v2.6-flash-free
opencode/muse-ember-1.1-free
opencode/nemotron-3.5-lightning-free
opencode/nemotron-3.5-super-vl-free
```

- **VERIFIED** — No data-use, training, retention, or privacy terms were shown in that output.
- **VERIFIED** — Configured per-model entries expose only `modelID`, `name`, `capabilities`, and `limit`; no per-model data-term field is present.
- **VERIFIED** — TASK-0001 did not connect any paid provider; no paid-provider command or endpoint was called.

## 4. Read-only retail inventory

Source roots (from `AGENTS.md`):

- **VERIFIED** — Path A (installed): `/storage/emulated/0/Download/Program Files (x86)/Microsoft Games/Freelancer`
- **VERIFIED** — Path B (ISO): `/storage/emulated/0/Download/1DMP/Compressed/Freelancer_Win_EN_ISO/Freelancer (USA)`

- **VERIFIED** — Both roots exist and are readable. Inventory used Python `os.walk` / `os.lstat` only; both contain `0` symlinks, and nothing in either directory was modified.
- **VERIFIED** — Path A totals: **8,432 regular files**, 448 directories, **917,013,040 bytes (0.854 GiB)**.
- **VERIFIED** — Path B totals: **50 regular files**, 9 directories, **608,539,868 bytes (0.567 GiB)**.

Trimmed script output:

```text
installed totals: files=8432 dirs=448 symlinks=0 bytes=917013040 (0.854 GiB)
iso totals: files=50 dirs=9 symlinks=0 bytes=608539868 (0.567 GiB)
```

### 4.1 Path A top-level structure (**VERIFIED**)

| Entry | Type | Recursive files | Bytes |
|---|---|---:|---:|
| DATA | dir | 8,369 | 887,999,058 |
| DLLS | dir | 1 | 1,307,136 |
| EBUEula.dll | file | 1 | 73,779 |
| EBUSetup.sem | file | 1 | 0 |
| EULA.RTF | file | 1 | 1,102,580 |
| EXE | dir | 53 | 15,294,386 |
| Readme.rtf | file | 1 | 173,733 |
| SETUPENU.DLL | file | 1 | 6,135,808 |
| UNINSTAL.EXE | file | 1 | 2,392,160 |
| drvmgt.dll | file | 1 | 40,960 |
| msxml3.msi | file | 1 | 808,960 |
| rds1enu.msi | file | 1 | 1,684,480 |

Notable paths observed (**VERIFIED**): `EXE/Freelancer.exe` (2,220,544 bytes), `DATA/initialworld.ini` (73,346 bytes), `DATA/UNIVERSE/`, and DATA subdirectories `AI`, `AUDIO`, `BASES`, `CHARACTERS`, `COCKPITS`, `EQUIPMENT`, `FONTS`, `FX`, `INTERFACE`, `MISSIONS`, `MOVIES`, `RANDOMMISSIONS`, `SCREENS`, `SCRIPTS`, `SHIPS`, `SOLAR`, `UNIVERSE`.

Path A file counts by extension (34 distinct extensions, **VERIFIED**):

| Extension | Files | Extension | Files |
|---|---:|---|---:|
| `.wav` | 1,700 | `.thn` | 1,506 |
| `.3db` | 1,341 | `.ini` | 1,255 |
| `.sur` | 798 | `.ale` | 596 |
| `.cmp` | 511 | `.dfm` | 204 |
| `.utf` | 109 | `.mat` | 107 |
| `.txm` | 104 | `.sph` | 86 |
| `.dll` | 42 | `.bmp` | 24 |
| `.anm` | 11 | `.page` | 8 |
| `.exe` | 4 | `.tga` | 3 |
| `.wmv` | 3 | `.doc` | 2 |
| `.fl` | 2 | `.hta` | 2 |
| `.msi` | 2 | `.rtf` | 2 |
| `.016` | 1 | `.256` | 1 |
| `.db` | 1 | `.log` | 1 |
| `.mat~tmp1` | 1 | `.pte` | 1 |
| `.sem` | 1 | `.ttf` | 1 |
| `.txt` | 1 | `.vms` | 1 |

Largest extensions by bytes (**VERIFIED**): `.cmp` 256,441,084 bytes / 511 files; `.utf` 121,286,420 / 109; `.wav` 113,331,342 / 1,700; `.anm` 101,141,632 / 11; `.dfm` 81,400,552 / 204.

### 4.2 Path B top-level structure (**VERIFIED**)

| Entry | Type | Recursive files | Bytes |
|---|---|---:|---:|
| 00000000.016 | file | 1 | 29,192 |
| 00000000.256 | file | 1 | 308,280 |
| 00000001.TMP | file | 1 | 2,048 |
| AUTORUN.INF | file | 1 | 183 |
| CAB1.CAB | file | 1 | 40,432,053 |
| CAB2.CAB | file | 1 | 417,181,802 |
| DIRECTX | dir | 10 | 36,085,038 |
| DRVMGT.DLL | file | 1 | 40,960 |
| EBUEULA.DLL | file | 1 | 73,779 |
| EULA.RTF | file | 1 | 1,102,580 |
| EXTRAS | dir | 14 | 73,078,554 |
| FL.ICO | file | 1 | 25,214 |
| FONTS | dir | 3 | 23,390,864 |
| GAME | dir | 1 | 3,005,956 |
| PIDGEN.DLL | file | 1 | 16,384 |
| README.RTF | file | 1 | 173,733 |
| REDIST | dir | 8 | 11,189,712 |
| SECDRV.SYS | file | 1 | 11,376 |
| SETUP.EXE | file | 1 | 2,392,160 |

Notable paths observed (**VERIFIED**): `GAME/EXE/FREELA_1.EXE` (3,005,956 bytes), `EXTRAS/MANUAL/*.PDF`, `DIRECTX/*.CAB`, `REDIST/`.

Path B file counts by extension (15 distinct extensions, **VERIFIED**):

| Extension | Files | Extension | Files |
|---|---:|---|---:|
| `.exe` | 10 | `.pdf` | 10 |
| `.cab` | 8 | `.dll` | 5 |
| `.msi` | 3 | `.ttf` | 3 |
| `.inf` | 2 | `.rtf` | 2 |
| `.016` | 1 | `.256` | 1 |
| `.bmp` | 1 | `.htm` | 1 |
| `.ico` | 1 | `.sys` | 1 |
| `.tmp` | 1 | | |

### 4.3 Completeness assessment

- **VERIFIED** — Path A (installed directory) looks more complete as a usable game tree: it contains the `DATA` tree (8,369 files, 887,999,058 bytes), 17 `DATA` subdirectories, `DATA/initialworld.ini`, `DATA/UNIVERSE/`, and `EXE/Freelancer.exe` (2,220,544 bytes).
- **VERIFIED** — Path B (ISO directory) is installer/source media, not an installed data tree: `CAB1.CAB` + `CAB2.CAB` plus 6 DirectX/REDIST CABs account for 8 `.cab` files / 490,070,349 bytes; it has installer `SETUP.EXE`, manuals, fonts, and extras, but no `DATA` directory.
- **VERIFIED** — Neither path was deleted, renamed, overwritten, moved, committed, or uploaded during this task.

## 5. Acceptance checks and blockers

- **VERIFIED** — `reports/SESSION-0001.md` written with real outputs.
- **VERIFIED** — `memory/STATUS.md` updated with labelled state.
- **VERIFIED** — `git status --short` before commit showed no game files, only the report/status/task files changed.
- **BLOCKED** — None encountered during TASK-0001; no blocking errors occurred.
- **NOT-STARTED** — Installing toolchains, writing engine code, building an APK, and the TASK-0002 architecture decision (out of scope for this task).
