# SESSION-0004 — TASK-0004 BINI binary INI decoder

Date: 2026-12-28
Executor: OpenCode in Termux on SM-S908E (free model only)
Task: GitHub issue #4 (TASK-0004: BINI binary INI decoder, Milestone 2)
Result: **VERIFIED** — BINI decoding into `fldata::IniDocument`, synthetic
tests (including malformed inputs), all 1,255 retail `.ini` validation
counts, and arm64-v8a APK build complete.

## Format sources (licence gate)

Recorded in `THIRD_PARTY.md` before implementation; no third-party code
was copied.

- **VERIFIED** — `skeeto/binitools` README (Unlicense / public domain):
  BINI header, section/property/value layout, dictionary layout.
- **VERIFIED** — `treewyrm/freelancer` `docs/modules/INI.md` (MIT,
  Copyright 2026-present Yuriy Alexeev): BINI v1 form, 5-byte value
  records, bool payload byte-0 semantics, uint16/uint32 offset sizes,
  dictionary rules.

## Delivered

- **VERIFIED** — `engine/fldata/include/fldata/ini.h`:
  - Added `IniValueType` (`Boolean`, `Integer`, `Float`, `String`) and
    `IniValue` (typed `boolean` / `integer` / `number` / `text` fields).
  - `IniEntry` keeps existing `key` / `value` / `line` fields and adds
    `values` for typed BINI values; text INI entries leave `values` empty.
  - `IniDocument::parse` now dispatches BINI magic to the binary decoder;
    text INI path unchanged.
- **VERIFIED** — `engine/fldata/src/ini.cpp`:
  - BINI v1 header validation (`BINI`, version 1, names offset in range).
  - Sections/properties in order, duplicate sections and keys preserved.
  - Values decoded as bool (payload byte 0 nonzero), int32, float32,
    string (NUL-terminated dictionary lookup); multi-value properties
    keep all typed values and expose a comma-joined `value` string for
    existing accessors.
  - Bounds-checked reading of section headers, property headers, value
    records, dictionary offsets and NUL terminators; malformed or
    truncated input produces `IniDiagnostic` entries and never throws
    or reads out of bounds.
- **VERIFIED** — `engine/fldata/tests/ini_test.cpp`: synthetic BINI
  builder (invented data) covering multiple sections, duplicate section
  and key names, dictionary offset reuse, bool/int/float/string values,
  negative int, multi-value properties, empty property, comma inside a
  string value, plus malformed cases: truncated header, wrong version,
  out-of-range names offset, truncated section header, bad section/property
  name offsets, huge property count (65535), huge value count (255),
  truncated values, bad string offset, unknown value type, unterminated
  dictionary string. All existing text tests unchanged.
- **VERIFIED** — `engine/fldata/tools/ini_validate.cpp`: now reports
  `format=bini|text` per file and totals including BINI/text split,
  clean and failed file counts.

## Host tests — Termux

- **VERIFIED** — Commands:
  - `cmake -S engine/fldata -B $TMPDIR/opencode/fldata-build -DCMAKE_BUILD_TYPE=Debug`
  - `cmake --build $TMPDIR/opencode/fldata-build --parallel`
  - `ctest --test-dir $TMPDIR/opencode/fldata-build --output-on-failure`
- **VERIFIED** — Result: `100% tests passed, 0 tests failed out of 1`
  (`ini_test`, 0.04 s; 0 warnings).

## Real-file validation (read-only, counts only)

- **VERIFIED** — Ran extended `ini_validate` on all 1,255 retail `.ini`
  files under the installed retail directory (via `find ... -iname '*.ini'`
  piped to `xargs`; tool output went to a temp file, nothing under the
  retail directories was modified):
  - Totals across both xargs invocations:
    `files=1255 bini=1251 text=4 sections=70333 keys=515061
    diagnostics=53 ok=1252 failed=3`.
  - BINI files: `1251/1251` decoded with `0` diagnostics (`ok=1251`).
  - Text files: `4` total; `1` clean, `3` failed with `53` diagnostics
    (same three legacy text INIs and counts as TASK-0003).
  - Failure filenames (counts):
    - `EXE/dacom.ini`: 12 sections, 52 keys, 34 diagnostics (text)
    - `EXE/dacomsrv.ini`: 5 sections, 2 keys, 18 diagnostics (text)
    - `EXE/freelancer.ini`: 10 sections, 143 keys, 1 diagnostic (text)
  - Spot-checks (counts only):
    - `DATA/SHIPS/shiparch.ini`: bini, 472 sections, 7,009 keys, 0 diagnostics
    - `DATA/SHIPS/rtc_shiparch.ini`: bini, 46 sections, 230 keys, 0 diagnostics
    - `DATA/EQUIPMENT/goods.ini`: bini, 168 sections, 1,640 keys, 0 diagnostics
    - `DATA/UNIVERSE/universe.ini`: bini, 251 sections, 1,630 keys, 0 diagnostics
    - `DATA/initialworld.ini`: text, 56 sections, 3,308 keys, 0 diagnostics

## APK build

- **VERIFIED** — `./gradlew assembleDebug` exit 0 (`BUILD SUCCESSFUL in
  1m 28s`, 37 tasks); `engine/fldata` compiled into
  `app/.cxx/Debug/5x116w31/arm64-v8a/fldata/libfldata.a` and
  `app/build/outputs/apk/debug/app-debug.apk` (1,895,485 bytes) produced.
  No device install/launch test was performed for this library-only task.

## GitHub Actions

- **VERIFIED** — Run `52194894510` on TASK-0004 commit `b77276d`
  succeeded: `host-tests` job passed (configure/build/CTest) and `build`
  job passed in 59s (debug APK + artifact upload). Only pre-existing
  Node.js 20 / setup-java deprecation annotations were reported.

## Notes

- **VERIFIED** — No retail content committed; report contains only counts
  and filenames. No files under either retail directory were modified.
- **NOT-STARTED** — Device install/launch of the APK (not required by
  this task's acceptance checks).
