# Generation Tooling Research — Ashen Spire

*Researched 2026-12-06 for a solo dev + AI agents (Claude, Gemini). UE 5.9 on Windows / RTX 4080 16 GB, $0 tooling budget. Revised after Gemini's PC-lane review (Session 33 review §1, in git history).*

- **Project context:** a personal, **non-commercial** game. It is never sold and at most shared with friends (`docs/ROADMAP.md`). Non-commercial tool licences are acceptable. Tools below are judged on **technical** limits only: resolution caps, export limits, headless scriptability, watermarks and Houdini Engine limits.
- **Licence caveat (the only one kept):** check each EULA's terms on **sharing builds/outputs with friends**, and any territory clauses, before you share.
- **Sources:** each claim has an inline source. Several primary sites (dev.epicgames.com, digitalproduction.com, cgchannel.com, gamefromscratch.com) could not be fetched from the research sandbox, so they were seen only through search summaries. **[UNVERIFIED]** means check the primary page first.
- **Convergence:** the owner independently reached a similar Remnant-style conclusion: hand-authored room/tile kits assembled by a seeded generator, rather than fully freeform generation.

## 0. TL;DR
| Need | Recommended free path | Agent driver |
|---|---|---|
| Agent ↔ Unreal | **Unreal MCP is already enabled** in `AshenSpire.uproject` on UE 5.9.0. Headless Python commandlets stay the deterministic path | MCP (wired to Gemini's client); `UnrealEditor-Cmd ... -run=pythonscript` |
| Agent ↔ Blender | **Headless `blender -b -P script.py`** is canonical. Blender MCP is **not installed** and is optional later | CLI scripts in git, using the central `BLENDER_EXE` setting |
| Overworld terrain | **UE Landscape + PCG**, fed by **own Python heightmap + erosion**. Gaea 2 Community / World Machine Basic are fine for look-dev, within their caps (§3.1) | Python → 16-bit PNG/RAW → UE import; PCG via MCP |
| Dungeons with "flow" | **Mission graph (cyclic) → Edgar-style room-template embedding → UE C++/PCG assembly of Forma room kits** (Remnant-style) | Python/C++ generator emits JSON → UE spawns |
| Hard-surface props & UCX | **Sculta 0.4.6** (ex-Forma, `tools/forma/`) + **Hullyeah 0.4.0** (`tools/pipeline/make_ucx.py`, 260× faster UCX); **build123d** optional | scripts → `.glb` → `import_forma_to_ue5.py` |
| Organic-ish props | **TRELLIS.2 (MIT)** locally, or **Hunyuan3D 2.1** (§5.4), then Blender cleanup | ComfyUI/Python CLI, batched from a manifest |

## 1. LLM ↔ Blender
- **PC fact (Gemini):** **Blender 5.2.1 LTS** is at `C:\Program Files\Blender Foundation\Blender 5.2\blender.exe` but **not on PATH**. Resolve it through one central `BLENDER_EXE` setting next to `UE5_ROOT`, and fail loudly if it is missing. **No Blender MCP is installed.**
- **Headless bpy is the production path.** Run `"%BLENDER_EXE%" -b [file.blend] --factory-startup -P tools/blender/foo.py -- --args`, exit with `sys.exit(1)` on failure, and use JSON manifests in and JSON reports out (see `tools/blender/onboard_gear.py`). Agents are far more reliable writing parameterised scripts in git than driving a live session.
- **Optional MCP later (for inspection, not production):**
  - **Blender Lab MCP Server** (official, Blender 5.1+, `client ⇐stdio⇒ blender-mcp ⇐TCP⇒ add-on`). It executes AI code without guards. Tool count of about 26 is [UNVERIFIED]. Sources: [blender.org](https://www.blender.org/?p=96198), [readme](https://projects.blender.org/lab/blender_mcp/raw/branch/main/readme.md), [Impress Watch](https://forest.watch.impress.co.jp/docs/serial/blenderwthing/2108446.html), [glama listing](https://glama.ai/mcp/servers/dq930e7q6b). Whether the [Claude Blender connector](https://claude.com/connectors/blender) is this bundle is [UNVERIFIED].
  - **ahujasid/blender-mcp** (MIT; renamed `mcp-for-blender`, PyPI 2.2.6 on 2026-10-28). It had 3 CVEs in Jun 2026, a path-traversal fix in 1.6.5, and now has a "safe mode" ([repo](https://github.com/ahujasid/blender-mcp), [aiwiki](https://aiwiki.ai/wiki/blender_mcp/raw)).
  - MCP is reliable for scene inspection and small edits. "Build me a castle" prompts are demo-ware: they produce non-reproducible meshes, which breaks the single-source-of-truth rule.
- **Geometry Nodes:** build a node group once in a `.blend` library and expose its inputs. Agents then only **set inputs** (`mod["Socket_2"] = v`) and export headlessly. Agent-built node graphs are fragile. [Judgement]

## 2. LLM ↔ Unreal
- **PC fact (Gemini):** UE is **5.9.0, a promoted release** (`++UE5+Release-5.9`, CL `60738873`), not a preview. `AshenSpire.uproject` already enables `ModelContextProtocol`, `ToolsetRegistry`, `AllToolsets` and `LiveCodingToolset`, plus `PCG*`, `StateTree` and `GameplayStateTree`. Unreal MCP is wired to Gemini's client (`unreal-engine` MCP in Antigravity).
- **Background:**
  - Unreal MCP first shipped as an experimental feature in 5.8. It is an in-editor MCP server over local HTTP, and its tools come from toolset plugins ([Epic doc](https://dev.epicgames.com/documentation/unreal-engine/unreal-mcp-in-unreal-editor), [PC Gamer](https://www.pcgamer.com/au/software/unreal-engine-5-8-launches-with-improved-terrain-and-vegetation-tools-a-lumen-lite-option-for-faster-global-illumination-and-for-the-times-we-now-live-in-an-open-standard-plugin-for-llm-systems/), [cryptobriefing](https://cryptobriefing.com/unreal-engine-5-8-mcp-server-support/)).
  - Known 5.8 issues were tools not exposed ([forum](https://forums.unrealengine.com/t/5-8-stable-mcp-is-not-initializing-exposing-tools-was-no-an-issue-in-5-8-preview/2729455)) and a crash fixed in 5.8.1 ([hotfix](https://forums.unrealengine.com/t/5-8-1-hotfix-released/2738864)).
  - Which version first shipped the Unreal Assistant panel is [UNVERIFIED].
- **5.9 additions:** Enhanced Unreal MCP (level creation through asset management and debugging), experimental **Unreal Canvas**, and Fab image/mesh generation with Gemini and Claude Code integrations ([release notes](https://dev.epicgames.com/documentation/unreal-engine/unreal-engine-5-9-release-notes), [forum](https://forums.unrealengine.com/t/2852840), [Creative Bloq](https://www.creativebloq.com/news/unreal-engine-5-9-divides-game-devs-with-an-ai-heavy-update)). **The cost of Fab mesh generation is [UNVERIFIED]**, so treat it like Meshy and confirm before spending.
- **City Sample (2026-08-27)** is built with PCG + Unreal MCP. It is the best free "agent drives PCG" reference ([Epic post](https://www.unrealengine.com/learning/city-sample-gets-a-major-update-with-pcg-and-unreal-mcp-workflows), [doc](https://dev.epicgames.com/documentation/unreal-engine/city-sample-pcg-and-mcp-server-interaction-in-unreal-engine?lang=en-US)).
- **Third-party MCP servers** (only to fill gaps): [runreal/unreal-mcp](https://github.com/runreal/unreal-mcp), [ivanmurzak/unreal-mcp](https://mcpservers.org/servers/ivanmurzak/unreal-mcp), [unreal-engine-mcp](https://pypi.org/project/unreal-engine-mcp/), [VibeUE](https://mcpservers.org/servers/kevinpbuckley/vibeue).
- **Deterministic paths:**
  - Headless commandlet: `UnrealEditor-Cmd.exe Project.uproject -run=pythonscript -script=...` ([Epic Python doc](https://dev.epicgames.com/documentation/unreal-engine/scripting-the-unreal-editor-using-python)). The exact flag spelling is [UNVERIFIED].
  - Remote execution into a running editor: `remote_execution.py` ([wrapper](https://github.com/nils-soderman/unreal-remote-execution)).
  - Remote Control API on port 30010 ([doc](https://dev.epicgames.com/documentation/unreal-engine/remote-control-for-unreal-engine?lang=en-US)).
- **Rule:** use MCP to explore and iterate on PCG. Encode every *keeper* change as a git-tracked script, C++ or DataAsset.

## 3. Terrain generation
### 3.1 Dedicated terrain apps (free tiers, technical limits)
| Tool | Technical limits on free tier | Headless/scriptable? | Verdict |
|---|---|---|---|
| **Gaea 2 Community** | Build resolution reportedly capped at about 1024² [UNVERIFIED] ([FAQ](https://quadspinner.com/Support/FAQ/Licensing), [EULA](https://www.quadspinner.com/PDF/Gaea2.pdf)) | `Gaea.Build.exe` CLI ([docs](https://docs.quadspinner.com/Guide/Build/Swarm.html)), but its automation docs say end-user automation needs Professional/Enterprise ([automation](https://docs.quadspinner.com/Guide/Developers/Automation.html)). Gaea 3 is in RC/beta ([download](https://quadspinner.com/download)) | Good for look-dev and small tiles; weak for an agent-driven pipeline |
| **World Machine Basic** | Output capped at **1025×1025** ([download](https://world-machine.com/download.php)) | CLI build mode on Basic is [UNVERIFIED] | Usable for small tiles / masks |
| **World Creator 2026.4 Community** | **Export disabled** ([CG Channel](https://www.cgchannel.com/tag/world-creator-2026-4/), [Skinbase](https://skinbase.org/news/world-creator-2026-4-released-free-community-edition)) | n/a | Learning only |
| **Houdini Apprentice** | Watermarks and format limits; its HDAs **cannot run in Houdini Engine** in UE ([SideFX compare](https://sidefx.com/games/compare/)) | hython, within Apprentice limits | Offline only, no in-UE HDAs |
| **Rootcause (`wrong.systems`)** | v0.1.0, MIT/Apache-2.0; analytical erosion, hydrology/flowmaps, graded pads for Sculta, Pivot Painter 2.0 trees, UE5 shader kits ([docs](https://wrong.systems/rootcause/)) | Pure-Rust CLI + WASM + stdio MCP (`rootcause mcp`) | **Watch-list for Milestone C/D** — no standalone public GitHub repo yet (2026-12-07) |
| **UE Landscape + PCG** | None beyond the engine | Python + MCP + PCG graphs | **Primary** |

- **Conclusion:** none of these is excluded on licence grounds any more. The main path is still **own scripts + UE**, because those give deterministic seeds, no 1024² cap, no HDA/Engine limit and full headless control.

### 3.2 Recommended pipeline
1. **Macro shape:** Python/numpy domain-warped fBm/ridged noise plus designer masks. Interior floors suit bowl/cavern shapes with ring cliffs that hide the edges. [Judgement]
2. **Erosion:** a numpy/numba droplet eroder (about 200 lines, agent-written) at 2017² runs in minutes on a 13900K. Add thermal erosion and a stream-power/flow pass. [Judgement] References: [terra](https://github.com/QuentinWach/terra), [hydraulic-erosion](https://github.com/10Kaiser10/hydraulic-erosion), [realistic_terrain](https://github.com/TLabAltoh/realistic_terrain), [kosmos](https://github.com/kaylendog/kosmos). Naive GPU ports have a race condition ([LIRIS](https://perso.liris.cnrs.fr/eric.galin/Doc/Heightfield/class_g_p_u_hydraulic_erosion_particle.html)).
3. **Outputs:** a 16-bit heightmap at a UE-legal size (2017², 4033²), plus flow/deposition/slope/curvature masks for layer weights and PCG density.
4. **UE import:** a `LandscapeEditorSubsystem` commandlet, then PCG biome graphs. 5.8+ adds non-destructive PCG modifiers and **experimental Mesh Terrain** ([80.lv](https://80.lv/articles/unreal-engine-5-8-is-out-today-with-big-optimization-improvements-and-mesh-terrain/), [Epic 5.8](https://www.unrealengine.com/en-US/news/unreal-engine-5-8-is-now-available)). Mesh Terrain maturity is [UNVERIFIED].
5. **Scale-up:** one `FloorSpec.json` per floor (seed, biome, size, masks). Seeds and recipes live in git; generated binaries do not.

## 4. Dungeon generation with good "flow"
- **Mission graph first (Dormans / *Unexplored*):** start → goal with 1–2 **cycles** (lock-key, shortcut-back, lever-gate). Sources: [Boris the Brave: Unexplored](https://www.boristhebrave.com/2021/04/10/dungeon-generation-in-unexplored/), [graph rewriting](https://www.boristhebrave.com/2021/04/02/graph-rewriting/), [PhantomGrammar](https://www.boristhebrave.com/?p=931).
- **Graph → layout with authored room templates (Edgar):** [Edgar-DotNet](https://github.com/ondrejnepozitek/edgar-dotnet), [Edgar-Unity (MIT)](https://github.com/OndrejNepozitek/Edgar-Unity), [thesis](https://dspace.cuni.cz/handle/20.500.11956/120962). It is 2D, so run it per storey. The Edgar-DotNet licence is [UNVERIFIED]; reimplementing the algorithm is safe. This hand-authored-kit approach matches the owner's Remnant-style conclusion.
- **WFC** is good for local detail but weak for global flow. Options: [UE experimental WFC](https://dev.epicgames.com/documentation/en-us/unreal-engine/API/Plugins/WaveFunctionCollapse), [bohdon/WFCPlugin](https://relatedrepos.com/gh/bohdon/WFCPlugin), [SideFX tutorial](https://www.sidefx.com/tutorials/wfc-dungeon-generator/).
- **Snap-connector rooms:** [BenPyton/ProceduralDungeon](https://github.com/BenPyton/ProceduralDungeon) (UE, 3D, multi-level) and [reberu](https://github.com/petegilb/reberu) (licence [UNVERIFIED]). Dungeon Architect is paid ([forum](https://forums.unrealengine.com/t/dungeon-architect/28094/2277)).
- **PCG Shape Grammar** (5.4+) handles architecture dressing ([tutorial](https://forums.unrealengine.com/t/community-tutorial-how-to-use-procedurally-generated-content-pcg-basic-artwork-to-create-a-custom-dungeon-using-unreal-engine-5-5/2686198)).
- **Architecture:**
  1. Seeded Python grammar (about 10 rules) plus validators: reachability, key before lock, at least 1 cycle.
  2. Vertical allocation into storeys, with stairs/shafts/one-way drops as cycle closers.
  3. Edgar-style placement of Forma room templates on a 400 cm grid with standard door sockets.
  4. A C++ subsystem spawns Level Instances, then PCG dresses the rooms.
  5. A **metrics gate** (path length, cycles, dead-end ratio). The user walks it in PIE as the visual gate.

## 5. Procedural / generative asset tools
- **Code-CAD & Mesh Conditioning:**
  - **Sculta 0.4.6** (renamed successor to Forma, GPL-3.0 offline CLI) stays the default (`docs/ART_DIRECTION.md`, `tools/forma/`); adds `sculta lint` and multi-part `--scene --render`.
  - **Hullyeah 0.4.0** (MIT/Apache-2.0, pure-Rust/WASM) is the default `UCX_*` backend in `tools/pipeline/make_ucx.py` (225 ms vs 58.7 s CoACD, preserves `MI_Ashen_*` materials, imports as native UE 5.9 convex elems). Keep **Blender Cycles** (`ashen-lookdev-bake`) for hero/monster organic sculpts (`voxel_remesh(res=96)` melts fine facial/fur detail).
  - **build123d** is Apache-2.0, OpenCascade-based and exports STEP/STL/glTF with a Z-up→Y-up conversion ([repo](https://github.com/gumyr/build123d), [docs](https://build123d.readthedocs.io/en/latest/import_export.html)). Its output is CAD-dense, so decimate it or use Nanite.
  - **CadQuery** is the older alternative (licence [UNVERIFIED]; [intro](https://build123d.readthedocs.io/en/latest/introduction.html)).
- **Houdini:**
  - Apprentice is now allowed licence-wise, but its HDAs cannot run through Houdini Engine in UE, and outputs are watermarked/format-limited. It is only useful as an offline tool that exports plain meshes or heightfields.
  - Indie (about $269–299/yr; [compare](https://sidefx.com/games/compare/), [pricing](https://shade.inc/blog/sidefx-houdini-pricing-2026-fx-core-indie-license-costs)) is out of the $0 budget.
  - UE PCG and Blender GN cover most needs.
- **Blender:** GN, Mantaflow, and the bundled Sapling Tree Gen / Rock Generator. The 5.x availability of those add-ons is [UNVERIFIED].

| Image→3D model (local, 16 GB) | Licence | Fits 16 GB? | Notes |
|---|---|---|---|
| **TRELLIS.2-4B** | MIT ([HF](https://huggingface.co/microsoft/trellis.2-4b), [project](https://microsoft.github.io/TRELLIS.2)) | Borderline (about 16 GB at 512³). Low-VRAM options: [FP16](https://huggingface.co/ChrisColeTech/TRELLIS.2-4B-FP16), [Windows fork](https://github.com/IgorAherne/TRELLIS.2-stableprojectorz) | PBR output; officially Linux-only; [ComfyUI](https://docs.comfy.org/tutorials/3d/trellis2) |
| **TRELLIS v1** | MIT | Yes | Older, proven |
| **Hunyuan3D 2.1** | Tencent Community Licence ([LICENSE](https://huggingface.co/tencent/Hunyuan3D-2/blob/main/LICENSE)) | Shape only: about 6–10 GB (fits easily). Shape + texture: about 16–21 GB+ (sources conflict) | Now a **viable option**. The EULA has a territory clause (excludes EU/UK/South Korea), so check it for you and anyone you share with. It is the last open-weights release; 3.x is hosted-only ([cinevva](https://app.cinevva.com/guides/ai-3d-model-generation-timeline-2026)) [secondary source] |

- **Quality:** these models give good organic blobs, but the meshes are dense with messy UVs. Every result needs decimate → UV → bake → `M_AshenMaster` before use. Hard-surface output is soft and wobbly, so use Forma for that. A human signs off visually.

## 6. Stack & learning path
- **Stack ($0):**
  - **Orchestration:** git specs → Python → headless Blender (`BLENDER_EXE`) / UE scripts. MCP is for exploration only.
  - **Terrain:** own noise + erosion → Landscape + PCG. Gaea/WM free tiers are optional for look-dev.
  - **Dungeons:** grammar → Edgar-style layout → C++ assembler → PCG.
  - **Assets:** Forma/build123d, Blender GN, TRELLIS.2/Hunyuan3D, and Meshy for hero items only after confirmation.
  - **Avoid on technical grounds:** World Creator Community (no export); Apprentice HDAs in UE (blocked in Engine); depending on Fab generation until its cost is known.
- **Learning path:**
  1. **Spike A (1 day):** MCP is already enabled, so just smoke-test it. Have an agent tweak a City Sample PCG parameter, then reproduce the change in a headless script.
  2. **Spike B:** one terrain tile end-to-end, then regenerate it from its seed and diff.
  3. **Spike C:** mission-graph grammar only; render 100 seeds with graphviz and inspect the stats.
  4. **Spike D:** graph → single-storey layout with 5–8 Forma rooms. The user walks it in PIE.
  5. **Spike E:** multi-storey layouts with connectors and one-way drops, gated by metrics plus a PIE walk.
  6. **Spike F:** TRELLIS.2/Hunyuan3D batch of 10 rocks/roots → Blender cleanup → UE. Measure VRAM and time per asset.
  7. **Scale-up:** `build_floor.py --floor N --seed S`, then 5 floors overnight.
- **Open questions:** the 5.9 Unreal MCP toolset list and Fab/Canvas metering; the Blender Lab MCP tool list; Edgar-DotNet/reberu licences; TRELLIS.2 VRAM on Windows at 16 GB; Gaea Community's real resolution cap and CLI access; each tool's EULA terms on sharing with friends.
