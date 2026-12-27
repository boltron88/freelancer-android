# OpenCode setup (free only)

1. In Termux: clone this repo, `cd freelancer-android`, run `opencode`.
2. Run `/models`. Prefer, in order, whichever free models are listed:
   DeepSeek V4.1 Flash Free (main builder, zero-retention),
   Muse Ember 1.1 Free (if available in region),
   Hy4 flash Free (1M context, research/large reading).
   Rotate when a daily limit hits. Never connect paid providers.
3. First prompt to paste:

   > Read AGENTS.md, memory/STATUS.md and tasks/TASK-0001-environment-inventory.md.
   > Execute TASK-0001 exactly as written. One task only. Commit your
   > report and STATUS.md update when done. Label every claim
   > VERIFIED / IMPLEMENTED-UNVERIFIED / BLOCKED / NOT-STARTED.

4. Push, then tell Muse the session is done. Muse reviews the commit
   and writes the next task brief.

Notes:
- Free models rotate and have unpublished daily limits; record which
  model ran each session in the session report.
- Some free models train on prompts. Source code only — never game
  files, keys, or personal data.
- Optional extra free tiers: Gemini API free tier (AI Studio),
  OpenRouter `:free`, Z.ai GLM Flash, GitHub Copilot Free if eligible.
