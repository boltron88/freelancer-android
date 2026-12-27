# Freelancer Android

Native ARM64 Android reimplementation of Microsoft Freelancer (2003),
targeting the Samsung Galaxy S22 Ultra (Snapdragon 8 Gen 1 / Adreno 730)
with a native C++ engine and Vulkan renderer.

**Bring your own game data.** This repository contains no proprietary
Freelancer assets. The APK imports the user's legitimate retail game data
after installation. Never commit game files to this repo.

## Status

Milestone 0 (environment + architecture) — not started. See
`memory/STATUS.md` for verified state and `memory/FEATURES.md` for the
full-game completion checklist. Nothing in this README claims working
gameplay until STATUS.md records it as VERIFIED with evidence.

## How this project is built

- Muse (Meta AI) acts as architect/reviewer: task briefs in `tasks/`,
  reviews of commits and session reports.
- OpenCode in Termux on the target device executes one bounded task at a
  time using free models only (budget: free).
- GitHub Actions builds the APK for free; Termux builds are a bonus,
  not a requirement.

## Rules

- Android only. No Termux/Wine/Proton/Box64/Winlator dependency in the APK.
- Retail game directories on the device are read-only. Never modify,
  commit, or upload them.
- Evidence-based reporting: VERIFIED / IMPLEMENTED-UNVERIFIED / BLOCKED /
  NOT-STARTED. No fabricated builds, tests, or benchmarks.
