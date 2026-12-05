---
name: ashen-rig-dismember
description: >-
  Run the proven Ashen Spire Meshy auto-rigging + Golden Baked PBR weight-transfer,
  closed-fist weapon grip squeezing, local $0 bone-weight dismemberment chunk
  extraction, 100x UE 5.8 cm FBX export, and 60 FPS motion/grip verification.
  Use whenever rigging, animating, weapon-mounting, or adding dismemberment to
  any Golden Baked monster, boss, or character mesh.
---

# Ashen Spire — Golden Rigging, Closed-Fist Weapon Grip & Local $0 Dismemberment Pipeline

Transfers clean standard skeletons (Mixamo bipeds or 40-bone quadrupeds) and combat animations onto **Golden Baked High-to-Low PBR meshes** (from `ashen-lookdev-bake`) with **zero UV loss, zero open-palm weapon impalement, $0 local watertight dismemberment chunks, and clean multi-body UE 5.8 PhysicsAssets**.

## Prerequisites
- Asset has ALREADY passed `ashen-lookdev-bake` (`SM_<Name>_Golden.fbx` + `T_Ashen_<Name>_Golden_{D,N,ARM}.png`).
- **Meshy Credit Confirmation Rule:** Always confirm total credit cost with the user BEFORE calling Meshy `rig_model` (`5` cr) or `animate_model` (`3` cr/clip), and log every spend in `docs/ASSET_SPEC.md`.
- **No Meshy Segmentation Credits Needed:** Local bone-weight dismemberment in Step 2 produces watertight Golden-PBR severed limbs/heads for **`$0`**, saving `45` credits per creature.

## Step 1 — Obtain Base Rig & Combat Clips
### Option A: New Creature via Meshy MCP (User-Approved Credits)
1. If source Meshy sculpt >300k faces, run `remesh_model` to ~30k faces first (keeps exact proportions for rigging).
2. Run `check_rigging` (`0` credits) to confirm biped/quadruped compatibility and recommended `height_meters`.
3. Run `rig_model` (`5` credits) -> download `*_Rigged_Base.fbx` + default `Walk`/`Run` FBXs to `ArtSource/Meshy/RigTest/<Name>/`.
4. Run `animate_model` (`3` credits/clip) for role-specific combat clips (e.g., `Attack` + `Taunt` for bipeds; `Idle_Fight` + `Jump_Pounce` for quadrupeds) -> download to `ArtSource/Meshy/RigTest/<Name>/`.

### Option B: Existing Rigged UE5 Creature (Zero Credits, e.g. Vault Guardian)
- Use `tools/blender/upgrade_vault_guardian_golden_rig.py` pattern: K-NN (`k=3`) weight transfer from existing rigged `SKM_*.fbx` onto `SM_<Name>_Golden.fbx` preserving exact skeleton & sockets (`0` credits, all existing `A_*` anims remain 100% compatible).

## Step 2 — Weight Transfer, Squeezed Fist Grip, Local Dismemberment & 60 FPS Reel (Blender)
Run `tools/blender/rig_and_dismember_golden.py` in headless Blender 5.2:

```powershell
# Armed Biped Example (Highland Troll + Heavy Forma Maul + Squeezed Fist + Full-Horn Head/Arm Sever)
& "C:\Program Files\Blender Foundation\Blender 5.2\blender.exe" --background --python e:\AshenSpire\tools\blender\rig_and_dismember_golden.py -- `
  --name HighlandTroll `
  --golden e:\AshenSpire\ArtSource\Exports\SM_HighlandTroll_Golden.fbx `
  --tex-dir e:\AshenSpire\ArtSource\Textures\Golden\HighlandTroll_Golden `
  --rig-fbx e:\AshenSpire\ArtSource\Meshy\RigTest\Troll\Troll_Rigged_Base.fbx `
  --height-m 2.32 `
  --grip-hand "mixamorig:RightHand" `
  --grip-tip "mixamorig:RightHandMiddle4" `
  --weapon-glb e:\AshenSpire\ArtSource\Forma\Pillar3\SM_Weapon_TrollMaul_01.glb `
  --weapon-len 2.08 `
  --head-extra-z 1.92 `
  --severs '[{"out":"SeveredHead","bones":["mixamorig:Head","mixamorig:Neck"]},{"out":"SeveredArmR","bones":["mixamorig:RightForeArm","mixamorig:RightHand"]}]' `
  --clips '[["Walk","..."],["Run","..."],["Attack","..."],["Taunt","..."]]' `
  --ue5-anim-map '{"Idle":"Taunt","Walk":"Walk","SlashRight":"Attack","SlashLeft":"Attack","Overhead":"Attack","Thrust":"Attack","HitFlinch":"Taunt","PostureBreak":"Taunt"}'
```

### Critical Mechanical Guarantees Built Into `rig_and_dismember_golden.py`
1. **Exact Surface Alignment:** Hard assertion `mean_dist <= 25 mm` (typically `0.7–1.4 mm`) and `0` unweighted vertices, normalized to UE5's 4-bone GPU skinning limit.
2. **Physically Squeezed Fist (`--grip-hand` / `--grip-tip`):** Curls hand vertices ~188° around the palm pocket and radially clamps them flush to the weapon grip radius (`r = 5.2 cm`, ZERO air gap), adds a `weapon_r_socket` bone at the exact palm center with `+Y` along the shaft axis, and **mutes fingertip animation FCurves** across every exported clip so the fist never opens during swings.
3. **Full-Silhouette Severed Chunks (`--severs` + `--head-extra-z`):** Extracts intact Golden-PBR chunks capped with a clean crimson flesh cross-section (`MI_Ashen_SeveredFlesh`), capturing curved horns/antlers above `--head-extra-z`.
4. **Exact 100× UE 5.8 cm Conversion (`convert_rig_to_ue5_cm`):** Scales mesh, armature bones, and animation `.location` FCurves by `100.0` before exporting with `FBX_SCALE_NONE` so UE5 generates rich multi-body `PhysicsAssets` (18–32 capsule bodies) instead of 1-body collapsed capsules.

## Step 3 — Verify Gate 1 (BEFORE Importing to UE 5.8)
1. **Mechanical JSON:** Confirm `ArtSource/QA/<Name>_rig_dismember_qa.json` shows `unweighted=0`, `alignment_mm <= 25`, `has_closed_fist_grip=true` (for armed bipeds), and non-zero severed chunk triangle counts.
2. **Direct Frontier Inspection:** Call `read_file` directly on:
   - `ArtSource/QA/<Name>_hand_grip_closeup.png` — verify **zero air gap** and zero open-palm impalement.
   - `ArtSource/QA/<Name>_dismemberment_sheet.png` — verify complete severed head (including full horns/ears) and clean stump/caps.
   - `ArtSource/QA/<Name>_motion_keyphases.png` — verify zero jelly collapsing, clean weight deformation across all 4 clips.
3. **Video QA (`flash` Subagent):** Delegate `ArtSource/QA/<Name>_motion_reel.mp4` inspection to an ephemeral `flash` subagent (keeps video tokens out of main context).

## Step 4 — UE 5.8 Import, Orientation & C++ Wiring
1. Import `SKM_Monster_<Name>.fbx` + 8 clips from `ArtSource/Exports/GoldenRig/<Name>/` + severed chunks into `/Game/Art/Meshes/Dismemberment/`, bind untainted `MI_Ashen_<Name>`, and run `UAshenPillar2AssetBuilder::EnsureMonsterPhysicsAssets()` (which also locks `EBoneTranslationRetargetingMode::Skeleton` on all non-root bones so quadruped paws and limbs never stretch!).
2. **UE5 Orientation Rule (`AshenEnemyCharacter.cpp`):**
   - **Meshy Auto-Rigged creatures face `+Y` in UE5** -> set `RoleMeshBaseYaw = -90.f` so they face `+X` (actor forward, toward the player).
   - **Legacy Blender-rigged creatures face `-Y` in UE5** -> keep `RoleMeshBaseYaw = +90.f`.
   - **Weapon Socket Alignment (`weapon_r_socket`):** Forma weapons (`+Z` shaft, grip centered at `Z = 0`) mount to `weapon_r_socket` at `FVector::ZeroVector` with `FRotator(32.f, 0.f, -90.f)` (aligns `+Z` shaft to `-socket.Y` angled slightly upward/forward out the thumb side of the squeezed fist).
3. Wire severed bone hide + debris spawn in `AAshenEnemyCharacter::OnFatalBlowDismember(...)` and bone unhide in `ResetEnemy()`.
4. Run `tools/run_checks.ps1` (`16/16` C++ tests) and `tools/verify_visuals.ps1` (`ALL GATES PASSED`), then **directly inspect** `Saved/QA/L_MiniDungeon_pillar3_qa_sheet.png` to confirm facing, squeezed grip, ground contact, and untainted PBR in real DX12 Lumen!
