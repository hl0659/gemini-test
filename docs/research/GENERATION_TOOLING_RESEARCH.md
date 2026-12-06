# Generation Tooling Research — Ashen Spire

*Researched 2026-12-06 for a solo dev + AI agents (Claude, Gemini), UE 5.9 on Windows / RTX 4080 16 GB, $0 tooling budget.*

**How to read this:** Each claim has an inline source. Most facts come from web-search snippets and vendor pages. Several primary sites (dev.epicgames.com, digitalproduction.com, cgchannel.com, gamefromscratch.com) could not be fetched from this research sandbox, so their content was seen only through search summaries. Items marked **[UNVERIFIED]** need a check on the primary page before you rely on them. Licences change often, so re-read each EULA before you ship.

---

## 0. TL;DR

| Need | Recommended free path | Agent driver |
|---|---|---|
| Agent ↔ Unreal | Epic's built-in **Unreal MCP** (5.8+, extended in 5.9 Preview), plus the existing headless Python commandlets as the deterministic/CI path | MCP over local HTTP; `UnrealEditor-Cmd ... -run=pythonscript` |
| Agent ↔ Blender | Official **Blender Lab MCP Server** (Blender 5.1+) for interactive work. Keep **headless `blender -b -P script.py`** as the source of truth | stdio MCP → TCP add-on; CLI scripts in git |
| Overworld terrain | **UE Landscape + PCG** (5.8 adds PCG-interoperable non-destructive modifiers and experimental Mesh Terrain), fed by **own Python heightmap + erosion** scripts. Free tiers of Gaea and World Machine are non-commercial only | Python → 16-bit PNG/RAW → UE import via Python; PCG graphs edited via MCP |
| Dungeons with "flow" | **Mission graph (cyclic, Dormans/Unexplored-style) → space embedding (Edgar-style room templates) → UE PCG/Blueprint assembly of Forma room-tile kits** | Python/C++ generator emits JSON → UE spawns |
| Hard-surface props | **Forma (existing)**, plus **build123d** (Apache-2.0) as a second code-CAD backend if needed | git-tracked scripts → `.glb` → `import_forma_to_ue5.py` |
| Organic-ish props | **TRELLIS.2 (MIT)** locally, image→3D from free concept images, then Blender cleanup/retopo/bake | ComfyUI or Python CLI; batch from a manifest |

---

## 1. LLM ↔ Blender

### 1.1 MCP servers
- **Official: Blender Lab MCP Server.** Published by the Blender Foundation's Blender Lab and noted in its 2026 Q1 activity report. It requires **Blender 5.1+**; the project already uses 5.2, so it fits. Architecture: `MCP client ⇐stdio⇒ blender-mcp ⇐TCP⇒ Blender add-on`. Install it through the Blender Lab extension repo (drag-and-drop twice: repo first, then add-on). Sources: [blender.org post](https://www.blender.org/?p=96198), [projects.blender.org readme](https://projects.blender.org/lab/blender_mcp/raw/branch/main/readme.md), [Impress Watch (JP)](https://forest.watch.impress.co.jp/docs/serial/blenderwthing/2108446.html). Blender's own docs warn that it **executes AI-generated code without guards**. Third-party listings report about 26 tools [UNVERIFIED count] ([Blender MCP Plus listing](https://glama.ai/mcp/servers/dq930e7q6b)). A Claude "Blender" connector exists ([claude.com/connectors/blender](https://claude.com/connectors/blender)). It is unclear whether this connector is the Blender Lab bundle [UNVERIFIED].
- **Community: ahujasid/blender-mcp, renamed "MCP for Blender".** MIT, most popular, Blender 3.0+, with optional Poly Haven, Sketchfab and Hyper3D hooks. According to [aiwiki](https://aiwiki.ai/wiki/blender_mcp/raw), it was renamed in Sept 2026 to `ahujasid/mcp-for-blender`, and PyPI 2.2.6 shipped on 2026-10-28. **Three CVEs were published in June 2026**; a path-traversal fix landed in 1.6.5. The project now has a "safe mode" that blocks file I/O, subprocess and network calls. Repo: [github.com/ahujasid/blender-mcp](https://github.com/ahujasid/blender-mcp).
- **What works reliably:** scene inspection, small edits, material tweaks, and running a Python snippet with immediate visual feedback. **Demo-ware:** "build me a castle" prompts. They make unparameterised, non-reproducible meshes that cannot be versioned, which violates the project's "single source of truth" rule.

### 1.2 Headless bpy (the reliable path)
- Pattern: `blender -b [file.blend] -P tools/blender/foo.py -- --args` with `--factory-startup` so user prefs can't leak in. Use `sys.exit(1)` on any failure (fail loudly) and keep a JSON manifest in and a JSON report out. The repo already does this; see `tools/blender/onboard_gear.py` and `render_fp_motion_reel.py`.
- Agents are far more reliable writing **parameterised scripts in git** than driving an interactive session. Use MCP for *looking* (screenshots and scene queries) while you debug a script, not as the production path.

### 1.3 Geometry Nodes driven by agents
- Recommended approach: a human or agent builds a **node group once** inside a `.blend` library and exposes inputs as modifier sockets. Agents then **only set inputs** via `mod["Socket_2"] = value` and run applies or exports headlessly. Agent-authored node graphs built through the Python API (`node_tree.nodes.new`, `links.new`) are possible but fragile and hard to review. [Judgement, not sourced.]
- Use GN for scatter/kitbash and parametric variants (e.g. rubble, broken pillars, stair runs). Forma or build123d stays better for precise hard-surface work.

---

## 2. LLM ↔ Unreal

### 2.1 Epic's own tooling (the big change in 2026)
- **UE 5.8 (released mid-2026): experimental "Unreal MCP" plugin.** It embeds an MCP server *inside the editor process* over local HTTP. Epic's docs say it is enabled by default, but the actual tools come from toolset plugins: enable **"All Toolsets"**, plus the **Python Editor Script Plugin**. Sources: [Epic doc: Unreal MCP in Unreal Editor](https://dev.epicgames.com/documentation/unreal-engine/unreal-mcp-in-unreal-editor), [PC Gamer](https://www.pcgamer.com/au/software/unreal-engine-5-8-launches-with-improved-terrain-and-vegetation-tools-a-lumen-lite-option-for-faster-global-illumination-and-for-the-times-we-now-live-in-an-open-standard-plugin-for-llm-systems/), [cryptobriefing](https://cryptobriefing.com/unreal-engine-5-8-mcp-server-support/). Epic's docs also describe an in-editor **Unreal Assistant panel** that can host Claude Code, Codex, Cursor, OpenCode, or a custom ACP agent. Which version first shipped that panel is [UNVERIFIED].
  - Known issue: on 5.8 stable, some users saw only `AgentSkillToolset` exposed ([forum](https://forums.unrealengine.com/t/5-8-stable-mcp-is-not-initializing-exposing-tools-was-no-an-issue-in-5-8-preview/2729455)). 5.8.1 fixed an MCP crash ([hotfix](https://forums.unrealengine.com/t/5-8-1-hotfix-released/2738864)).
- **City Sample update (2026-08-27).** It rebuilds the city with **PCG + Unreal MCP**, and an LLM edits PCG graph parameters and structure. It is free on Fab/Launcher and is **the best free reference for "agent drives PCG"**. Sources: [Epic learning post](https://www.unrealengine.com/learning/city-sample-gets-a-major-update-with-pcg-and-unreal-mcp-workflows), [Epic doc: City Sample PCG and MCP](https://dev.epicgames.com/documentation/unreal-engine/city-sample-pcg-and-mcp-server-interaction-in-unreal-engine?lang=en-US).
- **UE 5.9 Preview (Preview 2 on 2026-11-09).** It adds **Enhanced Unreal MCP**, with wider coverage spanning "level creation to asset management and debugging" plus port/origin/protocol prefs. It also adds the experimental **Unreal Canvas** (an agent/human workspace with prompt-driven image and mesh generators) and integrations for Fab image/mesh generation, Gemini and Claude Code. It is a **Preview** that was built quickly with a short QA pass. Sources: [5.9 release notes](https://dev.epicgames.com/documentation/unreal-engine/unreal-engine-5-9-release-notes), [forum Preview 2](https://forums.unrealengine.com/t/2852840), [Creative Bloq](https://www.creativebloq.com/news/unreal-engine-5-9-divides-game-devs-with-an-ai-heavy-update). **Cost of the Fab mesh generation service: [UNVERIFIED], so assume paid or credit-metered.** Treat it like Meshy and confirm before you spend.
- Note: Epic called 5.8 "the last planned major UE5 release" before 5.9 Preview appeared ([Epic 5.8 news](https://www.unrealengine.com/en-US/news/unreal-engine-5-8-is-now-available)). Because 5.9 is a Preview, **pin an exact build** and expect breaking changes.

### 2.2 Third-party Unreal MCP servers (free/open)
- [runreal/unreal-mcp](https://github.com/runreal/unreal-mcp) (uses Python remote execution, so there is no C++ to compile), [ivanmurzak/unreal-mcp](https://mcpservers.org/servers/ivanmurzak/unreal-mcp) (CI-tested on 5.7), [PyPI `unreal-engine-mcp`](https://pypi.org/project/unreal-engine-mcp/) (Remote Control API + Python), and [VibeUE](https://mcpservers.org/servers/kevinpbuckley/vibeue). **Recommendation:** prefer Epic's native MCP on 5.8+/5.9 and use a third-party server only where it fills a specific gap. Some listings (e.g. StraySpark, "300+ tools" on Fab) are paid.

### 2.3 Non-MCP scripting (deterministic, CI-friendly)
- **Headless commandlet:** `UnrealEditor-Cmd.exe Project.uproject -run=pythonscript -script="tools/x.py"` (or `-ExecutePythonScript=`). Epic documents a headless commandlet mode for Python ([Epic Python scripting doc](https://dev.epicgames.com/documentation/unreal-engine/scripting-the-unreal-editor-using-python)). The exact flag spelling should be checked against your build [UNVERIFIED]. The repo already uses this pattern (`import_forma_to_ue5.py`, `ue5_sync_gear_catalog.py`).
- **Remote execution into a running editor:** `Engine/Plugins/Experimental/PythonScriptPlugin/Content/Python/remote_execution.py` (UDP multicast discovery + TCP). Enable *Project Settings → Python → Enable Remote Execution*. Wrapper: [nils-soderman/unreal-remote-execution](https://github.com/nils-soderman/unreal-remote-execution).
- **Remote Control API** (HTTP, port 30010) for property get/set and function calls ([Epic doc](https://dev.epicgames.com/documentation/unreal-engine/remote-control-for-unreal-engine?lang=en-US)).
- **Rule of thumb:** use MCP for exploration and PCG-graph iteration. Encode every *keeper* change as a git-tracked Python/C++ script or DataAsset so it is reproducible and bisectable (per AGENTS.md).

---

## 3. Terrain generation (free)

### 3.1 Commercial-licence reality check
| Tool | Free tier | Commercial use on free tier? | Headless/scriptable? |
|---|---|---|---|
| **Gaea 2 Community** | Free | **No, non-commercial only** ([QuadSpinner FAQ](https://quadspinner.com/Support/FAQ/Licensing), [EULA PDF](https://www.quadspinner.com/PDF/Gaea2.pdf)). Build-resolution limits are reported at about 1024² [UNVERIFIED] | `Gaea.Build.exe` CLI with `--variable:value` ([docs](https://docs.quadspinner.com/Guide/Build/Swarm.html)). Automation docs say end users need **Professional/Enterprise** ([automation](https://docs.quadspinner.com/Guide/Developers/Automation.html)). Gaea 3 is at RC/public beta ([download](https://quadspinner.com/download)) |
| **World Machine Basic** | Free, no time limit | **No**, personal/educational only. Output is capped at **1025×1025** ([WM download](https://world-machine.com/download.php)) | Has a CLI build mode in paid editions [UNVERIFIED for Basic] |
| **World Creator 2026.4 Community** (released Apr 2026) | Free | **Export disabled**, so it is effectively learning-only ([CG Channel tag](https://www.cgchannel.com/tag/world-creator-2026-4/), [Skinbase](https://skinbase.org/news/world-creator-2026-4-released-free-community-edition)) | n/a |
| **Houdini Apprentice** | Free | **No**, non-commercial. Apprentice HDAs **cannot** run in Houdini Engine ([SideFX compare](https://sidefx.com/games/compare/)) | hython, but watermark/format limits apply |
| **Houdini Indie** | **Paid** (about $269–299/yr; sources conflict) | Yes, under $100K revenue ([Indie FAQ](https://www.sidefx.com/faq/indie-new/)) | Full. **Out of budget** |
| **UE Landscape + PCG** | Free (engine) | Yes (Epic EULA royalty terms) | Python + MCP + PCG graphs |

**Conclusion:** none of the free tiers of the dedicated terrain apps are usable for a shipped commercial game. Prototype in Gaea Community to *learn the look*, then reproduce the pipeline in your own scripts plus UE.

### 3.2 Recommended free terrain pipeline
1. **Macro shape (Python, numpy, scripted headlessly):** domain-warped fBm/ridged noise, combined with designer masks (playable basin, spire base, cliffs as hard walls for "interior biome" floors). Interior floors suit **bowl/cavern shapes with ring cliffs**, which hide the edges. [Design judgement]
2. **Erosion (open-source):** use particle-based hydraulic erosion (the Sebastian Lague-style droplet model) with thermal erosion added. Candidates: [QuentinWach/terra](https://github.com/QuentinWach/terra) (Python, early-stage), [10Kaiser10/hydraulic-erosion](https://github.com/10Kaiser10/hydraulic-erosion) (GPU compute), [TLabAltoh/realistic_terrain](https://github.com/TLabAltoh/realistic_terrain) (Blender add-on, DX11 compute), and [kaylendog/kosmos](https://github.com/kaylendog/kosmos) (Rust/WebGPU node graph). The *Heightfield* library notes a race condition in naive GPU Lague ports ([LIRIS docs](https://perso.liris.cnrs.fr/eric.galin/Doc/Heightfield/class_g_p_u_hydraulic_erosion_particle.html)). **Practical advice:** a numpy/numba droplet eroder (about 200 lines, MIT-style, written by the agent) at 2017² runs in minutes on a 13900K and is fully owned and deterministic. Add a stream-power / flow-accumulation pass for river networks. [Judgement]
3. **Outputs:** 16-bit PNG/RAW heightmap at a UE-legal landscape size (e.g. 2017², 4033²), plus **masks as by-products** (flow, deposition, slope, curvature). Those masks feed Landscape layer weights and PCG density, and they matter as much as the height for a natural look.
4. **UE import:** Python `unreal.LandscapeEditorSubsystem` / import via a commandlet, then **PCG graphs** sample the landscape and masks for biome scattering (Megaplants-style rules: slope/height/flow filters, exclusion volumes, self-pruning). 5.8 adds **PCG-interoperable non-destructive modifiers** and **experimental Mesh Terrain** ([80.lv](https://80.lv/articles/unreal-engine-5-8-is-out-today-with-big-optimization-improvements-and-mesh-terrain/), [Epic 5.8 news](https://www.unrealengine.com/en-US/news/unreal-engine-5-8-is-now-available)). Mesh Terrain may suit interior/overhang biomes, but it is experimental [UNVERIFIED maturity].
5. **Scale-up:** one `FloorSpec.json` per floor (seed, biome, size, mask recipe), with one script that regenerates heightmap → masks → UE landscape → PCG. Seeds and recipes live in git; generated binaries do not.

---

## 4. Dungeon generation with good "flow"

### 4.1 Key techniques and references
- **Cyclic / mission-graph generation (Dormans, *Unexplored*).** Generate an abstract **mission graph** first: start → goal, plus 1–2 **cycles** (lock-and-key loops, shortcut-back loops, "lever opens gate" loops). Then embed it in space. Cycles are what make levels *feel designed*. Unexplored has 5000+ rewrite rules organised into modules with "recipes". Sources: [Boris the Brave: Dungeon Generation in Unexplored](https://www.boristhebrave.com/2021/04/10/dungeon-generation-in-unexplored/), [Graph Rewriting for Procedural Level Generation](https://www.boristhebrave.com/2021/04/02/graph-rewriting/), [PhantomGrammar & Ludoscope](https://www.boristhebrave.com/?p=931). Dormans' original papers on mission/space grammars (2010–2011) are the academic root.
- **Graph → layout with handmade room templates (Edgar).** Edgar-DotNet takes a room-connectivity graph plus authored room templates and finds a non-overlapping layout that honours every connection, including cycles. The Unity version is MIT. Sources: [Edgar-DotNet](https://github.com/ondrejnepozitek/edgar-dotnet), [Edgar-Unity](https://github.com/OndrejNepozitek/Edgar-Unity), [thesis](https://dspace.cuni.cz/handle/20.500.11956/120962). It is 2D, so for multi-story use run it **per floor** and link floors with stair/shaft "connector rooms". It is the best free algorithm to port or borrow (C# → C++ or Python). Edgar-DotNet's own licence is [UNVERIFIED], so check before porting code; reimplementing the published algorithm is safe.
- **Wave Function Collapse (WFC).** It works well for **local detail** (room interiors, corridor dressing, ruined variants) but **poorly for global flow** on its own, because it has no notion of pacing or loops. UE ships an **experimental WFC plugin** ([API](https://dev.epicgames.com/documentation/en-us/unreal-engine/API/Plugins/WaveFunctionCollapse)). An open alternative is [bohdon/WFCPlugin](https://relatedrepos.com/gh/bohdon/WFCPlugin) (2D/3D test levels). Useful pattern: [SideFX WFC dungeon tutorial](https://www.sidefx.com/tutorials/wfc-dungeon-generator/).
- **Room-tile stitching / snap-connector placement.** Rooms have tagged doorway sockets, and the generator places rooms so sockets align, then rejects overlaps (BenPyton's [ProceduralDungeon](https://github.com/BenPyton/ProceduralDungeon) is open source, UE, 3D, room-grid based, and supports multi-level via 3D room bounds). Also [petegilb/reberu](https://github.com/petegilb/reberu) (UE5; licence [UNVERIFIED]). Dungeon Architect (paid) has Snap/Grid-Flow builders inspired by Dormans ([forum](https://forums.unrealengine.com/t/dungeon-architect/28094/2277)), but it is out of budget.
- **UE PCG Shape Grammar.** It is built in (5.4+), works on splines/volumes, and suits **architecture dressing** (wall runs, arcades, stair flights) on top of a layout ([community PCG dungeon tutorial, UE 5.5](https://forums.unrealengine.com/t/community-tutorial-how-to-use-procedurally-generated-content-pcg-basic-artwork-to-create-a-custom-dungeon-using-unreal-engine-5-5/2686198)).

### 4.2 Recommended architecture ("flows well" + multi-story)
1. **Mission graph (Python, seeded):** a small rule set written as data (JSON/YAML grammar). Start with about 10 rules, e.g. *insert lock+key cycle*, *add shortcut loop back to the hub*, *add optional treasure branch*, *place mini-boss before key*. Validate with graph checks (reachability, key-before-lock ordering, critical-path length, number of cycles ≥ 1).
2. **Vertical allocation:** assign graph nodes to storeys. Vertical edges become stair/ladder/shaft/drop-down rooms; one-way drops are excellent cycle closers.
3. **Spatial embedding per storey:** use an Edgar-style placement with **Forma-built room templates** on a fixed grid (e.g. 400 cm module) with standardised door sockets. The templates are authored once as code, so they can be versioned.
4. **UE assembly:** a C++ subsystem reads the layout JSON, spawns room Level Instances or Packed Level Actors, then **PCG** dresses rooms (props, debris, lights) using tags/masks. Keep the generator in C++/DataAssets per AGENTS.md. Python is only for offline authoring/validation.
5. **Metrics gate (logic, not visuals):** path length, cycle count, dead-end ratio, backtrack distance, rooms per key. Fail the build if out of range. Visual flow is still judged by the user in PIE.

---

## 5. Procedural / generative asset tools (free)

### 5.1 Code-CAD (hard-surface)
- **Forma (existing)** stays the default (per `docs/ASSET_SPEC.md`).
- **build123d.** It is **Apache-2.0**, Pythonic (context managers), built on OpenCascade, and exports **STEP/STL/glTF** (the glTF exporter converts Z-up to Y-up). Sources: [repo](https://github.com/gumyr/build123d), [import/export docs](https://build123d.readthedocs.io/en/latest/import_export.html). It is a good fallback or complement for precise boolean/fillet/chamfer parts (armour plates, locks, mechanisms). Its tessellation is CAD-dense, so retopo or decimate in Blender before UE (or rely on Nanite).
- **CadQuery** (Apache-2.0; licence not re-verified here [UNVERIFIED]) is similar and older, and build123d is now generally preferred ([build123d intro](https://build123d.readthedocs.io/en/latest/introduction.html)).
- Agents are **very good** at code-CAD because it is text, diffable and parametric. Quality is high for architectural kits and weapons, and poor for anything organic.

### 5.2 Houdini
- Apprentice is free, but it is non-commercial and its HDAs **cannot** be used via Houdini Engine in UE. Indie is about $269–299/yr ([SideFX compare](https://sidefx.com/games/compare/), [Shade 2026 pricing](https://shade.inc/blog/sidefx-houdini-pricing-2026-fx-core-indie-license-costs)). **Verdict: skip under the $0 constraint**; UE PCG and Blender GN cover most needs.

### 5.3 Blender (free, GPL; outputs are yours)
- Geometry Nodes for parametric props/scatter, plus Mantaflow (already used). Free add-ons worth evaluating for headless use: built-in **Sapling Tree Gen** and **Rock Generator** (bundled extras). Their maturity for production use and current extension-repo availability on 5.x are [UNVERIFIED]. Blender-generated content carries no licence restriction.

### 5.4 Local text/image-to-3D on an RTX 4080 16 GB
| Model | Licence | Local on 16 GB? | Notes |
|---|---|---|---|
| **TRELLIS.2-4B** (Microsoft, Dec 2025) | **MIT** ([HF card](https://huggingface.co/microsoft/trellis.2-4b), [project](https://microsoft.github.io/TRELLIS.2)) | **Borderline.** About 16 GB at 512³; 24 GB recommended by some sources. Community fp16/low-VRAM forks exist ([FP16](https://huggingface.co/ChrisColeTech/TRELLIS.2-4B-FP16), [stableprojectorz Windows fork](https://github.com/IgorAherne/TRELLIS.2-stableprojectorz)) | Image→3D with PBR maps. Official code was tested on Linux only (use WSL2 or a Windows fork). ComfyUI nodes exist ([Comfy docs](https://docs.comfy.org/tutorials/3d/trellis2)). **Best licence fit** |
| **TRELLIS v1** (Microsoft, 2024) | MIT | Yes (about 16 GB) | Older and lower quality, but proven |
| **Hunyuan3D 2.1** (Tencent, Jun 2025) | **Tencent Hunyuan Community Licence.** Territory **excludes the EU, UK and South Korea**; usage restrictions apply ([HF LICENSE](https://huggingface.co/tencent/Hunyuan3D-2/blob/main/LICENSE)) | Shape fits easily (about 6–10 GB); shape+texture is about 16–21 GB+ (sources conflict) | **Legal risk if you sell in the EU/UK**, so avoid for shipped assets. Hunyuan 3.x is hosted-only; 2.1 is the last open weights ([cinevva timeline](https://app.cinevva.com/guides/ai-3d-model-generation-timeline-2026)) [secondary source] |

- **Quality reality (2026):** these models produce good **organic-ish blobs** (rocks, roots, gnarled stumps, corpses, statues, fungus). The meshes are dense and triangulated, the UVs are messy, and the baked lighting needs cleanup. They are **not** game-ready without a Blender pass: decimate/remesh → auto-UV → bake → route through `M_AshenMaster` (per ASSET_SPEC). Hard-surface output is soft and wobbly, so keep using Forma for that.
- **Agent driving:** batch-generate from a manifest of concept images (free local SDXL/Flux concepts, honouring the "free preview first" rule), then use a headless Blender cleanup script and the UE import script. A human must sign off visually.

---

## 6. Recommended stack & learning path

### 6.1 Stack ($0)
- **Orchestration:** git-tracked specs (`FloorSpec.json`, `DungeonGrammar.yaml`, asset manifests) → Python generators → headless Blender/UE scripts. MCP (Unreal native + Blender Lab) is for **interactive exploration only**.
- **Terrain:** own numpy/numba noise + erosion → UE Landscape + PCG biomes (study the City Sample PCG graphs for agent-editable patterns).
- **Dungeons:** mission-graph grammar (Python) → per-storey Edgar-style layout → UE C++ assembler with Level Instances → PCG dressing.
- **Assets:** Forma/build123d for hard-surface; Blender GN for parametric variants; TRELLIS.2 for organic props; Meshy only for hero items after confirmation.
- **Avoid:** free tiers of Gaea, World Machine, World Creator and Houdini for shipped content (licence); Hunyuan3D for shipped content (territory clause); UE 5.9 Preview-only features as hard dependencies until 5.9 ships final.

### 6.2 Learning path (each step is small, verifiable and teaches a "scale-up" skill)
1. **Spike A: agent ↔ editor loop (1–2 days).** Enable Unreal MCP + All Toolsets on the 5.9 build. Open City Sample, have the agent change a PCG graph parameter, then reproduce the same change via a headless Python script. *Learn:* MCP for discovery, scripts for persistence.
2. **Spike B: one terrain tile end-to-end (3–5 days).** Python heightmap (noise + droplet erosion + masks) → UE landscape import → one PCG biome graph driven by the masks. Commit the seed and recipe, regenerate from scratch, and diff. *Learn:* determinism and mask-driven PCG.
3. **Spike C: dungeon graph only (2–3 days).** Python mission-graph grammar with 6–10 rules and validators. Render graphs as images (graphviz) and generate 100 seeds to inspect stats. *Learn:* flow lives in the graph, not the geometry.
4. **Spike D: graph → single-storey layout (1 week).** 5–8 Forma room templates with standard door sockets, an Edgar-style placement, and a UE C++ assembler. The user walks it in PIE (the visual gate).
5. **Spike E: multi-storey.** Add vertical allocation, stair/shaft connector rooms and one-way drops. Gate it with metrics, and the user walks it.
6. **Spike F: organic prop batch.** Install TRELLIS.2 locally (WSL2 or a Windows fork), generate 10 rocks/roots from free concept images, and run the Blender cleanup script → UE. Measure VRAM and time per asset.
7. **Scale-up:** wrap B + D/E in a `build_floor.py --floor N --seed S` that regenerates a whole floor headlessly; then run 5 floors overnight and review them.

### 6.3 Open questions to verify on primary sources
- Exact Unreal MCP toolset list in 5.9 Preview, and whether Unreal Canvas / Fab mesh generation is metered.
- Blender Lab MCP tool list (`readme_tools.rst`).
- Edgar-DotNet licence (for code reuse) and reberu licence.
- TRELLIS.2 real-world VRAM on a 16 GB card at 512³ under Windows.
