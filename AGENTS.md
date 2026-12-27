# AGENTS.md — Freelancer Android

You are working on a native ARM64 Android reimplementation of Microsoft
Freelancer (2003): C++ engine, Vulkan renderer, Galaxy S22 Ultra target.

## Read first, every session
1. `memory/STATUS.md` — current milestone and verified state
2. `memory/FEATURES.md` — full-game checklist (do not delete items)
3. `memory/DECISIONS.md` — architecture decisions already made
4. The current task brief in `tasks/` (highest numbered, not DONE)

## Hard rules
- Budget is FREE ONLY. Never use or recommend paid models/plans/top-ups.
  Use free OpenCode models; rotate when a daily limit hits. One agent at
  a time; no parallel subagent fan-out.
- Android only. APK must not depend on Termux, Wine, Proton, Box64,
  Winlator, or Windows emulation. No proprietary assets in the repo/APK.
- Device retail directories are READ-ONLY:
  `/storage/emulated/0/Download/Program Files (x86)/Microsoft Games/Freelancer`
  `/storage/emulated/0/Download/1DMP/Compressed/Freelancer_Win_EN_ISO/Freelancer (USA)`
  Never delete/rename/overwrite/commit/upload their contents.
- Never send game files, keys, or personal data to any model provider.
- Respect third-party licences; record every dependency in THIRD_PARTY.md.
  Do not submit AI-written issues/PRs to projects that forbid them.

## Reporting standard
Label everything VERIFIED / IMPLEMENTED-UNVERIFIED / BLOCKED / NOT-STARTED.
Never fabricate builds, tests, benchmarks, or repository findings.
A precise blocker report (exact error, what was tried, what would unblock)
is a successful outcome. A vague one is not.

## Session discipline
- One task brief per session. Small, bounded, with acceptance checks.
- Run the regression check (build + tests) before new work.
- Commit after every verified step. Update memory/STATUS.md and the task
  brief before ending. Write a session report in `reports/`.
- If blocked twice on the same thing, stop and escalate in the report
  instead of burning quota.
