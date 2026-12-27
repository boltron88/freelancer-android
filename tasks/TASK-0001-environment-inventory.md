# TASK-0001 — Environment inventory (Milestone 0, part 1)

Status: NOT-STARTED
Executor: OpenCode in Termux (free model). Architect/reviewer: Muse.

## Goal
Establish facts, not code. No scaffolding beyond this repo.

## Do
1. Record device/Termux facts: Android version, Termux version, CPU arch
   (`uname -m`), free storage, RAM.
2. Record installed tool versions (or absence): git, clang, cmake, ninja,
   java, gradle, python, opencode (`opencode --version`).
3. Check which free models appear in `/models`; record the list and each
   model's data terms if shown. Do NOT connect paid providers.
4. Read-only inventory of both retail directories (AGENTS.md paths):
   top-level structure, file counts by extension, total size. Identify
   which looks more complete. Do not modify anything.
5. Write `reports/SESSION-0001.md` with exact command outputs (trimmed),
   then update `memory/STATUS.md`.

## Acceptance checks
- [ ] reports/SESSION-0001.md committed with real outputs
- [ ] STATUS.md updated; every claim labelled per reporting standard
- [ ] No game files committed (check `git status` before committing)
- [ ] Blockers, if any, stated precisely (exact error + what was tried)

## Out of scope
Installing toolchains, writing engine code, architecture decision
(that is TASK-0002, after Muse reviews this report).
