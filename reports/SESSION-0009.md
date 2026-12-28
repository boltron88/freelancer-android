# Session 0009 — TASK-0009 SAF importer + VFS

Date: 2026-12-28
Task: GitHub Issue #9 / TASK-0009 (SAF game-data importer + case-insensitive VFS).
Scope: one task only; ship viewer default path switched to VFS over the imported
tree; intent-extra dev override kept.

## Result

- **VERIFIED** — `engine/fldata` case-insensitive VFS implemented
  (`include/fldata/vfs.h`, `src/vfs.cpp`) and wired into `fldata`; synthetic host
  test `tests/vfs_test.cpp` passes (CTest 5/5). Covers mixed-case directories and
  files, backslashes, duplicate slashes, `.` segments, traversal/NUL rejection,
  missing-path errors, directory resolution, and exact absolute-path fallback
  for the legacy dev override.
- **VERIFIED** — `app/src/main/cpp/main.cpp` loads the ship model and material
  through `fldata::Vfs::readFile`; no intent extras now resolves virtual paths
  under the imported tree. JNI adds `nativeSetImportRoot` and
  `nativeValidateImport` (spot-parses `DATA/initialworld.ini` and
  `DATA/SHIPS/shiparch.ini` via `fldata::IniDocument`).
- **VERIFIED** — Read-only parsing check on the retail tree with built
  `fldata`: `DATA/initialworld.ini` 73,346 bytes / 56 sections / 0 diagnostics;
  `DATA/SHIPS/shiparch.ini` 105,904 bytes / 472 sections / 0 diagnostics.
  (`EXE/freelancer.ini` 10 sections / 1 existing malformed text line; it is
  existence-checked only, matching the brief's spot-parse targets.)
- **VERIFIED** — `./gradlew assembleDebug` exit 0 (`BUILD SUCCESSFUL in 5m 39s`);
  host CTest 5/5 (`ini_test`, `utf_test`, `geometry_test`, `material_test`,
  `vfs_test`).
- **VERIFIED** — Device path check with the updated debug APK: the needed files
  were seeded read-only-copied to app-private `files/imported` through `run-as`
  (not via SAF), the app was launched with **no intent extras**, and logcat
  showed the ship loaded through the default VFS path:
  `FLANDROID: Ship loaded: bw_fighter.cmp | parts=7 joints=6 | tris=622 draws=15 mats=9 tex=6 | fmt=dxt1 1080x2316`
  and `Loaded 6 joint transforms, 12 library materials, 7 library textures`.
  Seeded files were removed afterward; retail directories were not modified.
- **BLOCKED** — Interactive device verification of the SAF picker, import
  progress/cancel, transactional swap, relaunch-without-reimport, and app
  screenshot evidence could not run because the SM-S908E is locked with a PIN.
  Exact state: `adb shell dumpsys window` →
  `mCurrentFocus=Window{13e459a u0 Bouncer}`, `mShowingDream=false
  mDreamingLockscreen=true`; `uiautomator dump` → `text="Enter PIN"`,
  `text="Your PIN contains at least 4 digits."`. No PIN is available in the
  workspace or environment; I did not attempt to guess or bypass the lock. While
  dozing/locked the app's surface was torn down immediately
  (`FLANDROID: Render thread stopped after 0 presented frames`), so no app
  screenshot could be captured. No screenshot is committed for this session.
- **IMPLEMENTED-UNVERIFIED** — Android SAF flow in
  `app/src/main/java/com/freelancer/android/MainActivity.java`:
  `ACTION_OPEN_DOCUMENT_TREE`, persisted read URI permission, case-insensitive
  required-path check, installer/ISO-folder hint, progress UI (files/bytes),
  cancel button, 1 GiB free-space check with reported free space, recursive
  streaming copy into `files/import-staging`, staged file-count/byte-count
  comparison, native fldata spot-parse validation, atomic same-filesystem
  rename swap (`imported` → `import-old`, `import-staging` → `imported`,
  restore on failure, delete old), and relaunch detection of the imported tree.
  All compiled into the arm64-v8a APK; not exercised on device because of the
  lock-screen blocker above.
- **IMPLEMENTED-UNVERIFIED** — Required files checked: `DATA/initialworld.ini`,
  `DATA/SHIPS/shiparch.ini`, `EXE/freelancer.ini`,
  `DATA/SHIPS/BORDER_WORLD/BW_FIGHTER/bw_fighter.cmp`,
  `DATA/SHIPS/BORDER_WORLD/bw_ships.mat` (case-insensitive). Native validation
  re-checks all five and parses the two INI targets.
- **NOT-STARTED** — Ship picker from `shiparch.ini` entries (brief says
  "ideally"; only the required `bw_fighter` default was done). VFS overlay
  precedence, version/patch/language/mod/FLHDE detection, stable error codes,
  and re-import settings UI are not in this task.

## Blocked device checks (exact)

1. Fresh install → launch → tap `Import folder`: **BLOCKED** (cannot dismiss
   secure keyguard: `Enter PIN`).
2. SAF folder selection, wrong-folder/ISO error dialogs, storage-check dialog:
   **BLOCKED** (same).
3. Import progress/cancel, transactional interruption preserving prior import:
   **BLOCKED** (same).
4. Relaunch without re-import and on-screen ship screenshot: **BLOCKED** (same;
   keyguard keeps the activity from presenting a surface). What would unblock:
   unlock the SM-S908E (enter PIN once) while keeping ADB authorized, then
   rerun steps 1–4 on this build.

## Commit/CI

- **VERIFIED** — Code/docs committed and pushed as `0863da4`
  (`TASK-0009: SAF importer and case-insensitive VFS`); GitHub Actions run
  `52217414810`: `host-tests` passed (CMake build + CTest 5/5) and `build`
  passed (debug APK + artifact upload).
