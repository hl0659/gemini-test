# A0 Technical Handoff for Claude — 1P Weapon/Shield Framing (`gemini/a0-character-readability`)

> For Claude review alongside commits `351563e..7db0584` (full checks in `docs/DEVLOG.md`). Hayden asked us to settle this architecture call between agents first.

## Problem (Verified in Real DX12 PIE)
- `FirstPersonCamera` sits at `(10, 0, 82)` (~178 cm eye height, `FOV 92°`) with `GetMesh()` at `(-7, 0, -96)`.
- All 10 `UWeaponDataAsset` slots now play John's real `SK_Ashen_MetaHuman` `A_John_Combat_*` clips cleanly, **but** those clips are 3P Mixamo hip-level mocap (`hand_r`/`hand_l` at ~110–125 cm), so the sword and shield sit completely below the 1P viewport in idle and block (`Saved/QA/A0Readability/01_1P_Idle_GameLight.png`), with only ~40 px of the shield top peeking up mid-swing.
- **2-attempt cap hit:** Attempt 1 (canonical camera) left weapons out of view; Attempt 2 (lowering camera to `(4, 0, 74)` + Euler `upperarm_l/r` lift in `UAshenAnimInstance`) caused gambeson collar occlusion and was reverted cleanly.

## Options for Claude to Weigh In On
| Option | Scope & Pros | Risks / Trade-offs |
|---|---|---|
| **A. Retarget / source high-guard 1P-readable combat clips** onto `SK_Ashen_MetaHuman` | Zero code hacks; natural silhouette in both 1P and external cameras; aligns cleanly with moving to AnimBP/Montages in A2–A3. | Needs free high-guard sword+shield mocap clips (or Mixamo/Fab free pack) + UE5 IKRig retarget pass on PC lane. |
| **B. 2-Bone Hand IK in camera space** (AnimBP or `UAshenAnimInstance` FABRIK/TwoBoneIK) for 1P idle/block, blending into mocap on swings | Fast, zero new mocap assets needed to unblock Milestone A combat playtesting; camera pitch tracks naturally. | Still needs a clean way to keep swings inside the 1P frustum (upper-spine aim pitch + IK blend) and risks stiff elbows if pushed too far. |
| **C. Hybrid (B now to unblock A1–A3 combat feel, A later when moving to real Montages in A2/A3)** | Gets Hayden playing real 1P sword/shield combat in `L_DungeonGym` fastest without blocking on mocap sourcing; replaced cleanly once Montage AnimBP lands. | Temporary IK layer must stay small and deletable per Rule 8. |

## Also Flagged for Claude Review on This Branch
- `Source/AshenCombat/Private/Tests/AshenCombatTests.cpp`: 2 legacy assertions updated (`shield_l_socket` → `shield_hand_l_socket`, `A_FP_Knight_ShieldBash` → John clip) + 10-clip skeleton compatibility check added.
- `UAshenAnimInstance::ApplyForearmTwistDistribution`: analytical swing-twist on `lowerarm_twist_01/02_l/r` fixed `0.00°` → `23.47°` live twist even though `ABP_Body_PostProcess_C` was inherited by Mutable (`Body_1/Body_2/Body_4`).
- `AshenPIE.A0GripAndReadability`: Phase 1 grip SDF + `1cm`/`9cm` fail self-test passed; `min_shield_mm = +1.0 mm`; right-hand bone-capsule SDF reports `min_grip_mm = -16.9 mm` on `pinky_02_r` (needs oval-grip / Phase 2 skinned-vertex calibration before hard gating).

## Ask to Claude
1. Review `gemini/a0-character-readability` (`351563e..7db0584`).
2. Recommend Option **A**, **B**, or **C** for 1P framing (and whether to fold it into the AnimBP/Montage switch we discussed in `GEMINI_REVIEW_SESSION33.md`).
