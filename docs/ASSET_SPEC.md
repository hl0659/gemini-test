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
- **Characters & Animation:**
  - Shared **UE5 Humanoid Skeleton** (`IK Retargeter`) for all humanoids (player arms, knights, bandits, NPCs) + reusable creature archetypes (quadruped, brute, caster).
  - Lethal dismemberment targets structured around Physics Asset breakable constraints + capped stump/severed limb meshes.

---

## 3. Quality Gates (Mandatory Before Entering Any Floor)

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
   - **Toolchain verified locally:** Blender 5.2 native headless video (`scene.render.image_settings.media_type = 'VIDEO'`, `ffmpeg.format = 'MPEG4'`, `ffmpeg.codec = 'H264'`) AND `ffmpeg` on PATH (`C:\Program Files\ffmpeg-2025-03-31-git-35c091f4b7-full_build\bin\ffmpeg.exe`) for stitching UE 5.8 Sequencer / `CaptureViewport` frames.
   - **Mandatory Blender → UE 5.8 Skeletal Export Rules:** Always convert scene to `scale_length = 0.01`, scale mesh/edit-bones/location-curves `100x` to cm (`apply_unit_scale = True`), and **explicitly restore `scene.render.fps = 60` (`fps_base = 1.0`) right before `export_scene.fbx`** (importing preview weapon FBXs silently resets Blender FPS to `24`!).

---

## 4. Hybrid Asset Sourcing & Meshy Token Ledger

- **Free Tier (Default for ~90% of world volume):**
  - **Fab / Quixel Megascans & Epic Free Dark-Fantasy/Medieval Packs:** Rocks, cliffs, foliage, rubble, base PBR materials, starter animations.
  - **Poly Haven / AmbientCG (CC0):** Tileable PBR surfaces & scanned clutter.
  - **Blender 5.2 (Parametric / Geometry Nodes / Trim Sheets):** Modular architecture, custom furniture kits, weapon variants, normalization & cleanup.
  - **UE5 Game Animation Sample + Mixamo:** Retargetable humanoid locomotion & combat bases.
- **Meshy Budget (Hero Assets Only — Always Concept-Image First!):**
  - **Starting Balance:** `~3,000 tokens`
  - **Spent:** `0 tokens`
  - **Remaining:** `~3,000 tokens`
  - **Rule:** Never spend Meshy credits on walls, floors, rocks, crates, or barrels. Reserve strictly for ornate silhouette-defining heroes (statues, altars, boss weapons/masks, carved focal furniture, monster sculpts) using **free concept image → user approval → `image_to_3d` → Blender cleanup**.

### Meshy Spend Log
| Date | Asset | Operation | Tokens | Notes |
|---|---|---|---|---|
| *(none yet)* | — | — | 0 | Starting budget ~3,000 tokens |
