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

## Model-space axes (decided 2026-12-28, TASK-0011)
- Freelancer CMP model space: +X right, +Y up, -Z forward (nose), +Z aft.
  Verified from retail geometry/joints: `bw_fighter` engines at z=+5.99,
  glass +0.89, wings +1.28, nose tip z=-11.57; `li_elite` engines
  z=+7.22/+8.15, spoiler +7.28, glass/wings ~0, nose tip z=-6.47.
- Engine/world axes match CMP (+X right, +Y up, -Z forward), so the
  model-to-world basis change is identity. Turntable rotation is yaw
  around world +Y; showcase camera sits on the ship's right side (+X,
  level, no pitch) so the nose projects horizontally.
- Vulkan WSI: create the swapchain with `preTransform = IDENTITY` on Android
  (SM-S908E reports `currentTransform = ROTATE_90`) and ignore
  `VK_SUBOPTIMAL_KHR` on acquire/present, recreating only on
  `VK_ERROR_OUT_OF_DATE_KHR`. The WSI/compositor handles panel rotation
  without rotating the landscape-rendered scene.

## Open decisions
- Engine approach: Freelancer-Decomp adaptation vs Librelancer-as-oracle
  hybrid vs clean native C++ (evaluate in M0; re-freelancer to vet).
- Platform layer: SDL3 vs raw Kotlin/JNI.
- Build host: Termux on-device vs GitHub Actions (Actions is the fallback
  and free; Termux proof is desirable, not blocking).
- Licence for original code in this repo.
