# Asset Sources

Source files a rebuild depends on that are **not in git** (Hayden decision 2026-12-06: they may stay on Hayden's PC).
`tools/check_repo.py` fails if a file referenced by `GearCatalog.json` / `socket_contract.json` is neither in git nor
listed here in backticks. Paths are relative to the repo root on Hayden's PC (folders are gitignored).

| File | Kind | Made by / from | Used by | Licence | Approved |
|---|---|---|---|---|---|
| `ArtSource/Exports/SM_StarterGambeson_Meshy.fbx` | source mesh | Meshy `image_to_3d` (`task_id=01a245b1-efc9-710f-acf9-045428de1d4b`, 35 cr, 2026-12-05) | `onboard_gear.py` (`Meshy_Gambeson`) | Meshy terms, non-commercial | — |
| `ArtSource/Meshy/starter_gambeson_v1/SKM_Gear_Meshy_Gambeson_John.fbx` | generated | `onboard_gear.py` `meshy_upper` | `ue5_sync_gear_catalog.py` import | derived | — |
| `ArtSource/Gear/Starter/SKM_Gear_Starter_Trousers_John.fbx` | generated | `onboard_gear.py` `native_trousers` | UE import | derived | — |
| `ArtSource/ROG_Starter/RawFBX/ROG_Boots_Medium.fbx` | source mesh | Free Fab modular RPG armor pack (`ROG_Modular_Assets`, temporary placeholder until replaced) | `onboard_gear.py` (`Starter_Boots`) | Fab Standard EULA (verify sharing terms; scheduled for replacement) | — |
| `ArtSource/Gear/Starter/SKM_Gear_Starter_Boots_John.fbx` | generated | `onboard_gear.py` `rigid_boots` | UE import | derived | — |
| `ArtSource/Gear/Starter/SKM_Gear_Starter_Gloves_John.fbx` | generated | `onboard_gear.py` `native_gauntlets` | UE import | derived | — |
| `ArtSource/Gear/SKM_Gear_StarterBelt_John.fbx` | generated | `onboard_gear.py` `native_belt` | UE import | derived | — |
| `ArtSource/Characters/MasterRig/Ashen_MasterMale_Mannequin.blend` | generated rig | `tools/blender/build_master_mannequin.py` from `ArtSource/Characters/JohnAshenSpire/MHC_JohnAshenSpire_Body.fbx` (re-exportable from UE `/Game/MetaHumans/JohnAshenSpire/MHC_JohnAshenSpire_Body`) | `socket_contract.json` master mannequin | Epic MetaHuman EULA (UE-only) | — |
| `ArtSource/Forma/SM_Weapon_ArmingSword_01.glb` | generated | `forma-3d eval --strict --scene` of `tools/forma/build_arming_sword.forma` (forma-3d 0.4.4) | Blender grip posing (`tools/blender/ashen_grip_wrap.py`); UE `tools/ue5_import_arming_sword.py` | own | — |
| `ArtSource/Characters/JohnAshenSpire/BlenderExport/John_Preview.blend` | posing scene | `MHC_JohnAshenSpire_Body.fbx` + arming sword imported into Blender | hand posing (`tools/blender/ashen_grip_*.py`) | Epic MetaHuman EULA (UE-only) | — |
| `ArtSource/Exports/Anims/A_John_Grip_ArmingSword.fbx` | generated | `tools/blender/export_grip_pose_fbx.py` pose `step6_four_fingers_pressed` | `tools/ue5_import_hand_poses.py` → UE hand pose layer (sword grip) | derived | Hayden 2026-12-06 (pose, in Blender) |
| `ArtSource/Exports/Anims/A_John_Hand_OffhandReady.fbx` | generated | `tools/blender/export_grip_pose_fbx.py` pose `offhand_ready_v2_relaxed10` | UE hand pose layer (free off-hand) | derived | Hayden 2026-12-06 (pose, in Blender) |
| `ArtSource/Exports/Anims/A_John_Hand_FistTight.fbx` | generated | `tools/blender/export_grip_pose_fbx.py` pose `fist_tight_v1` | UE hand pose layer (unarmed fist) | derived | Hayden 2026-12-06 (pose, in Blender) |
| `ArtSource/Exports/Anims/A_John_Hand_Relaxed.fbx` | generated | `tools/blender/export_grip_pose_fbx.py` pose `relaxed_v1` | UE hand pose layer (relaxed, out of combat) | derived | Hayden 2026-12-06 (pose, in Blender) |
| `ArtSource/Motion/exp3_mocap_online/TC_Sword_Free_Pack/UE4_Pack/TC_Sword/Source/FBX/Root_Motion/KBS_Ready_Idle_001.fbx` | source mocap | TC Sword Free Pack (Fab/UE4 free mocap pack) | `tools/blender/author_1p_winner.py` (organic idle breathing/weight) | Fab Standard EULA (non-commercial) | — |
| `ArtSource/Motion/mixamo_sword_shield/sword and shield slash.fbx` | source mocap | Adobe Mixamo free mocap | `tools/blender/author_1p_winner.py` (organic torso/pelvis slash weight) | Mixamo terms | — |
| `ArtSource/Motion/mixamo_sword_shield/sword and shield kick.fbx` | source mocap | Adobe Mixamo free mocap | `tools/blender/author_1p_winner.py` (front kick torso/pelvis motion) | Mixamo terms | — |
| `ArtSource/Exports/Anims/A15_Winner/A_John_1P_GuardIdle.fbx` | generated | `tools/blender/author_1p_winner.py` (Hybrid Winner) | `tools/ue5_import_1p_anims.py` → `/Game/Art/Animations/JohnAshenSpire/FirstPerson/A_John_1P_GuardIdle` | derived | — |
| `ArtSource/Exports/Anims/A15_Winner/A_John_1P_LightSlash_L1.fbx` | generated | `tools/blender/author_1p_winner.py` (Hybrid Winner) | `tools/ue5_import_1p_anims.py` → `/Game/Art/Animations/JohnAshenSpire/FirstPerson/A_John_1P_LightSlash_L1` | derived | — |
| `ArtSource/Exports/Anims/A15_Winner/A_John_1P_Kick.fbx` | generated | `tools/blender/author_1p_winner.py` (Hybrid Winner, superseded by Fab Motifect kick) | archived pre-Fab kick | derived | — |
| `ArtSource/Motion/Fab/Motifect/Combat/front_kick.fbx` | source mocap | Motifect Combat Motion Pack (Fab free pack, mirrored from `AshenFabVault`) | `tools/blender/retarget_motifect_kick.py` | Fab Standard EULA (verify sharing terms) | — |
| `ArtSource/Exports/Anims/Fab1P/A_John_1P_Kick.fbx` | generated | `tools/blender/retarget_motifect_kick.py` (centered left-leg teep from Motifect `front_kick.fbx`, `peak_x=-0.033 m`) | `tools/ue5_setup_fab_1p_vfx_sfx.py` → `/Game/Art/Animations/JohnAshenSpire/FirstPerson/A_John_1P_Kick` | derived | — |
| `ArtSource/Exports/Anims/Fab1P/A_John_1P_Exouch_Push.fbx` | generated | `tools/blender/author_1p_kruber_and_push.py` (Sasuke open-palm blade-brace shove anchored to `BlockLoop`) | `/Game/Art/Animations/JohnAshenSpire/FirstPerson/A_John_1P_Exouch_Push` | derived | — |
| `ArtSource/Exports/Anims/Fab1P/A_John_1P_Kruber_L3_Overhead.fbx` | generated | `tools/blender/author_1p_kruber_and_push.py` (Kruber L3 single-target overhead chop anchored to `GuardIdle`) | `/Game/Art/Animations/JohnAshenSpire/FirstPerson/A_John_1P_Kruber_L3_Overhead` | derived | — |
| `ArtSource/Mutable/ClipHulls/SM_ClipHull_1PBodyMask.fbx` | generated | `tools/blender/build_mutable_clip_hulls.py --only SM_ClipHull_1PBodyMask` | `tools/ue5_sync_gear_catalog.py --mutable-only` → `/Game/Art/Gear/Mutable/ClipHulls/SM_ClipHull_1PBodyMask` (Split-Rig `Arms1P`) | derived | — |
| `ArtSource/Mutable/ClipHulls/SM_ClipHull_1PUpperBodyMask.fbx` | generated | `tools/blender/build_mutable_clip_hulls.py --only SM_ClipHull_1PUpperBodyMask` | `tools/ue5_sync_gear_catalog.py --mutable-only` → `/Game/Art/Gear/Mutable/ClipHulls/SM_ClipHull_1PUpperBodyMask` (Split-Rig `Body1P`) | derived | — |
| `ArtSource/Meshy/goblin_v1/extracted/Meshy_AI_model_20261208_image-to-3d-texture_fbx/Meshy_AI_model_20261208_image-to-3d-texture.fbx` | source mesh | Meshy `image_to_3d` (`task_id=01a25741-0360-7683-949a-43e09dc4fea2`, `meshy-7.1` 2k + `meshy-7` PBR, 35 cr, 2026-12-08) from `docs/concept/concept_goblin_v1.jpg` | `tools/blender/bake_meshy_golden.py` → `ArtSource/Exports/SM_Goblin_Floor1.fbx` | Meshy terms, non-commercial | Concept C Hayden-approved 2026-12-08 |
| `ArtSource/Exports/SM_Goblin_Floor1.fbx` | generated | `tools/blender/bake_meshy_golden.py` (22k low-poly Cycles-baked Floor 1 Goblin, 1.500 m) | `tools/blender/rig_goblin_ue5.py` | derived | Local on PC (`ArtSource/` ignored) |
| `ArtSource/Textures/Golden/Goblin_Floor1/T_Ashen_Goblin_Floor1_{D,N,ARM}.png` | generated | `tools/blender/bake_meshy_golden.py` (2K Cycles PBR Albedo/DX-Normal/ARM, 0.00% ray miss) | `tools/ue5_import_goblin_assets.py` → `/Game/Art/Characters/Monsters/Goblin_Floor1/T_Ashen_Goblin_Floor1_*` | derived | Local on PC (`ArtSource/` ignored) |
| `ArtSource/Exports/Goblin/Goblin_Floor1_MasterRig.blend` | generated | `tools/blender/rig_goblin_ue5.py` (54-bone UE5 rig incl. `jaw` + closed-scowl rest mesh) | Master rig archive for Branch 2 gore cuts & pose iteration | derived | Local on PC (`ArtSource/` ignored) |
| `ArtSource/Exports/Goblin/SKM_Monster_Goblin_Floor1.fbx` | generated | `tools/blender/rig_goblin_ue5.py` (22k PBR Goblin rigged to 54-bone UE5 skeleton incl. `jaw`, 150 cm A-pose) | `tools/ue5_import_goblin_assets.py` → `/Game/Art/Characters/Monsters/Goblin_Floor1/SKM_Monster_Goblin_Floor1` | derived | — |
| `ArtSource/Exports/Goblin/A_Goblin_HandPose_Combat.fbx` | generated | `tools/blender/rig_goblin_ue5.py` (right cleaver fist grip + left clawed ready pose) | `tools/ue5_import_goblin_assets.py` → `/Game/Art/Animations/Goblin/A_Goblin_HandPose_Combat` | derived | — |
| `ArtSource/Exports/Weapons/SM_Weapon_GoblinCleaver_01.fbx` | generated | `tools/blender/build_goblin_weapons.py` (54.9 cm forged iron cleaver + `UCX_`) | `tools/ue5_import_goblin_assets.py` → `/Game/Art/Meshes/Weapons/SM_Weapon_GoblinCleaver_01` | own | — |
| `ArtSource/Exports/Weapons/SM_Weapon_GoblinShiv_01.fbx` | generated | `tools/blender/build_goblin_weapons.py` (46.9 cm curved scavenged shiv + `UCX_`) | `tools/ue5_import_goblin_assets.py` → `/Game/Art/Meshes/Weapons/SM_Weapon_GoblinShiv_01` | own | — |
| `ArtSource/Meshy/hyper3d goblin test staff(textured)/base.fbx` | source mesh | Hyper3D sculpted Goblin Shaman Staff + 2K PBR/emissive maps (`texture_{diffuse,normal,roughness,metallic,emissive}.png`, 6,733 tris) | `tools/blender/onboard_goblin_shaman_staff.py` | Hyper3D terms, non-commercial | Hayden 2026-12-09 |
| `ArtSource/Exports/Weapons/SM_Weapon_GoblinShamanStaff_01.fbx` | generated | `tools/blender/onboard_goblin_shaman_staff.py` (148.0 cm Hyper3D staff, grip at origin, crystal at +70.0 cm, `UCX_`, DX normal + ARM + emissive) | `tools/ue5_import_goblin_assets.py --shaman-only` → `/Game/Art/Meshes/Weapons/SM_Weapon_GoblinShamanStaff_01` | derived | — |
| `ArtSource/Exports/Goblin/Gore/SM_Goblin_Stump_*.fbx` | generated | `tools/blender/build_goblin_gore_parts.py` (9 watertight bloody stump caps + bone stubs from `Goblin_Floor1_MasterRig.blend`) | `tools/ue5_import_goblin_gore.py` → `/Game/Art/Characters/Monsters/Goblin_Floor1/Gore/SM_Goblin_Stump_*` | derived | — |
| `ArtSource/Exports/Goblin/Gore/SM_Goblin_Gib_*.fbx` | generated | `tools/blender/build_goblin_gore_parts.py` (5 plane-cut watertight rigid gibs + `UCX_` hulls: Head, LowerArmL/R, CalfL/R) | `tools/ue5_import_goblin_gore.py` → `/Game/Art/Characters/Monsters/Goblin_Floor1/Gore/SM_Goblin_Gib_*` | derived | — |
| `ArtSource/Exports/Goblin/Gore/SKM_Goblin_Gib_*.fbx` | generated | `tools/blender/build_goblin_gore_parts.py` (4 plane-cut articulated skinned gibs: UpperArmL/R, ThighL/R) | `tools/ue5_import_goblin_gore.py` → `/Game/Art/Characters/Monsters/Goblin_Floor1/Gore/SKM_Goblin_Gib_*` | derived | — |
| `ArtSource/Exports/Goblin/Gore/goblin_gore_manifest.json` | generated | `tools/blender/build_goblin_gore_parts.py` (UE5 component-space cut centers, normals, and cap radii for all 9 zones) | `tools/ue5_import_goblin_gore.py` → `/Game/Data/AI/DA_Gore_Goblin_Floor1` | derived | — |
| `ArtSource/Meshy/enemy_knight_v1/SM_GothicPlate_BakedLow.fbx` | generated | `tools/blender/bake_gothic_plate_clean.py` from paid Meshy `enemy_knight_v1` (`task_id=01a23af5-c7af-711b-b307-14a276ec4a32`, 35 cr, 2026-12-03) | `onboard_gear.py` (`Gothic_Plate_*`) | Meshy terms, non-commercial | — |
| `ArtSource/Meshy/fp_gauntlet_v1/SM_GothicGauntlets_BakedLow.fbx` | generated | `tools/blender/bake_gothic_plate_clean.py` from paid Meshy `fp_gauntlet_v1` (`task_id=01a23af5-d0ea-7105-b699-54f2a0196745`, 35 cr, 2026-12-03) | `onboard_gear.py` (`Gothic_Plate_Gauntlets`) | Meshy terms, non-commercial | — |
| `ArtSource/Gear/GothicPlate/SKM_Gear_GothicPlate_Chest_John.fbx` | generated | `onboard_gear.py` `gothic_plate_chest` | `ue5_sync_gear_catalog.py` import | derived | — |
| `ArtSource/Gear/GothicPlate/SKM_Gear_GothicPlate_Legs_John.fbx` | generated | `onboard_gear.py` `gothic_plate_legs` | `ue5_sync_gear_catalog.py` import | derived | — |
| `ArtSource/Gear/GothicPlate/SKM_Gear_GothicPlate_Boots_John.fbx` | generated | `onboard_gear.py` `gothic_plate_boots` | `ue5_sync_gear_catalog.py` import | derived | — |
| `ArtSource/Gear/GothicPlate/SKM_Gear_GothicPlate_Gauntlets_John.fbx` | generated | `onboard_gear.py` `gothic_plate_gauntlets` | `ue5_sync_gear_catalog.py` import | derived | — |
| `ArtSource/Gear/GothicPlate/SKM_Gear_GothicPlate_Helm_John.fbx` | generated | `onboard_gear.py` `gothic_plate_helm` | `ue5_sync_gear_catalog.py` import | derived | — |
| `ArtSource/Gear/Headwear/SKM_Gear_KettleHelm_John.fbx` | generated | `onboard_gear.py` `kettle_helm` ($0 Blender crafted) | `ue5_sync_gear_catalog.py` import | own | — |
| `ArtSource/Gear/Headwear/SKM_Gear_FrontierHood_John.fbx` | generated | `onboard_gear.py` `frontier_hood` ($0 Blender crafted) | `ue5_sync_gear_catalog.py` import | own | — |
| `ArtSource/Gear/Headwear/SKM_Gear_PyroMaskHood_John.fbx` | generated | `onboard_gear.py` `pyro_mask_hood` ($0 Blender crafted) | `ue5_sync_gear_catalog.py` import | own | — |
| `ArtSource/Textures/Golden/GothicPlate/T_Ashen_GothicPlate_{D,N,ARM}.png` | generated | `tools/blender/bake_gothic_plate_clean.py` (2K Cycles Notch B PBR) | `ue5_sync_gear_catalog.py` → `/Game/Art/Gear/GothicPlate/Textures/` | derived | — |
| `ArtSource/Textures/Golden/GothicGauntlets/T_Ashen_GothicGauntlets_{D,N,ARM}.png` | generated | `tools/blender/bake_gothic_plate_clean.py` (2K Cycles Notch B PBR) | `ue5_sync_gear_catalog.py` → `/Game/Art/Gear/GothicPlate/Textures/` | derived | — |

All 8 source origins recorded on PC lane 2026-12-06. `MHC_JohnAshenSpire_Body.fbx` can be re-exported directly from UE5 `/Game/MetaHumans/JohnAshenSpire/MHC_JohnAshenSpire_Body` via Asset Actions → Export if needed.

---

## External Fab Vault (`D:\UE5\fabs\AshenFabVault`, Outside Git — 2026-12-07)

Strategy (Hayden 2026-12-07): stage raw Fab packs in the external UE 5.9 project `D:\UE5\fabs\AshenFabVault` (alongside `D:\UE5\fabs\GameAnimationSample` and `SlayAnimationSample`) so multi-GB bundles stay out of git; retarget/migrate only clean animations, VFX, and SFX into `e:\AshenSpire\Content/`. Tone stays **wide-spectrum grounded fantasy** (not grimdark-only — overly dark filler dropped).

### Purchased Packs ($37.96 total, Personal License — Installed in `AshenFabVault`)
| Pack | Price | Vault Folder | Role / Scope | URL |
|---|---|---|---|---|
| **Exouch — First Person Sword Animations** | **$13.99** | `SwordAnimationPack` | Core 1P `Arms1P` set: 63 UE5-retargeted clips (+114 UE4) — 6-dir slashes (`Start`/`LoopBody`/`Full`/`Hit`/`End`), 2 stabs, 2 block stances + 7 block-hit reacts, idle. | https://www.fab.com/listings/333eccba-538e-43f2-94d4-80e2294e1f6f |
| **AniBearlee — One-Handed Sword Action RPG Animation Pack** | **$18.99** | `KnightAnimation` | Core 3P Rival Climbers & co-op: 106 clips (35 curated clips retargeted onto `SK_Ashen_MetaHuman` via `tools/ue5_retarget_enemy_3p.py` → `/Game/Art/Animations/Enemy3P/`, compiled into `BS_Enemy3P_CombatLocomotion`, 14 `AM_Enemy3P_*` Montages & `ABP_Ashen_Enemy3P` via `tools/ue5_build_enemy_3p_anim_assets.py`). | https://www.fab.com/listings/2bf3c1bd-1660-4980-aa8b-3a570cf07e6d |
| **SoerGame — Sword Combat Animations** | **$2.49** *(sale)* | `SwordCombatAnimations` | 28 3P mocap sword clips (2 heavy/lunge clips retargeted onto `SK_Ashen_MetaHuman` via `tools/ue5_retarget_enemy_3p.py` → `/Game/Art/Animations/Enemy3P/A_Enemy3P_Soer_*`). | https://www.fab.com/listings/fc9d9ff0-457f-4726-8d2a-f6f0f7e38e4b |
| **SoerGame — Monsters Animations** | **$2.49** *(sale)* | `MonsterAnims` | 49 creature mocap clips on Epic Skeleton (26 base + 11 InPlace + 12 RootMotion — arm strikes, `HitTheGroundL/R` slams, bites, rips, screams, knockdowns). | https://www.fab.com/listings/0cacf99d-cff5-4c1c-9d99-e372da07435d |
| **cplomedia — Ultimate Medieval Weapons & Combat SFX** | **$2.49** *(sale)* | `cplomedia_UltimateMedievalWeapons` | 1,213 WAVs + 1,213 SoundCues (47 curated WAVs → 14 SoundCues migrated into `Content/Audio/Combat/Fab/`). | https://www.fab.com/listings/c8dd1b53-5dca-4dff-b91e-6f1af8e1a9c6 |

### Free Packs ($0 — Staged into `AshenFabVault` via UE 5.9 Fab MCP)
| Pack | Category / Scope | URL |
|---|---|---|
| **Motifect Locomotion Motion Pack** | 45 3P FBX clips (idle/walk/run/sprint/jump/crouch/climb/roll/dodge) | https://www.fab.com/listings/021d0450-017e-4262-8769-03953338dacc |
| **Motifect Combat Motion Pack** | 40 3P FBX clips (swings, stabs, kicks, blocks, hit reacts, knockdowns) | https://www.fab.com/listings/af87dd66-962e-4079-8e2e-6ec665818c90 |
| **Motifect Fantasy & Magic Motion Pack** | 40 3P FBX clips (spellcasting, staff/wand, summoning, charges) | https://www.fab.com/listings/b775c780-309f-4cd9-a3f1-e50f7c912b37 |
| **Motifect Daily Life Motion Pack** | 40 3P FBX clips (NPC sit, stand, talk, pickup, doors) | https://www.fab.com/listings/bea29cd8-b9ca-47d3-87d5-acc571c39735 |
| **Motifect Injured & Exhausted Motion Pack** | 30 3P FBX clips (limp, wounded, collapse, exhausted idles) | https://www.fab.com/listings/76ca1f84-1b3e-4b66-8157-c25002890676 |
| **Animaster Studio — Free Animation Pack** | 15 medieval RPG idles (sword, guard, blacksmith, bow, tavern, UE5) | https://www.fab.com/listings/542135c0-074c-4710-aab8-2accf3cacd03 |
| **Mega Spear Animation Pack** *(Infectedfury)* | 219 3P polearm/spear anims | https://www.fab.com/listings/a6f8de4a-b0a3-4b9b-8afc-bd6f1bf20bfa |
| **Dynamic Falling & Rolling Animation Pack** | 8 dodge/roll/recovery clips (MetaHuman/UE5) | https://www.fab.com/listings/68aca290-3b17-4acc-93f7-719d980f17f9 |
| **Animal Variety Pack** | Wolves / highland & dungeon fauna + anims | https://www.fab.com/listings/2dd7964c-a601-4264-a53d-465dcae1644c |
| **Quadruped Fantasy Creatures (Barghest)** | Quadruped beast enemy + anims (Ash Hound anim reference) | https://www.fab.com/listings/52d686b6-1180-4f26-901f-ce3c69a14767 |
| **Vefects Free Blood VFX** | Gore / hit blood Niagara VFX | https://www.fab.com/listings/e91427a9-d3dd-448e-96ce-357a7c233107 |
| **4K Blood Decals** | Floor / wall battle splatter, drip & pool decals (migrated into `Content/BloodDecals/`, demo map stripped) | https://www.fab.com/listings/a4ffffd4-faa8-4e50-9ccd-278f1e7ec45c |
| **CGHOW Sparks & Embers** | Parry sparks / torch embers VFX | https://www.fab.com/listings/48e20eb7-0812-4670-b206-44d3b5aa8a01 |
| **Game Animation Sample** *(Epic Games, pre-existing)* | 500+ AAA 3P locomotion/traversal clips (`D:\UE5\fabs\GameAnimationSample`) | https://www.fab.com/listings/880e319a-a59e-4ed2-b268-b32dac7fa016 |
| **80 CC0 Creature SFX** *(rubberduck, CC0 1.0 Public Domain)* | Raw creature vocal recordings (`scream_01/02`, `monster_01/04`) extracted into git-ignored `Saved/QA/VT2/cc0_goblin_sfx/audition_creatures/` and layered via `tools/build_vt2_sfx_pack.py` (with owned cplomedia WAVs exported via `tools/ue5_export_vt2_sfx_sources.py` to `Saved/QA/VT2/sfx_src/`) into `ArtSource/Audio/VT2/SFX_VT2_*.wav` → tracked `/Game/Audio/Combat/VT2/SFX_VT2_*.uasset` (clean clones reuse tracked `/Game/Audio/Combat/VT2/` SoundWaves automatically). | https://opengameart.org/content/80-cc0-creature-sfx |
