# Ashen Spire — Asset Specification & Pipeline Standards

## 1. Visual Compass: Elden Ring × Dishonored
- **Silhouettes (No Low-Poly Boxes):** Every piece of architecture and furniture must have real beveled profiles, chunky carved proportions, and organic wear/damage variants. Never ship raw 6-cube primitives.
- **Surface Style:** Painterly-controlled dark realism—clean albedo value grouping, strong roughness contrast (damp slate vs. matte ash vs. worn brass/iron), baked crevice AO & edge wear. Avoid noisy, high-frequency raw photogrammetry static.
- **Asset Harmonization Rule:** Regardless of origin (Blender, Fab/Quixel, Poly Haven, Meshy), **all assets route through our shared UE5 Biome Master Materials** (or Blender albedo/roughness normalization) so lighting response, saturation, and texel density stay unified.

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
  - Explicit **Weighted Normals** / hard-edge shading cleanly baked; bevels sized to read at gameplay distance (minimum `1.5–3 cm` chamfer on furniture/masonry edges, never invisible `8mm` bevels).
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
