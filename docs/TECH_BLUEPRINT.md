# Ashen Spire — Technical Architecture Blueprint

**Status:** Locked Foundation (Pre-Bootstrap)  
**Engine:** Unreal Engine 5.8 (C++ Core + GAS + World Partition + PCG + Nanite + Lumen)  
**Target Machine:** i9-13900K + RTX 4080 (personal project; scales cleanly to midrange PC)

---

## 1. Core Technical Pillars

- **Rendering:** UE 5.8 Forward/Deferred standard pipeline with **Nanite** (rich beveled silhouettes, zero manual LOD babysitting) and **Lumen** (dynamic GI and grounded contact shadows for massive procedural/modular spaces). Target **100–120+ FPS @ 1440p** on 4080 with DLSS Quality / DLAA.
- **Performance & Frame-Pacing Rules:**
  - Combat feel demands flat frame times (zero GC/streaming/PSO hitches).
  - Keep distant/macro floor simulation (patrols, economy, legacy corpses, floor state) in **plain C++ structs / `UWorldSubsystem`** outside `UObject` allocation churn. Hydrate full `AActor`s only within active combat/visibility radius (~80–120m).
  - Pool projectiles, hit VFX, and severed limb pieces; never synchronously generate terrain or spawn heavy actor clusters mid-combat.
  - Profile frame times with **Unreal Insights** rather than guessing.
- **LLM ↔ Engine Workflow:**
  - **C++ + DataAssets/DataTables/JSON:** All core combat, GAS attributes/abilities, AI state logic, floor seeds, and persistence.
  - **UE 5.8 Native MCP + Editor Python:** Asset importing, Nanite/collision flags, Master Material Instance wiring, PCG graph adjustments, and Look-Dev Gallery staging.
  - **Blender 5.2 (Local CLI / MCP):** Parametric modular architecture, trim sheets, asset normalization gate, and clay/shaded turnaround QA renders.

---

## 2. Verified Local Toolchain & Required Built-in UE 5.8 Plugins

- **UE 5.8 Root:** `D:\UE5\UE_5.8` (verified)
- **Blender 5.2:** `C:\Program Files\Blender Foundation\Blender 5.2` (verified)
- **Visual Studio:** `C:\Program Files\Microsoft Visual Studio\18\Community` (verified)

Enable in `AshenSpire.uproject` / Editor Plugins (all verified present in `D:\UE5\UE_5.8\Engine\Plugins`):
- `GameplayAbilities` (GAS — Attributes, Effects, Abilities, Gameplay Tags)
- `EnhancedInput` (rebindable 4-vector combat + sensory toggles)
- `PCG`, `PCGBiomeCore`, `PCGGeometryScriptInterop`, `PCGPythonInterop` (Procedural overworld generation + POI perimeter blending)
- `StateTree`, `GameplayStateTree` (modular enemy AI)
- `ModelContextProtocol`, `ToolsetRegistry`, `AllToolsets`, `PythonScriptPlugin` (UE 5.8 native MCP server + GAS/PCG/StateTree/Editor/LiveCoding toolsets; Auto-Start on `http://localhost:8000/mcp` in Editor Preferences)

---

## 3. Planned C++ Module Layout

| Module | Type | Responsibilities |
|---|---|---|
| `AshenCore` | Runtime | Deterministic `FloorSeed`, Delta Persistence Log, macro floor/settlement simulation structs, shared math & data types. |
| `AshenCombat` | Runtime | `UAshenAttributeSet` (10 stats + HP/Stamina/Mana/Posture/Regen), `UWeaponDataAsset` (4-vector cadence/hitstop/cleave), GAS Melee/Spell Abilities, Parry/Clash/Ward resolver, Hit-Reaction/Ragdoll/Dismemberment controller, Sensory overlays (`Sight`/`Hearing`/`Perception`). |
| `AshenWorld` | Runtime | World Partition Floor transition manager, PCG POI exclusion helpers, deterministic runtime modular Dungeon Room Stitcher. |
| `AshenEditor` | Editor | Automated Blender→UE5 import scripts, Master Material Instance wiring, Look-Dev Gallery spawn & validation tools. |

---

## 4. World Architecture (SAO × Daggerfall Floors)

Each tower floor is an isolated **World Partition Level** (floors never load simultaneously):
1. **Overworld Canvas (Editor-Generated via Landscape + Partitioned PCG + World Partition):** Sweeping multi-kilometer regions with biome masks, spline roads/rivers, forests/ruins, and intentional *Elden Ring*-style landmark sightlines—zero runtime terrain-gen hitches.
2. **Non-Procedural POIs (Level Instances / Packed Level Actors):** Hand-authored towns, guild halls, shrines, cathedrals, and boss arenas placed onto terrain pads with PCG exclusion & perimeter blending.
3. **Labyrinths & Dungeons (Runtime Procedural Room-Tile Stitching):** Deterministic seed stitching high-craft authored modular room prefabs with biome Master Material swaps and prop sockets.
4. **Persistence:** Deterministic Floor Seed + compact **Delta Log** (cleared POIs, opened chests, dead bosses, settlement upgrades, fallen player corpses).

---

## 5. First-Person Combat Engineering Spec

- **Viewmodel Rendering:** Dedicated FP arms/weapon depth/FOV handling to prevent wall clipping while preserving accurate reach readability.
- **Impact & Lethality Feel:**
  - **Non-lethal hits:** Directional flinch/hit-react animations + posture damage + crisp hitstop + camera punch + sparks/blood decals (NOT *Vermintide* horde wave-stagger).
  - **Posture breaks:** Open riposte / heavy stagger window.
  - **Lethal blows:** Physical ragdoll with directional impulse + **Physics Asset constraint-break dismemberment** (clean bone-hide + spawned severed limb mesh + blood VFX).
- **Class Gauntlet Methodology:** Every new class is built and tuned inside a dedicated **Combat Gauntlet Map** against core enemy families (Humanoid, Predator, Armored, Unusual) until it is genuinely fun *before* graduating into Floor 1. **Knight is proven first.**
