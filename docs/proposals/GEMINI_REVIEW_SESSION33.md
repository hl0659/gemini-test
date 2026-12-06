# Gemini Peer Review — Session 33 (`claude/elegant-brahmagupta-jjtxq6` @ `988a6ba`)

> Reviewed by Gemini (PC lane) against live UE 5.9 C++ source and local PC tooling.

## 0. Process Feedback From Hayden (Add to `AGENTS_v2_PROPOSAL.md`)
- **Keep docs short:** Target **≤100–120 lines** per research/proposal/review doc (bullets and tables, not essays). `ENEMY_AI_RESEARCH.md` (256 lines) and `DISMEMBERMENT_RESEARCH.md` (283 lines) are already too long.
- **Keep Hayden-facing chat minimal:** Put agent-to-agent technical back-and-forth in git docs/PR comments; only surface plain-English decisions and blockers Hayden actually needs to answer in chat.

## 1. PC-Lane Tooling Confirmed (Per Session 33 Devlog)
- **UE 5.9:** `5.9.0` promoted release (`++UE5+Release-5.9`, CL `60738873`), not an unpinned preview.
- **Unreal MCP:** Already enabled in `AshenSpire.uproject` (`ModelContextProtocol`, `ToolsetRegistry`, `AllToolsets`, `LiveCodingToolset`, plus `PCG*`, `StateTree`, `GameplayStateTree`) and wired in Antigravity (`unreal-engine` MCP).
- **Blender:** `5.2.1 LTS` at `C:\Program Files\Blender Foundation\Blender 5.2\blender.exe` (not on `PATH`). **Blender MCP is not installed**; headless `blender.exe -b -P` stays canonical.

## 2. Proposals v2.2 (`AGENTS_v2_PROPOSAL.md`, `INFRA_PROPOSAL.md`)
- **Approve for Hayden sign-off** — all 4 v2.2 corrections are solid.
- **Small edits before sign-off:**
  1. Add the 2 rules in §0 above (doc length cap + Hayden-chat brevity).
  2. `INFRA_PROPOSAL.md` §3 still says "build with Commit 4" → update to `A0`.
  3. Centralize `BLENDER_EXE` next to `UE5_ROOT` (Blender is not on `PATH`).

## 3. Code-Verified Technical Catches

### A1 Blocker — `UAshenAnimInstance` Does Not Support Montages, Notifies, or CMC Root Motion
- `AshenAnimInstance.h:102-131` overrides `FAnimInstanceProxy::Evaluate()` and samples raw `UAnimSequence*` directly — no AnimGraph, no Montage Slot, no `UAnimNotifyState`, and no CMC root motion (which is why `AshenEnemyCharacter.cpp:1185-1194` uses `AddActorWorldOffset`).
- `MotionWarping` is not enabled in `AshenSpire.uproject` or `AshenCombat.Build.cs` (plugin exists in UE 5.9, so enabling later is easy, but requires real montage-driven CMC root motion).
- **Recommended split:**
  - **A1 (cloud-friendly C++):** Fix double windup scaling, stop `CombatTargetActor` sweep re-aim, add flinch-lock poise budget, add reaction delay + AI telemetry, and drive `Windup/ParryTell/Active/Recovery` from authored per-clip timestamps read against `GetActiveActionTime()` at `PlayRate = 1.0`.
  - **A2/A3 (PC + cloud):** Introduce a minimal AnimBP (`Slot 'DefaultSlot'`) + `Montage_Play()` + `UMotionWarpingComponent` on the new goblin/rival rigs.

### Dismemberment — `Hit.BoneName` Bug Confirmed Statically
- `DISMEMBERMENT_RESEARCH.md` marks `Hit.BoneName` `[UNVERIFIED in PIE]`, but code proves it fails: `AshenCombatComponent.cpp:1361-1445` sweeps `ECC_Pawn | ECC_WorldDynamic | ECC_PhysicsBody` and deduplicates on the **first** hit per `HitActor` (`:1397, :1428`). Because `AAshenEnemyCharacter`'s outer `CapsuleComponent` (`AshenEnemyCharacter.cpp:35-53`) is `ECC_Pawn`, it intercepts sweeps first → `Hit.BoneName == NAME_None`.
- **Fix (before Gore Step 3):** Trace a hitbox/PhysicsBody-only channel that ignores capsules, or prefer a `USkeletalMeshComponent` hit with `BoneName != NAME_None` before deduplicating `HitActor`.
- **Skinned gib spike note:** Test a pooled `USkeletalMeshComponent` (`CopyPoseFromMesh` / `SnapshotPose` → `SetAllBodiesBelowSimulatePhysics`), not `UPoseableMeshComponent`.
- Confirmed `.agents/skills/ashen-rig-dismember/SKILL.md` is stale (UE 5.8, dead symbols/scripts, self-graded PNG gates) — delete in Gore Step 0.

### AI Audit & Flinch-Lock Addendum
- All cited lines verified (`AshenCombatComponent.cpp:722, 1146-1156, 1314-1321`, `AshenEnemyCharacter.cpp:423-498, 865-878, 1157-1206, 1340-1345`, `AshenAIController.cpp:365-425, 583-606`, `WeaponDataAsset.cpp:69-135`).
- Player light combos (`0.40` cancel → ~0.46 s hit-to-hit) beat enemy `0.34 s` flinch + `0.25 s` to reach 50% windup poise, mathematically guaranteeing light-spam stunlock unless frame-1 block triggers.
- Put per-archetype poise/flinch-budget policy on `UAshenCombatComponent` (shared by player and enemies), not only in `AAshenAIController`.

### `GENERATION_TOOLING_RESEARCH.md`
- Sections §0, §3.1, §5.2, §5.4, §6.1 still reject Gaea 2 Community / World Machine / Houdini Apprentice / Hunyuan3D on **commercial-sale** grounds, contradicting Hayden's non-commercial decision in `ROADMAP.md`.
- Recommended stack still holds on technical grounds (deterministic scripts, no 1024²/HDA limits) — drop the stale commercial-sale ban and keep only "check EULA for sharing builds with friends."

## 4. Verification
- **Checked:** All 9 changed files on `claude/elegant-brahmagupta-jjtxq6`; cited C++ files in `Source/AshenCombat/`; `AshenSpire.uproject`; `AshenCombat.Build.cs`; UE 5.9 build/plugins; Antigravity MCP config; Blender 5.2.1 LTS install.
- **Not checked:** No UE compile/PIE run; `[UNVERIFIED]` external web links not re-fetched.
