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

---

## Shortlisted Fab Packs (2026-12-07 — Pending Hayden Purchase / Import)

Strategy (Hayden 2026-12-07): **$35 budget (flexible)** focused on **animations + combat SFX** (since we can author meshes/enemies via Meshy/Blender/free packs). Test importing 1 free pack into UE 5.9 first (or migrate from a throwaway UE 5.8 project if Fab version-gates 5.9).

### Paid Anims + Combat SFX Shortlist (Personal License)
| Pack | Price | Specs / Role | URL |
|---|---|---|---|
| **Exouch — First Person Sword Animations** | **$13.99** | 60+ modular 1P slashes (6-dir), 2 stabs, hit-impacts, 2 block stances + 6 block-hit reacts (`Allows AI: Yes`, UE 5.0–5.8). Core 1P Split-Rig `Arms1P` set. | https://www.fab.com/listings/333eccba-538e-43f2-94d4-80e2294e1f6f |
| **AniBearlee — One-Handed Sword Action RPG Animation Pack** | **$18.99** | 106 3P anims (Guard Start/Loop/End, Parry, 4-way Hit Reacts, Groggy/Stagger, Stun, Fall, Revive, Death, 5-step combo, 10 skills, 10-dir walk/8-dir run, UE5 Manny IK Retargeter, `Allows AI: Yes`, UE 5.1–5.8). Core Rival Climbers + co-op 3P + humanoid enemies. | https://www.fab.com/listings/2bf3c1bd-1660-4980-aa8b-3a570cf07e6d |
| **Infectedfury — Kicking Animation Pack** *(optional top-up)* | **$9.99** | 134 anims (14 kicks + variations + hit reacts + Control Rig, Epic Skeleton, `Allows AI: Yes`, UE 5.1–5.8). Upgrades 1P 3P-leg `[Q]` Kick + Rival kicks. | https://www.fab.com/listings/224a081a-6cb9-4d4d-9aa7-4fb59d4e61ed |
| **cplomedia — Ultimate Medieval Weapons & Combat SFX** *(optional top-up)* | **$2.49** *(50% off)* | 1,000+ combat SFX (swings, steel clashes, armor hits, impacts, bows; UE 5.0–5.8). | https://www.fab.com/listings/c8dd1b53-5dca-4dff-b91e-6f1af8e1a9c6 |
| *(Fallback 3P alt)* **Bacengdu — Cool Sword Combat Animations V2** | **$13.99** | 91 anims native UE4+UE5 Manny (34 attacks, 24 get-hit, 32 loco, `Allows AI: Yes`, UE 5.1–5.8); listing omits guard/parry loops. | https://www.fab.com/listings/a9e7cf29-7976-4e5a-a776-a527c96fdacf |

### Free Dark-Fantasy Packs Shortlist ($0)
| Pack | Category | URL |
|---|---|---|
| **Shadow Knight Armor** | Dark-fantasy armor / Rival gear | https://www.fab.com/listings/397751e3-1ec5-4a76-b7e3-7850e4e1bbc2 |
| **Quadruped Fantasy Creatures (Barghest)** | Dark hound / beast enemy + anims | https://www.fab.com/listings/52d686b6-1180-4f26-901f-ce3c69a14767 |
| **Animal Variety Pack** | Wolves / dungeon fauna + anims | https://www.fab.com/listings/2dd7964c-a601-4264-a53d-465dcae1644c |
| **Human Skeleton** | Undead fodder base | https://www.fab.com/listings/b3b80a03-58b6-4125-b1ef-0b8508f12ed6 |
| **Infected NPC Sampler** | Gritty dungeon enemy base | https://www.fab.com/listings/ecc045e6-b9fa-40ad-94f1-122008a25e9b |
| **Free Animation Library** | General 3P animation supplement | https://www.fab.com/listings/481ef75b-892b-424f-a213-f1cc058c9c19 |
| **Dead Bodies Poses** | Dungeon corpse / storytelling poses | https://www.fab.com/listings/63ed216a-416f-4337-a2a9-0a3ba69aa6f2 |
| **Vefects Free Blood VFX** | Gore / hit blood Niagara VFX | https://www.fab.com/listings/e91427a9-d3dd-448e-96ce-357a7c233107 |
| **4K Blood Decals** | Floor / wall battle splatter decals | https://www.fab.com/listings/a4ffffd4-faa8-4e50-9ccd-278f1e7ec45c |
| **CGHOW Sparks & Embers** | Parry sparks / torch embers VFX | https://www.fab.com/listings/48e20eb7-0812-4670-b206-44d3b5aa8a01 |
| **Modern Monkey Sword SFX** | Free sword combat audio fallback | https://www.fab.com/listings/041c5773-f40e-4ae6-bb8b-8a3f36b20c27 |
| **Dark Ruins Megascans** *(UE 5.9)* | Gritty dungeon stone / ruins kit | https://www.fab.com/listings/836ed2f8-e2d6-49be-98d3-59d104bd351e |
