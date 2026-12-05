# Stage 2 Pillar 3 — Visual & Pipeline Post-Mortem (Re-Evaluation Required)

> **Status:** **HOLD / NEEDS VISUAL RE-EVALUATION** (2026-12-04)  
> **Scope:** Captures root causes behind the visual disconnect in the first Pillar 3 pass (`Saved/QA/L_MiniDungeon_pillar3_qa_sheet.png`) and the pipeline rules needed before re-working Pillar 3 visuals.  
> **Note:** Underlying Pillar 3 C++ systems (`16/16` automation tests PASS — 5 enemy roles, 60 FPS exact-length clips, 3 Monster PhysicsAssets, parry glint tells, 20 MetaSounds, 8 Niagara VFX, Dynamic NavMesh parapet fix, and Rival `[X]` Class Soul-Shard absorption) remain intact and passing. This post-mortem is specifically about **visual fidelity, art pipeline choices, and QA verification**.

---

## 1. Visual Defects Observed in Direct Inspection

1. **Monsters read like smooth, uniform matte clay instead of the concept art:**
   - **Raw Meshy PBR maps are flat at the source:**
     - `*_metallic.png` is near-zero everywhere (`mean 0.0–0.3 / 255`), even on the Vault Guardian's iron armor and Troll shackles (`ARM.B * MetallicMax` stayed `~0.001` dielectric clay).
     - `*_roughness.png` is nearly constant (`0.61–0.69 ± 0.03` across the entire body) — fur, bone horns, wet snouts, leather straps, stone, and iron all shared one matte roughness.
     - `*_normal.png` is nearly flat (`std 5.0–6.5 / 255`), losing fine fur strands, pores, veins, and stone pitting.
     - `*_texture.png` is low-chroma dusty grey (`chroma 4.8–11.0 / 255`), dropping the concept's olive moss, scars, amber eyes, and Guardian ribcage ember core.
   - **Zero baked Ambient Occlusion (AO):** `pack_pbr.py` filled `ARM.R` with flat `255` (`1.0`, `std = 0.0`), making `M_AshenCharacter`'s `CreviceDarken` and `AOStrength` no-ops across muscles, ribs, fur clumps, and armor seams.
   - **UE5 shader over-correction:** Warm clay `AlbedoTint`s (`(0.56, 0.48, 0.40)` Troll, `(0.76, 0.66, 0.56)` Hound), crushed `AlbedoGain` (`0.19` Troll), and chalky `RoughnessBias` (`+0.28` → `~0.93` roughness) turned cool slate/ash creatures into flat tan putty under orange torchlight.
2. **Dungeon walls look off-white & floors look green:**
   - **Green floors:** `MI_Ashen_CryptFloor_Damp` (`MossStrength = 0.16`) and `MI_Ashen_CryptMossStone` (`0.42`) apply green `MossColor (0.055, 0.115, 0.032)` via upward-normal mask (`Normal.Z > 0.48`) across 100% of flat floors. Combined with low wet roughness (`0.18`) and yellow-orange torchlight, flagstones read visibly swamp/yellow-green.
   - **Off-white walls & arches:** `MI_Ashen_SunlitLimestone` (`AlbedoGain = 1.42`, `AlbedoTint = (1.0, 0.95, 0.86)`) literally pushes stone above 100% into chalky off-white; `MI_Ashen_CryptWall` / `MI_Ashen_StoneAshlar` (`AlbedoGain = 0.88–0.92`) blow out under 60–135 cd braziers + `min_ev = 0.25` auto-exposure.
   - **Nanite artifacts in headless `SceneCapture2D`:** Running `r.Nanite 1` in headless `SceneCapture2D` without waiting for Nanite page streaming produced jagged sawtooth triangle corruption on the Boss Vault pillars and doorway arches.
3. **Highland Troll weapon grip & pose:**
   - Meshy sculpted the Troll in an open-palm A-pose with no finger curl bones posed in Blender — the club shaft literally impaled straight through an open flat palm, while the blocky Forma maul clashed with the organic brute.
4. **Forma CSG used on organic character headgear / props:**
   - `SM_Gear_PyroMaskHood_01` (built via Forma `loft` + `box`) looked like a goofy blocky conehead/Lego bucket sitting atop shiny copper-tinted knight armor.
   - `SM_Prop_ClassSoulShard_01` read like a flat low-poly origami triangle; `SM_Gear_KnightCrest_01` looked like a glued-on fin; Rival Knight's shield blew out bright silver-white.
   - **Rule going forward:** Forma CSG is strictly for **rigid Gothic architecture & simple hard-surface props/blades**, never organic character hoods, sculpted helmets, or hero organic weapons.

---

## 2. Process Failure: `flash` Visual QA Blind Spot

- Relying exclusively on a lightweight `flash` subagent with a technical checklist ("weapon in frame?", "eyes visible?", "quadruped silhouette?") caused blatant art/taste failures (clay materials, green floor, off-white walls, club through open hand, goofy Pyromancer bucket) to receive `OVERALL: PASS`.
- **Corrective Rule for All Future Visual Polish Passes:**
  1. Final hero/milestone QA contact sheets MUST be inspected **directly by the lead frontier agent** (not rubber-stamped by `flash` alone) before handing off to the user.
  2. Every creature/hero QA check MUST compare the **UE5 render side-by-side against the approved concept art** for color palette, material separation (fur/skin/bone/stone/iron), crevice AO, and silhouette/grip fidelity.

---

## 3. New Opportunity Discovered: Meshy Auto-Segmented Low-Poly Pipeline

- User tested Meshy's automatic smart low-poly segmentation on the **Ash Hound** (`45` credits spent out of `100` free bonus credits), yielding 4 clean anatomical segments: **Head+Neck/Mane**, **Torso**, **Tail**, and **Legs**.
- **Recommended UE5 Integration Pattern (Best of Both Worlds):**
  - **While alive:** Weld border vertices into one seamless skinned `USkeletalMesh` while preserving Meshy's segments as **Vertex Groups / Bone Masks / Material Slots** → zero seam cracks during animation.
  - **On lethal dismembering blow:** Mask/hide the severed segment (`HideBoneByName` or slot mask), reveal a dark-crimson bone/flesh stump cap, and spawn the exact pre-split capped Meshy segment as a physics-simulated debris chunk (`SM_<Monster>_SeveredHead/Leg/Tail`) + `NS_Ashen_Blood_Hit`.

---

## 4. Recommended Re-Evaluation Order (When Ready)

1. **Dungeon Lighting & Material Baseline (`L_MiniDungeon`):** Remove the floor-wide green moss wash (`MossStrength = 0` on base flagstones, use localized moss decals/patches only), lower stone `AlbedoGain` (especially `MI_Ashen_SunlitLimestone` `1.42` → dark weathered stone), calibrate dark-fantasy exposure/torch balance, and verify in **live PIE** (not just headless `SceneCapture2D`).
2. **Prove Look-Dev + Dismemberment Bar on ONE Hero Creature First (Auto-Segmented Ash Hound):**
   - Bake real high-to-low **AO + Curvature/Cavity** maps in Blender (`$0`).
   - Re-derive multi-zone **Roughness / Metallic / Detail Normal** contrast + emissive eyes (`$0`, local CHORD / shader zone masks).
   - Wire Meshy's 4 auto-split segments into seamless intact skinning + lethal monster dismemberment.
   - Visually inspect side-by-side against `concept_ash_hound_v1.jpg` before touching any other creature.
3. **Rebuild/Upgrade Troll, Vault Guardian & Rival Climbers to Match the Proven Bar:**
   - Pose real curled fists around weapons (no open-palm impalement).
   - Replace goofy Forma character headgear (`SM_Gear_PyroMaskHood_01`) and blocky organic weapons (`SM_Weapon_TrollMaul_01`) with properly sculpted dark-fantasy meshes.
   - Restore Vault Guardian's dark metallic iron vs. mossy stone contrast and burning ribcage ember core.
