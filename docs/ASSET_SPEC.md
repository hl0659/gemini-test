# Ashen Spire — Asset Specification & Pipeline Standards

## 1. Visual Compass: Grounded Photorealistic Dark Fantasy (*Elden Ring* × *Demon's Souls* × *Dishonored 2*)
- **Silhouettes & Proportions (Authentic Historical Scale — No Cartoon Boxes):** Every piece of architecture, furniture, and weaponry must use grounded historical medieval proportions with genuine architectural mouldings, carved tracery, clustered shafts, and refined joinery—never 6-cube primitives and never chunky/cartoon stylized proportions or dark ink outlines.
- **Surface Style:** Grounded photorealistic dark-fantasy UE5 PBR—disciplined dark albedo value grouping, physically accurate roughness contrast (dry dusty limestone vs. damp mineral-streaked plinths vs. worn antique oak sheen vs. blackened forged iron & ground steel), natural crevice AO, and real wear. Avoid flat plastic shading, cartoon edge painting, or noisy uncalibrated scans.
- **Approved v2 Look-Dev Reference Plates:** Stored in `docs/concept/` (`concept_gothic_bay.jpg`, `concept_gothic_pew.jpg`, `concept_knight_arms.jpg`).
- **Asset Harmonization Rule:** Regardless of origin (Blender, Fab/Quixel, Poly Haven, or future hero sculpts), **all assets route through our shared UE5 Biome Master Material (`M_AshenMaster`)** so lighting response, grime/dampness grounding, saturation, and texel density stay unified under Lumen.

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
  - **Humanoids & Rival Climbers:** Standardize on **one clean canonical UE5 humanoid skeleton/body** (`AnimationScaled` retargeting, male & female proportion-compatible) so locomotion/combat animations and Physics Assets share cleanly. Achieve unmistakable *Ashen Spire* identity primarily through **rigid socket-mounted gear** (custom helms, iron masks, pauldrons, shields, cloaks, Forma weapons) + `M_AshenMaster` tint/wear parameters—avoiding repetitive per-mesh skin-weight surgery.
  - **Original Monsters & Beasts:** Design unmistakable dark-fantasy silhouettes via free concept images → user approval → Meshy `image_to_3d`, kept as **one cohesive single mesh** (never carved into 5 modular armor slots), rigged via auto-rigging (`RigAnything` / standard quadruped or brute archetype) and harmonized via `pack_pbr.py` + `M_AshenMaster`.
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
  - **Spent:** `105 tokens`
  - **Remaining:** `2,995 tokens`
  - **Rule:** Never spend Meshy credits on walls, floors, rocks, crates, or barrels. Reserve strictly for ornate silhouette-defining heroes (statues, altars, boss weapons/masks, carved focal furniture, monster sculpts) using **free concept image → user approval → `image_to_3d` → Blender cleanup**.

### Meshy Spend Log
| Date | Asset | Operation | Tokens | Notes |
|---|---|---|---|---|
| 2026-12-03 | Rival Climber Armor (`concept_enemy_knight_v1.jpg`) | `image_to_3d` (`meshy-7.1` `2k`, `meshy-7` PBR, `pose_mode=a-pose`) | 35 | `task_id=01a23af5-c7af-711b-b307-14a276ec4a32`; `request_id=7f4c92a1-d83e-4b67-9c12-e8a405f319d6`; extracted to `ArtSource/Meshy/enemy_knight_v1/` |
| 2026-12-03 | FP Knight Gauntlet (`concept_fp_gauntlet_v1.jpg`) | `image_to_3d` (`meshy-7.1` `2k`, `meshy-7` PBR) | 35 | `task_id=01a23af5-d0ea-7105-b699-54f2a0196745`; `request_id=3b9e61d4-72c0-4f8a-a5e7-1d6390b842f1`; extracted to `ArtSource/Meshy/fp_gauntlet_v1/` |
| 2026-12-03 | Gothic Heater Shield (`concept_heater_shield_v1.jpg`) | `image_to_3d` (`meshy-7.1` `2k`, `meshy-7` PBR) | 35 | `task_id=01a23af5-d821-7300-b5db-980de80cb4b6`; `request_id=c82a47f9-51b3-49d6-8e04-7a3b62d9e518`; balance verified via `get_balance`: `2,995`; extracted to `ArtSource/Meshy/heater_shield_v1/` |
