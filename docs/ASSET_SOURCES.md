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
| `ArtSource/Exports/Anims/A15_Winner/A_John_1P_Kick.fbx` | generated | `tools/blender/author_1p_winner.py` (Hybrid Winner) | `tools/ue5_import_1p_anims.py` → `/Game/Art/Animations/JohnAshenSpire/FirstPerson/A_John_1P_Kick` | derived | — |
| `ArtSource/Mutable/ClipHulls/SM_ClipHull_1PBodyMask.fbx` | generated | `tools/blender/build_mutable_clip_hulls.py --only SM_ClipHull_1PBodyMask` | `tools/ue5_sync_gear_catalog.py --mutable-only` → `/Game/Art/Gear/Mutable/ClipHulls/SM_ClipHull_1PBodyMask` (Split-Rig `Arms1P`) | derived | — |

All 8 source origins recorded on PC lane 2026-12-06. `MHC_JohnAshenSpire_Body.fbx` can be re-exported directly from UE5 `/Game/MetaHumans/JohnAshenSpire/MHC_JohnAshenSpire_Body` via Asset Actions → Export if needed.
