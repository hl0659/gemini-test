# Ashen Spire — Floor 1 Color & Value Bible (2-Layer Art Direction)

> **Phase 2B Contract:** Establishes the single authoritative color, value, PBR albedo, and lighting-mood contract for **Floor 1: The Highland Frontier** (*Overland Highlands + Outlying Village/Town + Subterranean Crypts & Dungeons*).
> **Machine-Readable Presets:** [Floor1_ArtDirection_Presets.json](file:///e:/AshenSpire/Config/LookDev/Floor1_ArtDirection_Presets.json) — loaded live by `AAshenLookDevRig` (`[F6]` / `[L]` inside `/Game/Maps/L_DungeonGym`) and saved directly back from live PIE.

---

## Visual Thesis: One World, Two Moods, Shared DNA

Floor 1 is a **grounded photorealistic dark-fantasy highland frontier** (*Elden Ring: Limgrave* × *Skyrim* × *Demon's Souls* × *Vermintide 2*): windswept slate-and-heather highlands dotted with warm timber-and-stone settlements hugging the dark monolith, plunging downward into cold, damp, torchlit subterranean vaults.

Rather than tinting assets differently per map (which breaks visual cohesion whenever a player walks from a sunlit village into a crypt), Ashen Spire separates art direction into **two strict layers**:

1. **Layer 1 — Global PBR Material & Value Anchors (Asset Truth):** Every surface (steel, iron, stone, timber, turf, cloth, skin) stays physically grounded in **real-world calibrated albedo & roughness bands** verified under Neutral `6500K` studio light. An armor plate or timber crate NEVER gets "dark-dungeon painted" to look moody—it stays physically honest so it reads truthfully in both sunlight and torchlight.
2. **Layer 2 — Lighting & Atmosphere Moods (World Truth):** All mood contrast comes from **Lumen lighting, volumetric atmosphere, and restrained ACES Filmic grading**, unified across exterior and interior by one unmistakable signature: **Cool Slate-Blue Shadow Floor (`7200K–9500K`) vs. Sparse, Purposeful Warm Fire & Low Sun (`1950K–3600K`)**.

---

## Layer 1 — Global PBR Albedo, Roughness & Value Anchors

All albedo values below are **sRGB Base Color** measured under Neutral `6500K` studio lighting (`L_LookDevStudio` / `L_DungeonGym` Bay A), paired with physical `ARM` (`R=AO`, `G=Roughness`, `B=Metallic`) targets.

| Material Class | sRGB Albedo Band (Hex / Luma) | Saturation Cap (HSV) | Metallic | Roughness Band | Visual & Gameplay Role |
|---|---|---:|---:|---|---|
| **Forged Steel / Knight Plate** | `#484E56` – `#707882` (`0.28–0.44` sRGB) | `<= 0.16` | `0.62 – 0.85` | `0.24 – 0.52` | Hero weapons & plate armor; never crushed black (`<0.20` looks like charcoal) and never mirror chrome (`R<0.18` blows out under torches). Calibrated against `T_Ashen_EnemyKnight_ForgedSteel_D`. |
| **Wrought / Blackened Iron** | `#292C30` – `#42464C` (`0.16–0.26` sRGB) | `<= 0.14` | `0.72 – 0.88` | `0.38 – 0.74` | Torch sconces, portcullis bars, crate bands, iron hardware; darker & rougher than forged steel so blades read clearly against dark iron. |
| **Aged Bronze / Brass Trim** | `#574832` – `#806A49` (`0.34–0.50` sRGB) | `<= 0.42` | `0.75 – 0.90` | `0.26 – 0.58` | Shield boss/trim, heirloom hilt guards, shrine fittings; catches warm firelight without turning cartoonish gold. |
| **Highland Slate / Exterior Masonry** | `#3A3E44` – `#61666B` (`0.22–0.38` sRGB) | `<= 0.18` | `0.00` | `0.58 – 0.94` | Ruin walls, Spire City stone, highland crags; cool neutral slate-grey with warm lichen/dust micro-variation. |
| **Subterranean Damp Stone** | `#262A2F` – `#42464B` (`0.15–0.26` sRGB) | `<= 0.18` | `0.00` | `0.32 – 0.92` | Crypt walls/flagstones; dry upper stone stays `0.72–0.92` rough while bottom-up floor-wicking dampness drops roughness to `0.32–0.48` for specular torch streaks. |
| **Weathered Timber & Aged Oak** | `#332922` – `#5C4A3B` (`0.20–0.36` sRGB) | `<= 0.38` | `0.00` | `0.48 – 0.88` | Village beams, tavern cellars, crates, hafted shafts; warm umber-driftwood bridging cool stone and warm fire. |
| **Worn Leather & Boiled Hide** | `#29211B` – `#4D3D30` (`0.16–0.30` sRGB) | `<= 0.40` | `0.00` | `0.46 – 0.84` | Straps, boots, recruit armor, scabbards; distinct satin sheen (`0.46–0.62` on rubbed edges) vs. matte cloth. |
| **Highland Turf, Moss & Bracken** | `#2E3826` – `#565E3F` (`0.18–0.34` sRGB) | `<= 0.42` | `0.00` | `0.50 – 0.88` | Rolling Floor 1 highlands & ruin moss; muted olive, heather-brown, and sage—**strictly zero neon/cartoon grass green**. |
| **Woven Cloth / Linen / Tunics** | `#383A3E` – `#8A8478` (`0.22–0.54` sRGB) | `<= 0.48` | `0.00` | `0.72 – 0.96` | Village clothes, camp bedrolls, guild banners; earthy flax/unbleached wool maxes at `0.54` sRGB (never pure `#FFFFFF`), crimson/cobalt accents stay weathered (`S <= 0.48`). |
| **Creature Tissue / Hide / Bone** | `#302C28` – `#6E6659` (`0.19–0.43` sRGB) | `<= 0.35` | `0.00` | `0.42 – 0.88` | Grounded desaturated ash/peat/bone bands with real Cycles raytraced crevice AO (zero flat clay, zero neon markings). |

### Layer 1 Value & Readability Rules (Non-Negotiable)
1. **Strict Motivated-Lights-Only Rule (Zero Fake Dungeon Fill Bulbs):** Subterranean dungeons are lit **strictly by physical, diegetic light sources** (wall torches, braziers, player lanterns, spell glow, or genuine architectural sky-shafts/grates). **Never** place invisible floating fill lights to brighten dark corners — deep darkness and true shadows are core gameplay, and visibility in darkness scales via the player's **`Sight` / `Perception`** attributes (Phase 2F) rather than fake room fills.
2. **Architecture Recedes, Combatants Pop:** Background floors & walls occupy **18%–36%** screen luminance inside lit torch pools (and **28%–55%** in overland shadows/midtones) so active combatants, weapon steel edges, shield bosses, and parry glints always win the silhouette & specular contrast hierarchy.
3. **Zero Crushed Albedo / Zero Blown Whites:** No dielectric material below `sRGB 0.08` (charcoal soot floor) and no dielectric above `sRGB 0.72` (weathered chalk/snow ceiling). Metallic base colors stay `>= 0.24` sRGB for steel and `>= 0.16` for blackened iron so Lumen reflections remain readable in dim torchlight.
4. **ACES Clipping Budget:** In all gameplay views, non-emissive highlight clipping (`>98%` LDR) must remain **`<= 0.5%`** (only incandescent torch flame cores and parry-tell sparks may clip intentionally).

---

## Layer 2 — Floor 1 Lighting Moods (Shared Cool-Slate vs. Warm-Fire DNA)

Every Floor 1 space shares the same temperature polarity: **cool slate-blue shadow ambience** anchored against **sparse warm fire or low golden sunlight**, keeping the transition from sunlit highlands → dusk village hearth → deep crypt seamless.

### Mood A1 — Highland Overland (`Floor1_MoodA_HighlandOverland`)
*Target Feel:* Crisp overcast-break late afternoon across windswept Scottish/Limgrave highlands—inviting and vast, yet weathered and slightly melancholic, never candy-saturated.
- **Key Sun (`DirectionalLight`):** `5900K` raking highland sun (`-48°` pitch, `-148°` yaw, `7.5 lux`), crisp soft shadows casting sculptural relief across stone ruins & knight plate.
- **Sky Bounce (`SkyLight` + `SkyAtmosphere`):** `1.65` intensity real-time captured highland sky (`~7800K` cool slate-azure zenith bounce) so shadows naturally cool down without fake colored point fills.
- **Atmosphere (`ExponentialHeightFog`):** Light distant valley haze (`FogDensity = 0.0045`, `StartDistance = 420 cm`, `VolumetricExtinction = 0.70`, `Scattering = 0.58`, subtle cool-slate inscatter `0.045`).
- **Local Fire / Torches:** Dimmed/daylight-subdued (`TorchIntensityScale = 0.45`, `2100K`) so exterior braziers glow softly without competing with the sun.
- **ACES Post-Process:** `ExposureBias = +0.25`, `FilmSlope = 0.86`, `FilmToe = 0.44`, `AO = 0.55`, `Bloom = 0.22`, `Vignette = 0.18`, `WhiteTemp = 6400K`, `GlobalSat = 0.94`, `GlobalContrast = 1.03`, `ShadowCoolness = 0.06`, `HighlightWarmth = 0.05`.

### Mood A2 — Village Hearth / Highland Dusk (`Floor1_MoodA_VillageDusk`)
*Target Feel:* The emotional bridge between Overland and Dungeon—cold cobalt-slate highland twilight settling over stone & timber cottages while warm hearth/torch pools beckon safety.
- **Key Sun (`DirectionalLight`):** Low grazing highland dusk (`-28°` pitch, `-142°` yaw, `2.2 lux`, `3700K` amber-rose horizon kiss).
- **Sky Bounce (`SkyLight`):** Cool twilight cobalt-slate (`0.95` intensity).
- **Atmosphere (`ExponentialHeightFog`):** Mist rising over timber/stone (`FogDensity = 0.011`, `StartDistance = 210 cm`, `VolumetricExtinction = 1.25`, `Scattering = 0.64`, cool dusk inscatter `0.024`).
- **Local Fire / Torches:** Strong, welcoming warm pools (`TorchIntensityScale = 1.05`, `2180K`, `TorchVolScatter = 1.15`).
- **ACES Post-Process:** `ExposureBias = +0.15`, `FilmSlope = 0.88`, `FilmToe = 0.50`, `AO = 0.68`, `Bloom = 0.28`, `Vignette = 0.26`, `WhiteTemp = 6150K`, `GlobalSat = 0.93`, `GlobalContrast = 1.05`, `ShadowCoolness = 0.12`, `HighlightWarmth = 0.08`.

### Mood B — Subterranean Dungeon (`Floor1_MoodB_SubterraneanDungeon` — Default in `L_DungeonGym`)
*Target Feel:* Oppressive, damp, claustrophobic Floor 1 survival crypt — **100% torch-only motivated lighting**, carving warm firelight islands out of real deep darkness where shadows matter mechanically and higher `Sight` / `Perception` gives the player better dark-vision readability.
- **Key Sun & Sky:** Sealed underground (`SunIntensity = 0.0`, `SkyLight = 0.0`, roof closed).
- **Local Fire / Torches (`AAshenTorchActor`):** `TorchIntensityScale = 1.00` (`24 cd` doorway, `20 cd` far hallway), `2040K` rich ember-amber firelight, `TorchVolScatter = 1.00×` (baseline `1.35` doorway / `2.55` backlit corridor). **Zero unmotivated floating fill lights (`ColdSeepageCd = 0.0`).**
- **Atmosphere (`ExponentialHeightFog`):** Heavy damp vault mist (`FogDensity = 0.019`, `StartDistance = 90 cm`, `VolumetricExtinction = 1.80`, `Scattering = 0.66`, deep cold-slate inscatter `0.016` — providing subtle cool depth in the mist without illuminating walls from nowhere).
- **ACES Post-Process:** `ExposureBias = +0.10`, `FilmSlope = 0.90`, `FilmToe = 0.56`, `AO = 0.78`, `Bloom = 0.30`, `Vignette = 0.36`, `WhiteTemp = 6500K`, `GlobalSat = 0.96`, `GlobalContrast = 1.02`, `ShadowCoolness = 0.05`, `HighlightWarmth = 0.02`.

### Reference — Neutral 6500K PBR Studio (`Floor1_Neutral_6500K`)
*Target Feel:* Clinical, ungraded PBR calibration mode matching Bay A (`Neutral 6500K Studio`) so albedo/roughness errors cannot hide behind dramatic fog or color grading.
- **ACES Post-Process:** `ExposureBias = 0.00`, `FilmSlope = 0.88`, `FilmToe = 0.50`, `AO = 0.40`, `Bloom = 0.10`, `Vignette = 0.00`, `WhiteTemp = 6500K`, `GlobalSat = 1.00`, `GlobalContrast = 1.00`, `ShadowCoolness = 0.00`, `HighlightWarmth = 0.00`, `FogDensity = 0.000`.

---

## Live PIE Look-Dev Workflow (`/Game/Maps/L_DungeonGym`)

1. Open `/Game/Maps/L_DungeonGym` in UE 5.9 and press **Play (PIE)**.
2. Press **`F6`** (or **`L`**) to toggle the side-docked **Ashen Look-Dev Panel** (occupies only the right edge so the scene stays unobstructed).
3. Switch between **`Mood B: Dungeon`**, **`Mood A: Overland`** *(automatically lifts the chamber roof to live SkyAtmosphere + Sun + SkyLight)*, **`Mood A: Village Dusk`**, and **`Neutral 6500K`**.
4. Use **`Warp: Chamber` / `Corridor` / `Neutral Studio`** and **`Freeze Rival AI`** to inspect the exact same surfaces & armor under every angle.
5. Dial Exposure, ACES Filmic Toe/Slope, Color Grading, Volumetric Fog, Torches, Cold Seepage, and Sun/Sky live — then click **`Save JSON`** to lock your exact numbers to [Floor1_ArtDirection_Presets.json](file:///e:/AshenSpire/Config/LookDev/Floor1_ArtDirection_Presets.json) (with automatic timestamped backups in `Saved/LookDev/`).
