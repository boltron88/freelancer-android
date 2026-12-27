# DECISIONS

Record architecture decisions here with date, options considered, evidence,
and who decided. Do not silently reverse a decision; supersede it explicitly.

## Standing constraints (user, 2026-12-28)
- Android only, native ARM64, C++ engine, Vulkan renderer.
- No Termux/Wine/Proton/Box64/Winlator dependency in the shipped APK.
- No proprietary assets in repo or APK; user imports own game data.
- Multiplayer is a required objective, not optional.
- Budget: free only (models, tooling, CI).
- Full game is the destination (see FEATURES.md tiers); milestone gates
  define the order.

## Open decisions
- Engine approach: Freelancer-Decomp adaptation vs Librelancer-as-oracle
  hybrid vs clean native C++ (evaluate in M0; re-freelancer to vet).
- Platform layer: SDL3 vs raw Kotlin/JNI.
- Build host: Termux on-device vs GitHub Actions (Actions is the fallback
  and free; Termux proof is desirable, not blocking).
- Licence for original code in this repo.
