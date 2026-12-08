# Ashen Spire — Art Direction & Asset Standards

Visual targets, Floor 1 color/value contract, asset rules, quality gates and the Meshy ledger. Engine/Blender export
gotchas live in `docs/CODEBASE_MAP.md`. Sockets: `tools/pipeline/socket_contract.json` only. Gear:
`Config/Equipment/GearCatalog.json` only (`AGENTS.md` rule 7). Nothing visual is approved until Hayden says so in PIE.

## 1. Visual compass
- **Grounded photorealistic fantasy across biomes** (*Elden Ring* × *Skyrim* × *Demon's Souls* × *Dishonored 2*).
  Not monochrome gothic gloom: Floor 1's overworld is a sun-dappled overgrown frontier and ruined highland, contrasted
  against grim crypts, outer dungeons and darker deep floors.
- **Authentic historical proportions:** real mouldings, tracery, clustered shafts, joinery. Never 6-cube primitives,
  chunky cartoon proportions or ink outlines.
- **Surfaces:** naturalistic PBR calibrated per biome, real roughness contrast, natural crevice AO and wear. No flat
  plastic shading, cartoon edge painting or noisy uncalibrated scans.
- **Reference plates:** `docs/concept/` (`concept_gothic_bay.jpg`, `concept_gothic_pew.jpg`, `concept_knight_arms.jpg`).
- **Harmonization:** every asset (Blender, Forma, Fab/Quixel, Poly Haven, hero sculpts) routes through `M_AshenMaster`
  biome-weathering parameters (moss, soot, frost, dampness, saturation/value grounding).

## 2. Floor 1 color & value (two layers)
Numbers live in `Config/LookDev/Floor1_ArtDirection_Presets.json` (Layer 1 anchors + the four mood presets), loaded and
saved live by `AAshenLookDevRig`. This section is the intent; the JSON is the value.

**Layer 1 — asset truth.** Every surface stays in real-world albedo/roughness bands under neutral 6500K light; assets
are never "dungeon-painted" to look moody.

| Material class | sRGB albedo | Role |
|---|---|---|
| Forged steel / knight plate | `#484E56`–`#707882` | Hero weapons and plate; never crushed black, never mirror chrome. |
| Wrought / blackened iron | `#292C30`–`#42464C` | Sconces, bars, hardware; darker and rougher than steel so blades read. |
| Aged bronze / brass | `#574832`–`#806A49` | Boss/trim, hilt guards; warm firelight without cartoon gold. |
| Highland slate / masonry | `#3A3E44`–`#61666B` | Ruins, Spire City stone; cool slate with warm lichen/dust variation. |
| Subterranean damp stone | `#262A2F`–`#42464B` | Crypt walls; floor-wicking dampness drops roughness for torch streaks. |
| Weathered timber / oak | `#332922`–`#5C4A3B` | Beams, crates, shafts; bridges cool stone and warm fire. |
| Worn leather / hide | `#29211B`–`#4D3D30` | Straps, boots, scabbards; satin sheen on rubbed edges vs. matte cloth. |
| Highland turf / moss | `#2E3826`–`#565E3F` | Muted olive, heather, sage; no neon grass green. |
| Woven cloth / linen | `#383A3E`–`#8A8478` | Max `0.54` sRGB (never pure white); accents stay weathered. |
| Creature tissue / hide / bone | `#302C28`–`#6E6659` | `0.19–0.43` sRGB, sat ≤ 0.35, rough `0.42–0.88`; real crevice AO (not in JSON yet). |

- **Motivated lights (guideline):** prefer diegetic sources (torches, braziers, lanterns, spell glow, sky-shafts);
  subtle fill is allowed when combat readability needs it.
- **Architecture recedes, combatants pop:** background 18–36% screen luminance in torch pools (28–55% overland).
- **No crushed/blown albedo:** dielectrics within `0.08–0.72` sRGB; steel ≥ `0.24`, blackened iron ≥ `0.16`.
- **ACES clipping budget:** non-emissive highlight clipping ≤ 0.5% (only flame cores and parry sparks may clip).

**Layer 2 — lighting moods.** Shared DNA: cool slate-blue shadow (7200–9500K) vs. sparse warm fire/low sun (1950–3600K).

| Preset id | Feel |
|---|---|
| `Floor1_MoodA_HighlandOverland` | Crisp overcast-break late afternoon; vast, weathered, never candy-saturated; torches subdued. |
| `Floor1_MoodA_VillageDusk` | Cobalt-slate twilight over stone and timber; warm hearth/torch pools beckon safety. |
| `Floor1_MoodB_SubterraneanDungeon` | Default in `L_DungeonGym`. Torch-only, damp, claustrophobic; real darkness where Sight/Perception matter. |
| `Floor1_Neutral_6500K` | Ungraded calibration; albedo/roughness errors can't hide behind fog or grading. |

**Live look-dev:** open `/Game/Maps/L_DungeonGym`, PIE, `F6`/`L` toggles the panel; switch moods, warp
(Chamber/Corridor/Neutral Studio), freeze Rival AI, dial values, `Save JSON` (timestamped backups in `Saved/LookDev/`).

## 3. Technical asset rules (UE 5.9)
- **Scale:** 1 UU = 1 cm. Eye height 168 cm; doorway 140 × 260 cm; wall module 400 × 400 cm (600 cm gothic interiors).
- **Pivots:** props bottom-center (Z = 0 at floor contact); modular architecture bottom-corner on 100/200/400 cm grid;
  weapons at grip center per `socket_contract.json`.
- **Geometry:** Nanite on static architecture, rocks and hero props (exceptions in `docs/CODEBASE_MAP.md` gotchas);
  weighted normals; 0.4–1.0 cm natural micro-bevels; `UCX_<Mesh>_NN` collision on all playable geometry.
- **Characters:** one canonical humanoid skeleton/body for Rival Climbers, distinguished by real shared player gear +
  `M_AshenMaster` tint/wear (`AGENTS.md` rule 5). Floor-native monsters: original biome silhouettes via free concept →
  Hayden approval → Meshy `image_to_3d`, one cohesive mesh, auto-rigged, harmonized via `pack_pbr.py`. Never generic
  asset-flip enemies; never 70 KB bespoke geometry-slicing scripts per character. Dismemberment design:
  `docs/research/DISMEMBERMENT_RESEARCH.md`.

## 4. Modular gear foundation
1. **Master mannequin** `ArtSource/Characters/MasterRig/Ashen_MasterMale_Mannequin.blend`: John
   (`MHC_JohnAshenSpire_Body`, 193 cm, `SK_Ashen_MetaHuman`), 4 stress poses, clearance layers +4 mm (under-layers),
   +10 mm (gloves, boots, cuirass, belt), +18 mm (pauldrons, cloaks). **No rubber steel:** soft fabric takes body
   weights; rigid islands (soles, gauntlets, plates, buckles) take hard 1–2 bone weights.
2. **Seams — outer owns the seam, inner tucks:** collar Z ≥ 1.545 m to `neck_01`; wrist 9 cm proximal to `hand_l/r`
   (sleeves taper to +3–4 mm, gloves at +10 mm over them); calf Z = 0.395 m (trousers tuck when boots equipped); waist
   Z = 1.020 m (belts, pouches, scabbard frogs). Skin hidden by standard zones (`Torso`, `NeckCollar`, `UpperArm`,
   `Forearm`, `Hands`, `Pelvis`, `Thighs`, `Calves`, `Feet`), never per-shirt hacks.
3. **Grip archetypes** (values in `socket_contract.json`): 1H on `weapon_r_socket`; 2H adds mesh `Grip_Offhand` for hand
   IK; strapped forearm shields on `shield_l_socket` at 1:1 scale; center-grip shields on `shield_hand_l_socket`; hip
   scabbards on `scabbard_hip_l`.
4. **Data-driven Mutable:** `DT_AshenGear` rows declare `Slot`, `EquippedSKM`, `WorldDropSM`, `CoveredBodyZones[]`,
   `TuckTargets[]`; no hardcoded item paths in C++.

## 5. Quality gates (shipping assets; greybox proxies are fine while testing feel)
1. **Blender normalization gate** (`tools/blender/ashen_normalize_qa.py`): cm scale, pivot, normals, UVs, material
   slot names, `UCX_*`; clay + shaded 3/4 turnaround sheet.
2. **Gear close-up on the master mannequin** before UE import; then `tools/pipeline/prep_visual_audit.py verify`
   (`blockers=0`) receipt and real-PIE evidence per `AGENTS.md` visual rules.
3. **UE look-dev check:** neutral + game lighting, scale next to a 180 cm reference, roughness under Lumen, grounding.
4. **Motion review:** never judge animation from stills. 60 FPS split-screen MP4 (left: 92° FOV 1P camera with real
   weapon and WINDUP/ACTIVE/RECOVERY labels; right: side or 3/4 view) via `tools/blender/render_fp_motion_reel.py`.
   `ffmpeg` must be on `PATH`.

## 6. Sourcing & Meshy budget
- **Free tier (~90% of volume):** Forma (`tools/forma/`, default for hard-surface) + `tools/pipeline/make_ucx.py`;
  Material Maker + `pack_pbr.py`; Blender + `tools/blender/lib/` for rigs/anims/cleanup; Fab/Quixel free packs; Poly
  Haven/AmbientCG via `fetch_cc0.py`; UE Game Animation Sample + Mixamo bases.
- **Meshy (hero assets only, concept image first, Hayden approves spend):** never on walls, floors, rocks, crates or
  barrels. Starting balance 3,100; logged spend 314; live `get_balance` 2,946 prior to Floor 1 Goblin (35 cr → ~2,911).

| Date | Asset | Operation | Tokens | Notes |
|---|---|---|---|---|
| 2026-12-03 | Rival Climber Armor (`concept_enemy_knight_v1.jpg`) | `image_to_3d` (`meshy-7.1` 2k, `meshy-7` PBR, a-pose) | 35 | `task_id=01a23af5-c7af-711b-b307-14a276ec4a32`; `request_id=7f4c92a1-d83e-4b67-9c12-e8a405f319d6`; `ArtSource/Meshy/enemy_knight_v1/` |
| 2026-12-03 | FP Knight Gauntlet (`concept_fp_gauntlet_v1.jpg`) | `image_to_3d` (`meshy-7.1` 2k, `meshy-7` PBR) | 35 | `task_id=01a23af5-d0ea-7105-b699-54f2a0196745`; `request_id=3b9e61d4-72c0-4f8a-a5e7-1d6390b842f1`; `ArtSource/Meshy/fp_gauntlet_v1/` |
| 2026-12-03 | Gothic Heater Shield (`concept_heater_shield_v1.jpg`) | `image_to_3d` (`meshy-7.1` 2k, `meshy-7` PBR) | 35 | `task_id=01a23af5-d821-7300-b5db-980de80cb4b6`; `request_id=c82a47f9-51b3-49d6-8e04-7a3b62d9e518`; balance 2,995; `ArtSource/Meshy/heater_shield_v1/` |
| 2026-12-04 | Floor 1 Ash Hound (`concept_ash_hound_v1.jpg`) | `image_to_3d` (`meshy-7.1` 2k, `meshy-7` PBR) | 35 | `task_id=01a23fa5-d050-7576-aaee-044c81df7c3b`; `request_id=c4e91f82-6b37-4d19-9a4e-52f8b0c71e34`; pack swarmer |
| 2026-12-04 | Floor 1 Highland Troll (`concept_highland_troll_v1.jpg`) | `image_to_3d` (`meshy-7.1` 2k, `meshy-7` PBR, a-pose) | 35 | `task_id=01a23fa5-d9bf-7252-9dd1-5e2996e2f2dc`; `request_id=7d2b8a51-3e94-4f6c-8b12-94a1e7d30c68`; heavy brute |
| 2026-12-04 | Floor 1 Cairn Vault Guardian (`concept_vault_guardian_v1.jpg`) | `image_to_3d` (`meshy-7.1` 2k, `meshy-7` PBR, a-pose) | 35 | `task_id=01a23fa5-e41b-70c5-8634-0e800b80253e`; `request_id=e91a4c67-8f23-4b58-a73d-61c5f9e284b9`; mini-boss |
| 2026-12-04 | Highland Troll rig + anims benchmark | remesh 5 + check_rigging 1 + rig 5 + animate ×2 6 | 17 | Approved; `ArtSource/Meshy/RigTest/Troll/` |
| 2026-12-04 | Ash Hound rig + anims benchmark | remesh 5 + check_rigging 1 + rig 5 + animate ×2 6 | 17 | Approved; `ArtSource/Meshy/RigTest/Hound/` |
| 2026-12-05 | Frontier Sellsword Quilted Gambeson (`concept_starter_gambeson_crop_v1.png`) | `image_to_3d` (`meshy-7.1` 2k, `meshy-7` 2k PBR) | 35 | `task_id=01a245b1-efc9-710f-acf9-045428de1d4b`; `request_id=9c4e7b18-63d2-4f91-a805-2d71e9b4c63a`; A/B test vs ROG Fab; `ArtSource/Meshy/starter_gambeson_v1/` |
| 2026-12-08 | Floor 1 Nocturnal Goblin (`docs/concept/concept_goblin_v1.jpg`, Concept C) | `image_to_3d` (`meshy-7.1` 2k, `meshy-7` 2k PBR, a-pose) | 35 | `task_id=01a25741-0360-7683-949a-43e09dc4fea2`; `request_id=e7b49c21-6f08-4d3a-9e52-84c1a7f3b902`; Skaven-sized ~145 cm pack swarmer; `ArtSource/Meshy/goblin_v1/` |
