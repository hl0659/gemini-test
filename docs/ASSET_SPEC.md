# Ashen Spire — Asset Specification & Pipeline Standards

## 1. Visual Compass: Grounded Photorealistic Fantasy Across Biomes (*Elden Ring* × *Skyrim* × *Demon's Souls* × *Dishonored 2*)
- **Wide Fantasy Tonal Spectrum:** The 100-floor megastructure is *not* monochrome gothic gloom. Floor 1's overworld is a sun-dappled, overgrown frontier & ruined highland (*Limgrave / Skyrim* rolling hills, warm outlying village, mossy stone ruins, Spire City hugging the dark monolith) contrasted sharply against grim crypts, outer dungeons, and darker deep floors. Grounded photorealism holds the whole spectrum together.
- **Silhouettes & Proportions (Authentic Historical Scale — No Cartoon Boxes):** Every piece of architecture, furniture, and weaponry must use grounded historical proportions with genuine architectural mouldings, carved tracery, clustered shafts, and refined joinery—never 6-cube primitives and never chunky/cartoon stylized proportions or dark ink outlines.
- **Surface Style:** Grounded naturalistic UE5 PBR calibrated per biome—accurate albedo ranges for both sunlit limestone/moss/timber/cloth and grim forged iron/catacomb ashlar, physically accurate roughness contrast (dry dusty limestone vs. damp mineral-streaked plinths vs. worn antique oak sheen vs. blackened forged iron & ground steel), natural crevice AO, and real wear. Avoid flat plastic shading, cartoon edge painting, or noisy uncalibrated scans.
- **Approved v2 Look-Dev Reference Plates:** Stored in `docs/concept/` (`concept_gothic_bay.jpg`, `concept_gothic_pew.jpg`, `concept_knight_arms.jpg`) — serving as the visual bar for crypts, Spire interiors, and heavy Knight plate.
- **Asset Harmonization & Biome Weathering Rule:** Regardless of origin (Blender, Forma, Fab/Quixel, Poly Haven, or hero sculpts), **all assets route through our shared UE5 Biome Master Material (`M_AshenMaster`)** with biome-weathering parameters (moss/vines, soot, frost, dampness, saturation/value grounding) so the immutable Central Spire and modular kits harmonize cleanly under Lumen on any floor.

---

## 2. UE 5.8 Technical Asset Rules

- **Units & Scale:** `1 Unreal Unit = 1 cm` (Blender set to Metric, Unit Scale `0.01`, or clean FBX/glTF scale export verified at 1:1 in UE5).
  - Human Eye Height: `168 cm` | Doorway Opening: `140 cm W × 260 cm H` | Wall Grid Module: `400 cm W × 400 cm H` (or `600 cm H` for gothic interiors).
- **Pivots:**
  - Props/Furniture: **Bottom-Center (`Z = 0` at floor contact)** so props never float or sink.
  - Modular Architecture: **Bottom-Corner Grid Snap** aligned to 100cm/200cm/400cm increments.
  - Weapons: **Grip Center** aligned to hand socket forward axis (`+X` forward, `+Z` up).
- **Geometry & Nanite:**
  - Enable **Nanite** on static architecture, rocks, and hero props.
  - Explicit **Weighted Normals** / smooth-by-angle shading cleanly set; realistic micro-bevels (`0.4–1.0 cm` natural masonry/carpentry chamfers + normal map detail—never razor-sharp 0mm CG edges and never chunky cartoon 3cm bars).
  - Provide clean simplified collision hulls (`UCX_<MeshName>_01`) for all playable geometry.
- **Characters & Animation (Sustainable Original Art Policy):**
  - **Avoid Both Extremes:** Never settle for generic "asset-flip dog" enemies, and never write 70 KB bespoke Python geometry-slicing scripts for every new character or monster.
  - **First-Person Arms (Modular Sleeves & Gauntlets):** Keep `SKM_FP_KnightArms` as the heavy Knight benchmark, while structuring Stage 2+ canonical FP arms to swap sleeve/gauntlet meshes cleanly (bare/village cloth → recruit leather → mage wraps → Knight plate) so the Prologue and Multi-Class Relic builds never feel locked into heavy plate.
  - **Rival Climbers (Rare, High-Stakes Humanoids):** Standardize on **one clean canonical UE5 humanoid skeleton/body** (`AnimationScaled` retargeting, male & female proportion-compatible) so locomotion/combat animations and Physics Assets share cleanly. Because Rival Climbers carry real class kits (and killing a carrier is one of the routes to claim a specialization per `docs/SCOPE_DECISIONS.md`), give each Rival distinct class readability through **real shared player gear** (`AGENTS.md` rule 5) + `M_AshenMaster` tint/wear parameters.
  - **Floor-Native Monsters & Beasts (Primary Dungeon Foes):** Design unmistakable original silhouettes matching each floor's biome (e.g., Floor 1 highland/crypt beasts & swarmers) via free concept images → user approval → Meshy `image_to_3d`, kept as **one cohesive single mesh** (never carved into 5 modular armor slots), rigged via auto-rigging (`RigAnything` / standard quadruped or brute archetype) and harmonized via `pack_pbr.py` + `M_AshenMaster`.
  - **Lethal Dismemberment:** Structured around Physics Asset `TermBodiesBelow` / constraint-break + `HideBoneByName` + spawned severed static meshes where appropriate.

---

## 3. Quality Gates (Stage-Gated: Stage 2+ Shipping Assets Only)

> **Stage 1 `[FEEL / GREYBOX]` Exception:** During Stage 1 gameplay/feel prototyping, fast proxy meshes, untextured blockouts, and reused skeletal placeholders are **encouraged** so mechanics and loops can be tested in minutes. The strict gates below apply only when graduating assets into **Stage 2+ `[VISUAL POLISH]`** and real playable maps.

1. **Blender Normalization Gate:**
   - Checks cm scale, pivot origin, normals, UV channels, material slot names, and collision hulls.
   - Renders a **clay + shaded 3/4 turnaround preview** for visual inspection (catch boxy geometry or broken UVs before export).
2. **UE5 Look-Dev Gallery Map:**
   - Neutral + dark-fantasy gothic lighting test room.
   - Verify scale next to a 180cm human reference mannequin, roughness under Lumen lighting, and floor contact grounding with decals.
3. **MP4 Video Motion Review Gate (Mandatory for Animations & Overnight `/goal` Runs):**
   - Never approve animations from static thumbnails alone. Render a real-time **60 FPS split-screen H.264 `.mp4`** review reel and watch it directly via `read_file` before importing into UE 5.8:
     - **Left panel:** Exact `92°` horizontal FOV First-Person camera with crosshair, real attached weapons/shield, and phase labels (`WINDUP` / `ACTIVE` / `RECOVERY`).
     - **Right panel:** Side or 3/4 view to verify arm extension, torso reach, distance from body, and weapon edge alignment.
   - **Toolchain verified locally:** Blender 5.2 native headless video (`scene.render.image_settings.media_type = 'VIDEO'`, `ffmpeg.format = 'MPEG4'`, `ffmpeg.codec = 'H264'`) AND `ffmpeg` on PATH (`C:\Program Files\ffmpeg-2025-03-31-git-35c091f4b7-full_build\bin\ffmpeg.exe`) for stitching UE 5.8 Sequencer / `CaptureViewport` frames. Reusable FP reel renderer lives at `tools/blender/render_fp_motion_reel.py` (invoked automatically by `build_fp_knight_arms_anims.py` with `--reel-out`, `--pass-label`, `--skip-export`).
   - **Mandatory Blender → UE 5.8 Skeletal Export Rules:** Always convert scene to `scale_length = 0.01`, scale mesh/edit-bones/location-curves `100x` to cm (`apply_unit_scale = True`), and **explicitly restore `scene.render.fps = 60` (`fps_base = 1.0`) right before `export_scene.fbx`** (importing preview weapon FBXs silently resets Blender FPS to `24`!).

---

## 4. Hybrid Asset Sourcing & Meshy Token Ledger

- **Free Tier (Default for ~90% of world volume):**
  - **Forma (`forma-3d` CLI, `tools/forma/` — Default for Hard-Surface Static Assets):** Modular Gothic architecture, dungeon room tiles, furniture, props, and weapons authored in declarative `Forma-Pipe` (`units("cm")`, `smooth(weighted=true)`, `unwrap(angle=45)`, named `MI_Ashen_*` slots, `.glb` export) and imported cleanly into UE 5.8 via `tools/forma/import_forma_to_ue5.py` (~3.5× fewer tokens & ~15–60× faster than `bpy`). Pair with `tools/pipeline/make_ucx.py` (SIGGRAPH **CoACD**) for automatic concavity-preserving `UCX_*` collision hulls.
  - **Material Maker MCP (`material-maker` v0.11.0, `ArtSource/MaterialMaker/`) + `tools/pipeline/pack_pbr.py`:** Headless `.ptex` procedural PBR & Gothic trim sheets (plus 55-material cookbook), normalized via `pack_pbr.py` (DirectX normal `-Y` flip, `ARM` channel packing, dark-fantasy Lumen albedo ceiling) before importing into `M_AshenMaster`.
  - **Blender 5.2 + `tools/blender/lib/` (Skeletal Rigs, Animations & Organic Cleanup):** Mandatory for armatures, rigid plate-armor binding (`rigid_armor.py`), canonical 60 FPS FBX exports (`ue5_fbx_export.py`), mounted socket previews (`socket_preview.py` verified against `tools/pipeline/socket_contract.json`), `.mp4` Motion Review Reels, and splitting/normalizing Meshy hero sculpts into modular slots.
  - **Fab / Quixel Megascans & Epic Free Dark-Fantasy/Medieval Packs:** Rocks, cliffs, foliage, rubble, base PBR materials, starter animations.
  - **Poly Haven / AmbientCG (CC0 via `tools/pipeline/fetch_cc0.py`):** Zero-auth CLI fetcher for tileable PBR surfaces & HDRIs.
  - **UE5 Game Animation Sample + Mixamo:** Retargetable humanoid locomotion & combat bases.
- **Meshy Budget (Hero Assets Only — Always Concept-Image First!):**
  - **Starting Balance:** `3,100 tokens`
  - **Spent:** `279 tokens`
  - **Remaining:** `2,821 tokens` (live plan balance verified via `get_balance`: `2,926` after 35-credit Gambeson)
  - **Rule:** Never spend Meshy credits on walls, floors, rocks, crates, or barrels. Reserve strictly for ornate silhouette-defining heroes (statues, altars, boss weapons/masks, carved focal furniture, monster sculpts) using **free concept image → user approval → `image_to_3d` → Blender cleanup**.

### Meshy Spend Log
| Date | Asset | Operation | Tokens | Notes |
|---|---|---|---|---|
| 2026-12-03 | Rival Climber Armor (`concept_enemy_knight_v1.jpg`) | `image_to_3d` (`meshy-7.1` `2k`, `meshy-7` PBR, `pose_mode=a-pose`) | 35 | `task_id=01a23af5-c7af-711b-b307-14a276ec4a32`; `request_id=7f4c92a1-d83e-4b67-9c12-e8a405f319d6`; extracted to `ArtSource/Meshy/enemy_knight_v1/` |
| 2026-12-03 | FP Knight Gauntlet (`concept_fp_gauntlet_v1.jpg`) | `image_to_3d` (`meshy-7.1` `2k`, `meshy-7` PBR) | 35 | `task_id=01a23af5-d0ea-7105-b699-54f2a0196745`; `request_id=3b9e61d4-72c0-4f8a-a5e7-1d6390b842f1`; extracted to `ArtSource/Meshy/fp_gauntlet_v1/` |
| 2026-12-03 | Gothic Heater Shield (`concept_heater_shield_v1.jpg`) | `image_to_3d` (`meshy-7.1` `2k`, `meshy-7` PBR) | 35 | `task_id=01a23af5-d821-7300-b5db-980de80cb4b6`; `request_id=c82a47f9-51b3-49d6-8e04-7a3b62d9e518`; balance verified via `get_balance`: `2,995`; extracted to `ArtSource/Meshy/heater_shield_v1/` |
| 2026-12-04 | Floor 1 Ash Hound (`concept_ash_hound_v1.jpg`) | `image_to_3d` (`meshy-7.1` `2k`, `meshy-7` PBR) | 35 | `task_id=01a23fa5-d050-7576-aaee-044c81df7c3b`; `request_id=c4e91f82-6b37-4d19-9a4e-52f8b0c71e34`; Floor 1 Pack Swarmer |
| 2026-12-04 | Floor 1 Highland Troll (`concept_highland_troll_v1.jpg`) | `image_to_3d` (`meshy-7.1` `2k`, `meshy-7` PBR, `pose_mode=a-pose`) | 35 | `task_id=01a23fa5-d9bf-7252-9dd1-5e2996e2f2dc`; `request_id=7d2b8a51-3e94-4f6c-8b12-94a1e7d30c68`; Floor 1 Heavy Brute |
| 2026-12-04 | Floor 1 Cairn Vault Guardian (`concept_vault_guardian_v1.jpg`) | `image_to_3d` (`meshy-7.1` `2k`, `meshy-7` PBR, `pose_mode=a-pose`) | 35 | `task_id=01a23fa5-e41b-70c5-8634-0e800b80253e`; `request_id=e91a4c67-8f23-4b58-a73d-61c5f9e284b9`; Floor 1 Dungeon Mini-Boss |
| 2026-12-04 | Highland Troll Rigging & Anims Benchmark | `remesh_model` (5) + `check_rigging` (1) + `rig_model` Mixamo biped (5) + `animate_model` × 2 (`Attack`, `Chest Pound Taunt`) (6) | 17 | User approved; downloaded to `ArtSource/Meshy/RigTest/Troll/` |
| 2026-12-04 | Ash Hound Rigging & Anims Benchmark | `remesh_model` (5) + `check_rigging` (1) + `rig_model` quadruped (5) + `animate_model` × 2 (`Wolf-Idle02`, `Wolf-Jump-Start`) (6) | 17 | User approved; downloaded to `ArtSource/Meshy/RigTest/Hound/` |
| 2026-12-05 | Frontier Sellsword Quilted Gambeson (`concept_starter_gambeson_crop_v1.png`) | `image_to_3d` (`meshy-7.1` `2k`, `meshy-7` `2k` PBR) | 35 | `task_id=01a245b1-efc9-710f-acf9-045428de1d4b`; `request_id=9c4e7b18-63d2-4f91-a805-2d71e9b4c63a`; Step 3 A/B test vs ROG Fab; extracted to `ArtSource/Meshy/starter_gambeson_v1/` |

---

## 5. Canonical Modular Character, Armor & Weapon Foundation (Zero Code Hacks)

Every plug-and-play RPG armor piece, weapon, shield, and scabbard MUST obey this 5-pillar contract before entering UE 5.9:

1. **Canonical Master Mannequin (`ArtSource/Characters/MasterRig/Ashen_MasterMale_Mannequin.blend`):**
   - Single immutable reference body (`MHC_JohnAshenSpire_Body`, `193.0 cm`, `SK_Ashen_MetaHuman` 342-bone rig) with 4 built-in stress poses (A-Pose, Armed Guard + 30-finger grips, Closed Fist + Overhead Arms, Deep Stride/Crouch) and 3 radial clearance envelopes:
     - **Layer 1 (`+4 mm`):** Under-layers (Gambesons, Tunics, Trousers, Wrist/Calf Tuck Zones).
     - **Layer 2 (`+10 mm`):** Outer gear (Gloves/Gauntlets, Boots/Greaves, Plate Cuirass, Waist Belt).
     - **Layer 3 (`+18 mm`):** Over-layers (Pauldrons, Cloaks).
   - **"No Rubber Steel" Skinning Rule:** Soft fabrics take smooth Master Mannequin body-transferred weights; rigid islands (boot soles/heels, gauntlets, plate pauldrons, cuirasses, buckles) MUST use hard 1–2 bone rigid weights.
2. **Universal Anatomical Seam Rules ("Outer Owns the Seam; Inner Tucks"):**
   - **Collar Seam (`Z >= 1.545 m`):** Chest collars rise cleanly to the standardized `neck_01` line so bare trapezius/shoulder skin never pokes out.
   - **Wrist Seam (`9 cm` proximal to `hand_l/r`):** Long sleeves taper cleanly to Layer 1 (`+3–4 mm`) inside the wrist zone (or carry a standard `Tuck_Wrist` morph/deform); Gloves sit at Layer 2 (`+10 mm`) and slide over any sleeve cleanly.
   - **Calf Seam (`Z = 0.395 m`):** Trousers taper/tuck to Layer 1 below the knee whenever any Boots are equipped.
   - **Waist Plane (`Z = 1.020 m`):** Standardized belt elevation where belts, pouches, and scabbard frogs anchor without floating.
   - **Reusable Body Visibility Mask Zones:** Base skin is hidden via standardized anatomical zones (`Torso`, `NeckCollar`, `UpperArm`, `Forearm`, `Hands`, `Pelvis`, `Thighs`, `Calves`, `Feet`)—never bespoke per-shirt ClipHull hacks.
3. **Grip Archetypes & Single-Source Socket Contract (`tools/pipeline/socket_contract.json` + `tools/ue5_apply_socket_contract.py`):**
   - **1H Primary (`weapon_r_socket` on `hand_r`):** Origin `(0,0,0)` = primary right-hand grip center, `+Z` = blade/shaft tip, `+X` = striking edge, crossguard/head base `>= +7.5 cm`.
   - **2H Weapons:** Same `(0,0,0)` primary grip on `weapon_r_socket` + mesh-authored `Grip_Offhand` socket for 2-Bone Hand IK.
   - **Strapped Forearm Shields (`shield_l_socket` on `lowerarm_l`):** Author at true 1:1 cm scale (`Scale = 1.0`, zero C++ scale overrides). Origin `(0,0,0)` = central hand-grip handle center; smooth curved forearm strap at `X = -15.5 cm` (mid-forearm, clear of wrist/glove cuff); front face `+Y` in Blender (`-Y` in UE5 → outward along `+lowerarm_l.Z`).
   - **Center-Grip Shields (`shield_hand_l_socket` on `hand_l`):** Bucklers & round shields (zero forearm strap).
   - **Hip Scabbards (`scabbard_hip_l` on `pelvis`):** Origin `(0,0,0)` = belt-frog anchor at waist belt, swept backward behind left thigh cleanly clear of resting left hand.
4. **Data-Driven UE 5.9 Mutable (`DT_AshenGear`) & World-Drop Pairing:**
   - Gear slots are driven from a DataTable (`DT_AshenGear` → Mutable Table/Groups) declaring `Slot`, `EquippedSKM`, `WorldDropSM`, `CoveredBodyZones[]`, and `TuckTargets[]`—zero hardcoded item paths in C++.
5. **Two-Stage Gate:** Every gear/weapon piece passes a fast Blender posed close-up check on `Ashen_MasterMale_Mannequin.blend` *before* UE5 import, then passes UE5 DX12 Unbiased Blind Visual Critic (`prep_visual_audit.py verify`, `blockers=0`).
