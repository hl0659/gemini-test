# Ashen Spire — Development Log

> Concise chronological record of completed work, verification, and next handoff steps.

---

## 2026-12-02 — Session 1: Pivot to UE 5.8, Architecture Lock & Clean Repo Setup

### Summary of Decisions
- Reviewed legacy Godot 4 prototype screenshot & scripts (`sanctum_props.py` 6-cube pew issue, Laptop Mode stripping GI/SSIL/MSAA, missing contact shadows).
- Locked **Unreal Engine 5.8 (C++ / GAS / World Partition / PCG / Nanite / Lumen)** targeting personal hardware (**i9-13900K + RTX 4080**, scalable to midrange PC).
- Locked **Elden Ring × Dishonored** art direction + hybrid asset strategy (Fab/Quixel/PolyHaven/Blender + surgical ~3,000-token Meshy hero budget).
- Locked **First-Person 4-Vector Combat** (Vermintide weight + Mordhau directional depth, dedicated binds + optional mouse-nudge, per-weapon cadence DataAssets, standard hit-reacts + posture breaks + lethal ragdoll/dismemberment).
- Locked **10-Stat / Diegetic & Deterministic Sensory System** (`Sight`, `Hearing`, `Perception` with zero RNG dodge rolls) + **3-Track Systemic Progression** with curated godlike Capstones.
- Locked **Knight-First Gauntlet Strategy**: prove core world/combat/look-dev with Knight alone, then validate each future class in a dedicated Combat Gauntlet map.

### Changes Made
- Cleared all legacy Godot files from `e:\AshenSpire` (preserved `.git` and remote `hl0659/gemini-test`).
- Added UE 5.8 `.gitignore`, `README.md`, `AGENTS.md`, and complete initial documentation suite under `docs/`.

### Verification
- Verified clean working tree with only `.git` + new UE 5.8 documentation scaffolding.
- Confirmed **UE 5.8** (`D:\UE5\UE_5.8` + built-in `ModelContextProtocol`, `AllToolsets`, `GameplayAbilities`, `PCG`, `PCGBiomeCore`, `StateTree`, `PythonScriptPlugin`), **Blender 5.2** (`C:\Program Files\Blender Foundation\Blender 5.2`), and **Visual Studio v18 Community** (`C:\Program Files\Microsoft Visual Studio\18\Community`).

### Exact Next Step
1. Bootstrap `AshenSpire.uproject` + initial C++ modules (`AshenCore`, `AshenCombat`, `AshenWorld`, `AshenEditor`) against `D:\UE5\UE_5.8` and verify a clean compile.
2. Generate 2–3 free concept look-dev plates (0 Meshy tokens) to lock the exact **Elden Ring × Dishonored** proportions, chunkiness, and color/roughness contrast (gothic bay, carved/broken pew, Knight longsword/shield).
3. Connect UE 5.8's native MCP server (`http://localhost:8000/mcp`) and build the **Art Style & Look-Dev Proof** (Blender 5.2 Normalization/Turnaround Gate + UE5 Look-Dev Gallery + *Elden Ring × Dishonored* Master Material + first hero gothic bay & redemption pew).
