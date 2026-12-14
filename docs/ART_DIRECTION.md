# Ashen Spire — Art Direction & Asset Standards

Visual targets, Notch B style invariants, Floor 1 color/lighting contract, bestiary ecology, vetting gates, and Meshy
ledger. Engine/Blender gotchas: `docs/CODEBASE_MAP.md`. Sockets: `tools/pipeline/socket_contract.json` only. Gear:
`Config/Equipment/GearCatalog.json` only (`AGENTS.md` rule 7). Nothing visual is approved until Hayden signs off in PIE.

## 1. Visual Target — Notch B (Tactile Oil-Painted Realism)
More painterly and sculpted than raw photorealism; strictly less stylized/caricatured than *Dishonored 2*.
Reference plates: `docs/concept/` (`concept_gothic_bay.jpg`, `concept_starter_sellsword_set_v1.jpg`, `concept_goblin_v1.jpg`).

**Five Style Invariants (mandatory across all assets and lighting):**
1. **Grounded proportions & craft:** authentic historical/anatomical proportions and consistent Spire stonework joinery.
   No caricature, chunky cartoon shapes, 6-cube primitives, or comic ink outlines.
2. **60 / 30 / 10 sculpted surface frequency:** 60% calm broad planes (attenuate raw photogrammetry/Meshy micro-noise),
   30% crisp chiseled/sculpted secondary forms, 10% tight focal wear/specular accents.
3. **Pigment-grounded warm/cool complements:** never dead ashen grey, never neon candy. Keep Layer 1 albedo physically
   calibrated, while shadows carry real chromatic color (Prussian-slate/damp moss vs. 2400K amber torches in crypts;
   dusky violet-slate shadows vs. blooming 3400K golden sunset in Floor 1 highlands).
4. **3-plane atmospheric depth & grouped roughness:** clear foreground / midground / distance separation; broad matte
   surfaces (cloth, dry stone, hide) paired with localized wet streaks or metallic edge highlights (never uniform gloss).
5. **Mechanical UE 5.9 enforcement:** translate Notch B via `ashen-lookdev-bake`, `pack_pbr.py` (bilateral micro-normal
   calming, cavity AO + subtle curvature edge wear, class roughness clamping, crisp emissive masks), `M_AshenMaster` /
   `M_AshenCharacter`, and `Config/LookDev/Floor1_ArtDirection_Presets.json` (`AAshenLookDevRig`).

## 2. Floor 1 Color, Value & Lighting (Two Layers)
Numbers live in `Config/LookDev/Floor1_ArtDirection_Presets.json` (live-edited via `[F6]`/`[L]` in `L_DungeonGym`).

**Layer 1 — Asset truth (neutral 6500K):** never "dungeon-paint" textures dark; dielectrics `0.08–0.72` sRGB, steel
`>= 0.24`, blackened iron `>= 0.16`, non-emissive ACES highlight clipping `<= 0.5%`.

| Material class | sRGB albedo | Roughness | Role |
|---|---|---|---|
| Forged steel / plate | `#484E56`–`#707882` | `0.24–0.52` | Hero blades & plate; satin edge wear, never mirror chrome. |
| Wrought / blackened iron | `#292C30`–`#42464C` | `0.38–0.74` | Hardware, sconces, crude weapons; darker/rougher than steel. |
| Aged bronze / brass | `#574832`–`#806A49` | `0.26–0.58` | Guards, buckles, trim; warm firelight without cartoon gold. |
| Highland slate / masonry | `#3A3E44`–`#61666B` | `0.62–0.94` | Ruins, Spire masonry; calm broad faces + lichen/dust crevices. |
| Subterranean damp stone | `#262A2F`–`#42464B` | `0.66–0.92` (`0.22–0.34` streaks) | Crypt stone; matte slabs with localized damp streaks (never uniform gloss). |
| Weathered timber / oak | `#332922`–`#5C4A3B` | `0.50–0.88` | Beams, crates, hafts; warm bridge between stone and fire. |
| Worn leather / hide | `#29211B`–`#4D3D30` | `0.48–0.84` | Boots, gloves, straps; rubbed satin edges vs. matte cloth. |
| Highland turf / moss | `#2E3826`–`#565E3F` | `0.54–0.88` | Muted olive, heather, sage; backlit warm-gold grass tips at sunset. |
| Woven cloth / linen | `#383A3E`–`#8A8478` | `0.78–0.96` | Max `0.54` sRGB; strictly matte broad folds, never glossy plastic. |
| Creature tissue / hide / bone | `#302C28`–`#6E6659` | `0.44–0.88` | Sat `<= 0.35`; real crevice AO, matte hide vs. damp snouts/horns. |

**Layer 2 — Lighting moods:**
- **`Floor1_MoodA_HighlandSunset` (Overland Default):** Blooming golden-hour setting sun (`-6°` to `-10°` pitch, `3400K`),
  `SkyAtmosphere` Mie scatter, warm golden directional fog inscattering, backlit translucent tall grass, soft thresholded
  bloom, anchored by dusky violet-slate shadows and dark 1P foreground gear.
- **`Floor1_MoodA_VillageDusk`:** Deep indigo-slate twilight over highland stone & timber; warm 2250K hearth/torch pools.
- **`Floor1_MoodB_SubterraneanDungeon` (`L_DungeonGym` Default):** 2400K amber torches + subtle Prussian-slate/damp-moss
  shadow bounce so crypts feel tense and atmospheric without collapsing into orange-black monochrome.
- **`Floor1_Neutral_6500K`:** Ungraded calibration studio; albedo/roughness/normal flaws cannot hide behind grading.

## 3. World Timing, Guild Neutrality & Bestiary Ecology (~65/35)
- **World timing:** Floors 1–2 start with established human camps/settlements (weathered frontier craft, lived-in props).
  Player-opened floors (3+) start **Stage 0 virgin** (untouched ruins & native ecology, zero human camps).
- **Guild neutrality:** No Climber Guild is a "rival" or hostile by default unless provoked by gameplay actions. NPC
  Climbers wear real shared Mutable player gear (`AGENTS.md` rule 5) — never bald twin clones or enemy-only throwaways.
- **Bestiary ecology (~65/35):** ~65% distinct **non-humanoid biome fauna & horrors** (varied eye-heights, body plans,
  locomotion, and 1P spatial threats) + ~35% **purposeful, lore-earned humanoids/constructs** (animated crypt armor,
  steam-venting forge wardens, neutral Climbers — never filler humanoids). Original biome silhouettes: free concept →
  Hayden sign-off → Meshy/sculpt → Cycles bake → Notch B `pack_pbr.py` pass.

## 4. Technical Rules (UE 5.9) & Modular Gear
- **Scale & pivots:** 1 UU = 1 cm; eye height 168 cm; doorway 140 × 260 cm; wall module 400 × 400 cm (600 cm gothic).
  Props bottom-center (`Z=0`); architecture bottom-corner on 100/200/400 cm grid; weapons at grip center (`socket_contract.json`).
- **Geometry:** Nanite on static architecture/rocks/hero props; weighted normals; 0.4–1.0 cm bevels; `UCX_<Mesh>_NN`
  collision on all playable geometry. Texture compression: `D` sRGB `TC_DEFAULT`, `N` DX `-Y` `TC_NORMALMAP`, `ARM` linear
  `TC_MASKS`, `H` `TC_GRAYSCALE`.
- **Modular gear (`Ashen_MasterMale_Mannequin.blend`, John 193 cm, `CO_Ashen_Hero_Base`):** clearance layers +4/+10/+18 mm;
  **no rubber steel** (hard 1–2 bone weights on rigid plates/soles/buckles); outer owns seam, inner tucks (collar `>=1.545 m`,
  wrist 9 cm proximal, calf `0.395 m`, waist `1.020 m`); standard `CoveredBodyZones[]` in `DT_AshenGear`.

## 5. Art Director Pre-Hayden Vetting Gate & Quality Gates
**Pre-Hayden Vetting Gate (Tychus / Reviewer rejects BEFORE Hayden ever opens PIE):**
Reject immediately on any of: foot-sliding or hover/floor-penetration (`> 2 cm`), sideways movement playing a forward walk
cycle, backwards/misaligned gear, body/weapon clipping, socket drift, raw plastic Meshy auto-textures (glossy cloth or
uncalmed normal grit), flat/washed-out neutral-grey lighting, or monochromatic orange-black shadow crush.

**Mechanical + Visual Pipeline Gates:**
1. **Blender normalization (`tools/blender/ashen_normalize_qa.py`) & Golden bake (`ashen-lookdev-bake`):** cm scale,
   pivot, UVs, `MI_`/`M_` slots, `UCX_*`, `ray_miss_pct < 1%`, `ao_std >= 12`, `normal_xy_std` in `18–42`, Notch B
   roughness band pass, plus Blender Gate 1 visual sheet inspection.
2. **UE 5.9 Look-Dev Studio (`tools/run_lookdev_studio.ps1`):** `L_LookDevStudio` 6-view sheet (6500K + 180 cm scale +
   calibration spheres + warm torchlight) + `tools/run_checks.ps1 -All` (`VisualHarness` + PIE telemetry).
3. **Motion review:** never judge animation from stills; require 60 FPS split-screen MP4 (`render_fp_motion_reel.py` or
   `tools/vt2_harness.py`) and real-PIE Test Card (`Judge ONLY:` / `Intentionally rough:` / `Where to look:`).

## 6. Sourcing & Meshy Budget
- **Free tier (~90%):** Forma (`tools/forma/`), Material Maker + `pack_pbr.py`, Blender, Gaea (`gaea_build.py`),
  Poly Haven/AmbientCG (`fetch_cc0.py`), `AshenFabVault` owned/free packs (`docs/ASSET_SOURCES.md`).
- **Meshy (hero sculpts only; free concept + Hayden spend approval required):** never on walls, floors, rocks, crates,
  or barrels. Logged spend: 349 cr across 10 tasks (live balance ~2,911 cr post-Goblin 2026-12-08).

| Date | Asset | Operation | Tokens | Notes |
|---|---|---|---|---|
| 2026-12-03 | Rival Climber Armor (`concept_enemy_knight_v1.jpg`) | `image_to_3d` (`meshy-7.1` 2k PBR, a-pose) | 35 | `task_id=01a23af5-c7af-711b-b307-14a276ec4a32`; `ArtSource/Meshy/enemy_knight_v1/` |
| 2026-12-03 | FP Knight Gauntlet (`concept_fp_gauntlet_v1.jpg`) | `image_to_3d` (`meshy-7.1` 2k PBR) | 35 | `task_id=01a23af5-d0ea-7105-b699-54f2a0196745`; `ArtSource/Meshy/fp_gauntlet_v1/` |
| 2026-12-03 | Gothic Heater Shield (`concept_heater_shield_v1.jpg`) | `image_to_3d` (`meshy-7.1` 2k PBR) | 35 | `task_id=01a23af5-d821-7300-b5db-980de80cb4b6`; `ArtSource/Meshy/heater_shield_v1/` |
| 2026-12-04 | Floor 1 Ash Hound (`concept_ash_hound_v1.jpg`) | `image_to_3d` (`meshy-7.1` 2k PBR) | 35 | `task_id=01a23fa5-d050-7576-aaee-044c81df7c3b`; pack swarmer |
| 2026-12-04 | Floor 1 Highland Troll (`concept_highland_troll_v1.jpg`) | `image_to_3d` (`meshy-7.1` 2k PBR, a-pose) | 35 | `task_id=01a23fa5-d9bf-7252-9dd1-5e2996e2f2dc`; heavy brute |
| 2026-12-04 | Floor 1 Cairn Vault Guardian (`concept_vault_guardian_v1.jpg`) | `image_to_3d` (`meshy-7.1` 2k PBR, a-pose) | 35 | `task_id=01a23fa5-e41b-70c5-8634-0e800b80253e`; mini-boss |
| 2026-12-04 | Highland Troll + Ash Hound rig/anim benchmarks | remesh + rig + animate ×2 (each) | 34 | 17 + 17 cr; `ArtSource/Meshy/RigTest/{Troll,Hound}/` |
| 2026-12-05 | Frontier Sellsword Gambeson (`concept_starter_gambeson_crop_v1.png`) | `image_to_3d` (`meshy-7.1` 2k PBR) | 35 | `task_id=01a245b1-efc9-710f-acf9-045428de1d4b`; `ArtSource/Meshy/starter_gambeson_v1/` |
| 2026-12-08 | Floor 1 Nocturnal Goblin (`concept_goblin_v1.jpg`, Concept C) | `image_to_3d` (`meshy-7.1` 2k PBR, a-pose) | 35 | `task_id=01a25741-0360-7683-949a-43e09dc4fea2`; `ArtSource/Meshy/goblin_v1/` |
