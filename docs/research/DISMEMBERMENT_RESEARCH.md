# Dismemberment & Gore Research — Ashen Spire

*Researched 2026-12-06 for the goblin-pack melee target (Vermintide 2 / Darktide feel). UE 5.9, solo dev, $0 assets, non-commercial, possible friends co-op later.*

**How to read this:** Part 1 is a code audit with file:line citations. Part 2 is the research, with inline sources. Part 3 is the recommendation. This sandbox could not open dev.epicgames.com, forums.unrealengine.com, forums.fatsharkgames.com, pcgamer.com or store.epicgames.com, so those pages were seen only through search summaries. GitHub repos were cloned and read directly. **[UNVERIFIED]** marks claims that need a check on the primary page or a spike test before you rely on them.

---

## TL;DR

- **What exists today:** a lethal-only, one-cut-per-kill prototype. It covers 2 zones per role, with bone names and asset paths hard-coded in C++. On death it calls `HideBoneByName`, spawns a **static mesh in rest pose**, and plays one sprite blood burst. There is no stump cap on the body, no wound shader, no decals, no pooling and no co-op determinism. Missing chunk assets fail **silently**, which breaks the AGENTS.md "fail loudly" rule.
- **What shipped games do:** Darktide's decompiled scripts show the industry pattern. It uses **pre-authored gib meshes and stump caps for each hit zone**. On sever it scales the source bone to zero, attaches a cap to the parent bone, and fires a VFX/SFX bundle. A data table maps zone and damage type to variants, gated by a threshold that adds attack power and enemy size. A small **wound-shader** budget (3 per enemy) and pooled blood decals finish the effect. Co-op sends one compact RPC, and every client runs the same choice from a shared seed. Runtime slicing of skinned meshes is not what Fatshark, Valve or Striking Distance used.
- **Recommendation for goblins:** do it data-driven: `UAshenGoreProfile` DataAsset + `UAshenGoreComponent`.
  - Phase 1: **5 sever zones**: head, both upper arms, both forearms.
  - Phase 2: **+4 leg zones and a waist split**, for 10 in total.
  - Gibs are **skinned skeletal meshes on the same skeleton**, so they keep the pose they had at the moment of the cut.
  - The Blender pipeline is the existing `rig_and_dismember_golden.py`, refactored to cut on planes instead of weight thresholds and driven by one gore contract JSON per creature.

---

## Part 1 — Audit of the current state

### 1.1 Runtime (C++)
| Item | Where | Notes |
|---|---|---|
| Lethal dismember entry | `Source/AshenCombat/Private/AshenEnemyCharacter.cpp:1614` → `TriggerLethalRagdollAndDismember` `:1671-1836` | Runs only on the killing blow. Eligible when the hit is heavy, an overhead, or `BaseDamage >= 36` (`:1690-1692`). |
| Zone choice | `:1703-1775` | The head is chosen on an overhead, a `head` bone hit, or a hit height above +38 cm. Otherwise it is **`FMath::RandBool()`** (`:1707`), which is not seeded and so not deterministic for co-op. Each role has 2 zones: Troll head/forearm, Hound `neck2`/`tail2`, Rival `head`/`lowerarm_r`. |
| Hard-coded data | `:1714-1774`, reset list `:1913`, ctor loads `:491-498` | Bone names and `/Game/Art/Meshes/Dismemberment/*` paths live in C++. Nothing is data-driven, which goes against "C++ + DataAssets". |
| **Silent fallback** | `LoadChunk` lambda `:1710-1713`, ctor `:491-498` | A missing package returns `nullptr` and logs nothing. The bone is still hidden (`:1808`), so the limb just disappears with no error. **This breaks the AGENTS.md "fail loudly" rule.** |
| Sever mechanics | `:1802-1817` | `BreakConstraint` → `TermBodiesBelow` → `UpdateMeshForBrokenConstraints` → `HideBoneByName(bone, PBO_None)`. The helm slot is hidden by hand on decapitation (`:1810-1813`). |
| Severed piece | `SpawnSeveredPhysicsChunk` `:1838-1865` | A fresh `AStaticMeshActor` is spawned on every death. It has a 25 s lifespan, **no pool and no global cap**, and only ignores pawn collision. The weapon and shield are dropped the same way (`:1777-1790`). |
| Respawn/reset | `RespawnForNewDuel` `:1880-1925` | Destroys debris and unhides a fixed list of bones. |
| Hit bone source | `AshenCombatComponent.cpp:1362-1372, 1445` | A multi sphere sweep against Pawn/WorldDynamic/PhysicsBody fills `HitBoneName` from `Hit.BoneName`. This works only when the physics-asset body is hit rather than the capsule [UNVERIFIED in PIE]. |
| Blood VFX | `AshenEditor/Private/AshenPillar2AssetBuilder.cpp:1012-1024` (`NS_Ashen_Blood_Hit`), used at `AshenCombatComponent.cpp:1106-1117` | One procedurally built sprite burst (26 sprites, translucent). There is no stump spurt, no decal and no wound mask. |
| Knockdown ragdoll | `AshenEnemyCharacter.h:40-141`, `AshenAnimInstance.h:87-200` | Separate from gore. It has a get-up pose blend, which is useful for later non-lethal hit reactions. |
| Tests | `Private/Tests/AshenCombatTests.cpp:312-420` | Checks that the bone is hidden, physics is on and respawn restores state. These prove **logic only**, not looks. |
| Replication | none in the gore path | The game is single-player today. |

### 1.2 Authoring (Blender) and skill
- `tools/blender/rig_and_dismember_golden.py:534-643` (`extract_severed_chunk_and_stump`):
  - **Selection:** it picks faces by dominant bone weight `>= 0.42` (`:552-554`). This gives a jagged cut that follows the skin-weight falloff, not a designed cut line.
  - **Cap:** the cap is a **triangle fan to the centroid** after smoothing the boundary (`:607-626`), so it has no designed flesh/bone cross-section UVs.
  - **Pivot:** the pivot is moved to the **bounding-box centre** (`:631-638`). UE then spawns the chunk at the **bone** transform (`AshenEnemyCharacter.cpp:1816`), and the chunk mesh is in **rest pose**. Expect a visible position and rotation pop at spawn, worst on bent limbs [inferred from code, needs your eyes in PIE].
  - **Body stump:** only shown in the Blender preview render, as a UV sphere at `:945`. Nothing is exported, so the UE body has **no stump cap**.
- `.agents/skills/ashen-rig-dismember/SKILL.md` is **stale**:
  - It targets UE 5.8.
  - It references `OnFatalBlowDismember` / `ResetEnemy` (step 4.3), `tools/verify_visuals.ps1` and `tools/blender/upgrade_vault_guardian_golden_rig.py`. None of these exist in the repo.
  - It tells agents to "directly inspect" PNG renders as a visual gate, which conflicts with the rule that only your eyes in PIE can pass a visual.
- Content: `Content/Art/Meshes/Dismemberment/` holds 6 static meshes (Troll head/arm, Hound head/tail, Enemy helm/arm). **There is no goblin asset or goblin role yet.** Roles are RivalSwordsman, PackSwarmer (Ash Hound) and HeavyBrute (Troll), at `AshenEnemyCharacter.h:29-32`.
- Roadmap: `docs/ROADMAP.md:45` lists Phase 2D, "clean death drops and dismemberment", which is paused until commits 3-5 pass your PIE check.

**Honest summary:** the prototype proves the UE calls (hide, break constraint, spawn). It is not yet a gore system. It has no data model, no stump caps, no pose-matched gibs, no wound or decal layer, no budgets or pooling, no determinism, and it fails silently. The approach is right (pre-cut pieces plus bone hide). The assets and the architecture need rework.

---

## Part 2 — Research

### 2.1 How shipped games do it

**Darktide (Fatshark, Bitsquid/Stingray).** This is the best primary evidence found. It comes from community-decompiled game scripts, [github.com/Aussiemon/Darktide-Source-Code](https://github.com/Aussiemon/Darktide-Source-Code). Read them for architecture only and do not copy code.
- **A template per breed, keyed by hit zone and then by damage type.** Example: `scripts/managers/minion/minion_gibbing_templates/chaos_poxwalker_gibbing_template.lua`.
  - The zones are head; whole, upper and lower arm on each side; whole, upper and lower leg on each side; `torso_sever` and `torso_full`. That is about 15 gib types.
  - Each zone has a list of variants per damage type (sawing, explosion, warp, crushing and so on), and one variant is picked at random.
- **Every entry is pre-authored**, with these fields:
  - `gib_unit`: the severed piece. There are variants for each outfit (`fullbody_a`, `upperbody_b`, …) so armour matches.
  - `gib_flesh_unit`, plus `gib_spawn_node` (`j_neck`).
  - `stump_settings.stump_unit`: a cap mesh such as `head_gib_cap_01`, attached at `stump_attach_node` (`j_spine2`).
  - `scale_node`: the bone that is scaled to zero, which is the same idea as `HideBoneByName`.
  - Push forces for each zone, linked blood VFX at the stump ("fountain"), SFX, and `attach_inventory_slots_to_gib` so a helmet stays on the head.
  - Blunt hits use a different cap (`head_gib_cap_crushed_01`) and no flying piece.
- **Gate:** a gib happens only if `gibbing_power >= zone threshold + character_size`.
  - Thresholds are always=0, light=1, medium=2, heavy=3, impossible=4.
  - Size is small=0, medium=1, large=2.
  - `max_extra_hit_zone_gibs = 3` lets one hit take off several parts.
  - Source: `scripts/settings/gibbing/gibbing_settings.lua`.
- **Wounds:** a shader-parameter system with `NUM_MAX_WOUNDS = 3` per unit, held in a ring buffer.
  - Each wound stores a position (in bind-pose space, via `inverse_root_node_bind_pose`), radius, shape mask, brightness and colour-time.
  - Wound parameters are also applied to stump caps so the colours match.
  - Sources: `scripts/extension_systems/wounds/utilities/wound_materials.lua`, `wounds_extension.lua`, `minion_gibbing.lua:353-355`.
- **Blood decals:** "blood balls" are kept in a ring buffer with `max_per_frame` updates. On impact they spawn projection decals.
  - They are switchable and region-restricted.
  - Source: `scripts/managers/blood/blood_manager.lua:86-176`.
- **Networking:**
  - The server sends `rpc_minion_gib(go_id, attack_direction, damage_profile_id, hit_zone_id, is_crit)` (`minion_visual_loadout_extension.lua:906, 1080`).
  - Each client then runs the same `MinionGibbing:gib` with a **`PortableRandom` seeded per unit** (`minion_gibbing.lua:25-38`). Variant choice therefore matches across clients without sending meshes or transforms.
  - Gib spawns are **queued** (`queue_gib_spawn`, `:369`) to spread the cost over frames.
- **Settings:** players can toggle gibbing, wounds, blood decals and ragdoll interaction ([Steam thread](https://steamcommunity.com/app/1361210/discussions/0/4629233123492660947/?ctp=4), [Fatshark forum](https://forums.fatsharkgames.com/t/gore-system-feedback/62240)).

**Vermintide 2.**
- Developers said they "increased a lot of the dismemberment stuff" for many kill types [via search summary of [PC Gamer](https://www.pcgamer.com/with-new-enemies-new-loot-and-mod-support-warhammer-vermintide-2-is-your-next-big-co-op-game)].
- On PC, dismemberment happens on **every killing blow**. On console it happens only on crit kills, for performance ([devtrackers](https://devtrackers.gg/vermintide2/p/7e705bdf-dismemberment-on-console)).
- There was a co-op bug where **clients could not see host gibs** ([Fatshark forum](https://forums.fatsharkgames.com/t/ps4-no-more-gibbing/32025)). Gore replication needs a test of its own.
- Decompiled scripts also exist ([Aussiemon/Vermintide-2-Source-Code](https://github.com/Aussiemon/Vermintide-2-Source-Code)). They were not read here; the same engine family suggests a similar design [UNVERIFIED].

**Left 4 Dead 2 (Valve, GDC 2010, Vlachos).**
- **Wound meshes are authored separately.** An ellipsoid in **pose space** clips the base mesh in the shader (vertex shader distance → pixel `clip`), and the wound mesh fills the hole.
- Up to 2 active wounds per model, from roughly 54 authored per model, at about 15 vertex-shader instructions.
- Sources: [slides](https://www.slideshare.net/alexvlachos/gdc-2010-left4dead2-wounds), [Valve wiki, Infected shader](https://developer.valvesoftware.com/wiki/Infected_(shader)).
- This is the classic way to show holes without slicing at runtime.

**Dead Island 2 (Dambuster, FLESH).**
- Wounds go through skin, fat, muscle, bone and organs; repeated hits in one spot wear through.
- It handles slashing, stabbing, blunt, melting and burning procedurally. It is proprietary and there is no public talk ([PC Gamer](https://www.pcgamer.com/dead-island-2-devs-detail-its-gruesome-procedural-violence-modelling-tech), [Kotaku AMA](https://kotaku.com/ama-reddit-dead-island-2-weapons-flesh-system-ps5-xbox-1850415887)).
- How it is built is [UNVERIFIED]. It is likely layered mesh volumes plus shaders. It is out of reach for a solo project and not needed for goblin packs.

**The Callisto Protocol (Striking Distance, UE4).**
- The CTO describes **dismemberment "along certain seams"**, kept separate from generalised damage (chunking and blood anywhere on the body) ([Twinfinite](https://twinfinite.net/2022/12/the-callisto-protocol-interview-graphics/)).
- The gore system took about 2.5 years ([GamingBolt](https://gamingbolt.com/?p=521829)).
- So even a high-end UE studio used fixed seams.

**Dead Space / Remake.**
- The original was designed around limb removal ("strategic dismemberment", [Engadget](https://www.engadget.com/2008/06/23/dead-space-loses-limbs-thanks-to-strategic-dismemberment/)).
- The remake adds layered flesh and bone peeling ([PC Gamer](https://pcgamer.com/dead-space-reboot-shows-off-its-super-precise-alien-carving-technology)). Details are [UNVERIFIED].

**Soldier of Fortune (GHOUL).** It had 26 gore zones; SoF2 had 36 damage zones and 16 dismemberment zones ([Wikipedia](https://en.wikipedia.org/wiki/Soldier_of_Fortune_(video_game))). That is the same discrete-zone model, at scale.

**Mordhau.** No primary source was found on its implementation, so it is [UNVERIFIED] and skipped.

**Takeaway:** every documented AAA system uses **fixed, pre-authored seams and gib pieces, stump caps, a shader wound layer, and budgeted decals and VFX**. Runtime arbitrary slicing is a niche gimmick, not how Vermintide-style satisfaction is made. The satisfaction comes from **frequency** (every kill on PC), **variety** (zone × damage type × variants), **VFX/SFX timing** and **physics flop**.

### 2.2 UE5 techniques

**A. Pre-split zones + `HideBoneByName` + spawned piece (recommended).**
- `HideBoneByName` forces the bone's scale to 0, and its children are hidden with it ([API](https://dev.epicgames.com/documentation/unreal-engine/API/Runtime/Engine/USkinnedMeshComponent/HideBoneByName)).
- Vertices with *blended* weights across the seam get pinched toward the joint. [UE-220481](https://issues.unrealengine.com/issue/UE-220481) also reports hidden bones translating to the parent. **Fix by authoring rigid (100 %) weights for 1-2 edge loops on each side of the cut and covering the seam with a stump cap.** That is what Darktide does with `scale_node` + `stump_unit`.
- Attached components and sockets are *not* hidden; hide them yourself ([forum](https://forums.unrealengine.com/t/hidebonebyname-does-not-affect-attached-components/2852162)).
- Leader-pose followers (Mutable gear slots) might or might not inherit the hide [UNVERIFIED]. The current code hides the helm slot by hand, and a forum report says hiding fails on Mutable outfit meshes ([forum](https://forums.unrealengine.com/t/customizable-mesh-and-hide-bone-by-name/2319014)).
- `PBO_Term` (used by the MIT plugin below) removes the physics bodies in the same call. `PBO_None` + `BreakConstraint`, as the code does now, keeps the bodies, so they must be terminated separately, which the code does.

**B. Gib as a skinned mesh instead of a static mesh.**
- Author the gib as a `USkeletalMesh` on the **same skeleton** that contains only the limb verts plus its cap. Give it the creature's Physics Asset, or a cut-down one.
- At sever:
  1. Spawn it from a pool.
  2. Copy the current pose. Options are a one-frame `SetLeaderPoseComponent(Source)` then detach, or `UPoseableMeshComponent::CopyPoseFromSkeletalComponent`, or a copy-pose anim BP.
  3. Call `SetAllBodiesBelowSimulatePhysics(LimbRootBone, true)` and add the impulse.
- The limb leaves in its exact pose and flops naturally (hand and fingers). This fixes the rest-pose pop.
- Exactly which pose-copy method keeps the pose into physics start needs a spike test [UNVERIFIED].

**C. Runtime procedural slicing of skinned meshes.**
- `UProceduralMeshComponent::SliceProceduralMesh` works only on static/procedural geometry. A skinned mesh must first be CPU-skinned into a procedural mesh, which **loses skinning**: the piece can no longer animate or ragdoll.
- Epic staff on the forum call runtime re-rigging impractical ([forum](https://forums.unrealengine.com/t/cutting-skeletal-meshes-at-runtime/352919)).
- Paid plugins claim skinned output: [Slice SkeletalMesh](https://forums.unrealengine.com/t/2633027) (UE 5.6+), [EnGore](https://www.unrealengine.com/marketplace/en-US/product/engore-procedural-dismemberment), [Klian's Gore System](https://www.unrealengine.com/marketplace/en-US/slug/klian-s-gore-system-plugin), [RVsash](https://forums.unrealengine.com/t/rvsash-dynamic-dismemberment-system/2669529), [Fullstag](https://forums.unrealengine.com/t/fullstag-interactive-fullstag-dismemberment/2846627), [ZH Games PDS](https://forums.unrealengine.com/t/zh-games-ue5-procedural-dismemberment-blood-system/2872705). All are paid and their claims are [UNVERIFIED].
- Caps on arbitrary cuts have no designed flesh texture, and the CPU cost grows with goblin pack size. **Not recommended.**

**D. Chaos Destruction (Geometry Collections).** This is built for rigid static fracture. Geometry Collections do not skin to an animated skeleton, so it does not fit characters (Epic docs; general consensus) [UNVERIFIED for 5.9 changes]. At most, use it for static gib *debris* (bone shards).

**E. Geometry Script.**
- Editor-time bone-weight tools exist: `GeometryScript_BoneWeights` covers copy/transfer/compute-smooth-binding ([Python API](https://dev.epicgames.com/documentation/en-us/unreal-engine/python-api/class/GeometryScript_BoneWeights.html)), and there is an [Epic weight-transfer tutorial](https://dev.epicgames.com/documentation/unreal-engine/create-an-action-utility-for-transferring-skin-weights-in-unreal-engine).
- A forum report says "Copy Mesh To Skeletal Mesh" fails on MetaHuman meshes ([forum](https://forums.unrealengine.com/t/geometry-scripting-plugin-and-copy-mesh-to-skeletal-mesh-function/1633997)).
- Verdict: an option for editor-side validation. Blender stays the authoring source of truth.

**F. Wound layer (shader).**
- Use a dynamic material instance on the enemy with N=3-4 wound slots, each a vector4 of position and radius plus a type and time, as in Darktide's 3.
- Positions are stored in **reference-pose (pre-skinned) space**. The material samples the `PreSkinnedLocalPosition` node, and C++ converts the world hit into ref-pose space through the hit bone: `inverse(bone component transform) * ref-pose bone transform`.
- A mask blends blood, gash and flesh textures. An optional `opacity mask` + wound mesh gives L4D2-style holes later.
- Headless-testable: the math, the ring-buffer reuse, and parameter writes.

**G. Blood VFX.**
- Niagara gives you a stump fountain attached to the cap socket (1-2 s), a hit burst along the swing direction, and droplets with collision.
- Floor and wall splats: either C++ traces on hit and death that spawn pooled `UDecalComponent`s (ring buffer with a cap, about 64-128, fade out), or Niagara collision events. The C++ route is simpler to test and matches Darktide's blood-ball ring buffer.
- Weapon blood: a material parameter `BloodAmount` on the blade that rises on hit and decays.
- Free assets:
  - Epic's free **Niagara examples (50+ systems)** for UE 5.7+ ([Epic news](https://www.unrealengine.com/news/discover-over-50-free-niagara-systems-ready-to-use-in-unreal-engine-5-7)) are a good base for templates. A blood-specific system in it is [UNVERIFIED].
  - Most blood packs found are paid.
  - Flipbooks and splat textures should come from real tools (Blender Mantaflow or EmberGen-style sims, per AGENTS.md), not hand-made sprites.

**H. Physics Asset.**
- Every zone root bone (`head`/`neck`, `upperarm_*`, `lowerarm_*`, `thigh_*`, `calf_*`, `spine_01`/`pelvis` for the waist) needs its own body and a constraint to its parent, so `BreakConstraint`/`TermBodiesBelow` and the gib's `SetAllBodiesBelowSimulatePhysics` have something to act on.
- The existing `EnsureMonsterPhysicsAssets()` (`AshenPillar2AssetBuilder.h:37`) is the right home for a "gore zones have bodies" assertion.

**I. Mutable interplay.**
- Goblins probably do not need Mutable in v1. Use fixed skeletal mesh variants, as Darktide does with its outfit-keyed gib variants.
- For Rivals and John, gear slots need per-zone handling: hide the slot section, or move the gear piece onto the gib (Darktide's `attach_inventory_slots_to_gib`).
- Making gib variants match Mutable-compiled gear is the hard case, so leave it for Phase 2D after goblins.

**J. Co-op replication (cosmetic, client-side).**
- On a lethal hit, the server sends one multicast: `{ZoneId:uint8, DamageType:uint8, QuantDir:int8x3, bCrit}`.
- Each enemy gets a replicated `GoreSeed` at spawn, and every client picks the same variant from a `FRandomStream(GoreSeed)`. This replaces `FMath::RandBool()`.
- For late joiners and relevancy, replicate a `uint16 SeveredZoneMask`. Its `OnRep` applies hides and caps without VFX.
- Gibs, decals and VFX are **never replicated actors**: they are local and pooled.
- Add a test for Vermintide's "client can't see host gib" class of bug.

**K. Open-source references (both read from cloned source).**
| Repo | Licence | Engine | What it does |
|---|---|---|---|
| [Lim-Young/SkeletalMeshDestruction](https://github.com/Lim-Young/SkeletalMeshDestruction) | MIT | UE 5.6 | Data-asset config. `HideBoneByName(PBO_Term)`. Static-mesh limb actors **pooled by a world subsystem**. "DLOD" damage-state mesh swaps per bone (leader-pose or `USkeletalMergingLibrary::MergeMeshes`). There is an AnimNotify to trigger it. Good reference for pooling and the DLOD idea. |
| [Thyke/Dismemberment](https://github.com/Thyke/Dismemberment) | MIT | UE 5.4 | `ULimbData` DataAsset, hides bones down the hierarchy, static-mesh `ALimbActor`, drops the weapon, pre/post events. Small (about 250 LOC). Its data model is a useful reference. |
Neither does skinned gibs, stump caps, wounds or replication. Study them rather than adopting either one [ports to 5.9 not tested].

### 2.3 Blender authoring pipeline (headless, scriptable)
This follows the "code places and cuts, organic art comes from real tools" rule:
- **Organic art (from tools):** the goblin sculpt, textures and rig come from the existing Meshy/rig skill or another source. Flesh and bone cross-section textures, and blood flipbooks, come from photo, scan or sim sources.
- **Code, deterministic:** cut placement, splitting, cap geometry, weights, export and QA.

For each zone, defined in a contract JSON (see Part 3):
1. **Cut plane:** take the bone head plus an offset along the bone axis, with normal = bone axis (± a tilt). Use `bmesh.ops.bisect_plane` on the body mesh to create a clean edge loop. This replaces the weight-threshold selection.
2. **Split:** separate the faces on the child side into the gib mesh. Keep UV0 and materials.
3. **Caps:** fill both boundary loops with `bmesh.ops.triangle_fill` / grid fill, then `inset` (ring of "skin edge") and a slight concave push.
   - Planar-project UVs into a shared **cross-section atlas** (flesh ring, fat, bone dot).
   - The body-side cap becomes the **stump cap mesh**, skinned 100 % to the parent bone and hidden until the sever.
4. **Weights:** make the 1-2 loops on each side of the cut rigid (body side → parent, gib side → child). Validate that no vertex crossing the cut has mixed weights.
5. **Export:**
   - The body SKM, unchanged apart from the extra loops and rigid seam weights.
   - The gib SKMs, as the same armature with only that subtree's verts.
   - The stump cap SKMs.
   - Everything goes out in one FBX batch at UE cm scale, reusing `convert_rig_to_ue5_cm`.
6. **QA JSON:**
   - Gib is watertight (0 boundary edges after caps).
   - Cap tri counts > 0.
   - No mixed seam weights.
   - Bone and zone names match the contract.
   - `sys.exit(1)` on any failure.

Fold this into `rig_and_dismember_golden.py` (or rename it to `build_gore_zones.py` and delete the old path). Do not add per-creature one-off scripts.

---

## Part 3 — Recommendation for goblins

### 3.1 Zones
| Phase | Zones | Count |
|---|---|---|
| G1 | head (cut at `neck_01`), upperarm_l/r (whole arm), lowerarm_l/r (forearm + hand) | 5 |
| G2 | thigh_l/r, calf_l/r | +4 |
| G3 | waist split (`spine_01`): upper torso flies, legs ragdoll | +1 (10 total) |

- **Variants per zone:**
  - Slash: clean cap.
  - Blunt on head: crushed cap with no flying head (Darktide `head_crush`).
  - Overkill: one extra random zone (`max_extra = 1-2`).
- **Goblin is "small":** almost every lethal hit should gib, matching Vermintide's "every killing blow on PC". Non-lethal limb loss can come later.

### 3.2 Data and runtime architecture (C++)
- **`Config/Gore/<Creature>.json` gore contract.** This is the single source of truth, consumed by both Blender and a UE sync script, the same pattern as `GearCatalog.json`. It holds zone ids, bone, parent attach bone, cut offset and tilt, push force, threshold, VFX/SFX ids and variant lists.
- **`UAshenGoreProfile` (UPrimaryDataAsset).** Generated or synced from the contract, so UE never hand-edits it. It holds the zone table: `ZoneId → {Bone, StumpAttachBone, GibMesh[variants], StumpCapMesh[variants], Threshold, PushForce, NS_Stump, NS_Burst, SFX}`.
- **`UAshenGoreComponent`** on `AAshenEnemyCharacter` covers:
  - `ResolveZone(HitBoneName → ZoneId)` through a bone-to-zone map that walks parents.
  - `TryGib(HitInfo)`: power vs. threshold + size, seeded variant choice, then:
    1. Hide the bone (`PBO_Term`).
    2. Show the stump cap.
    3. Take a gib from the pool, copy its pose, start physics, apply the impulse.
    4. Spawn VFX and SFX.
    5. Spawn decals.
    6. Mark the zone in `SeveredZoneMask`.
  - `ResetGore()`, which replaces the hard-coded unhide list at `:1913`.
  - **Loud failures:** a missing mesh, bone or physics body → `UE_LOG(LogAshenGore, Error, …)` and an `ensureMsgf`, and **the bone is not hidden**. Also a test that loads every profile and asserts all assets exist.
- **`UAshenGoreSubsystem` (world):**
  - Pools of gib skeletal-mesh components and decal components.
  - Global caps, for example 24 live gibs, 96 decals and 3 wound slots per enemy; oldest-first recycle.
  - A spawn queue of at most N gibs per frame.
  - Gibs sleep and lose collision after about 4 s, then fade.
  - Gibs block WorldStatic only, not pawns or other gibs.
- **Wound layer:** `UAshenWoundComponent` writes ref-pose wound spheres to the enemy MID (3-slot ring) and to the stump cap.
- **Co-op ready now, at low cost:** a replicated `GoreSeed` and `SeveredZoneMask`, the gib RPC payload from 2.2-J, and `FRandomStream` everywhere instead of `FMath::Rand*`.
- **Migrate the existing roles** (Troll, Hound, Rival) onto `UAshenGoreProfile` once goblins are done. Then delete the hard-coded block (`AshenEnemyCharacter.cpp:1703-1775`) and the six static chunks.

### 3.3 VFX and audio
- **Niagara systems**, built from templates by the existing `AshenPillar2AssetBuilder`, with sim-sourced flipbooks:
  - `NS_Gore_StumpFountain`: attached, 1.5 s, pulsing.
  - `NS_Gore_SeverBurst`: directional along the swing.
  - `NS_Gore_Mist`.
  - `NS_Gore_Droplets`: collision drives the decal spawn.
- **Decals:** 6-10 splat textures, pooled, fading over 30-60 s.
- **Weapon `BloodAmount` parameter.**
- **Audio:** a separate sever SFX for each zone type. Short hitstop (already supported via `bPauseAnims`) only on sever, at about 40-60 ms [tune in PIE].

### 3.4 Phased steps and verification
| Step | Work | Headless-verifiable (`-NullRHI` tests / Blender QA JSON) | Needs your eyes in live PIE |
|---|---|---|---|
| 0 | Fix the current silent fallbacks (`:491-498`, `:1710-1713`) to log `Error` and skip the hide. Update the stale SKILL.md. | Test: missing chunk → error logged, bone **not** hidden. | — |
| 1 | Goblin source asset (sculpt, rig, Physics Asset with zone bodies). | Bones in the contract exist; each zone bone has a PhysicsAsset body and a constraint. | Silhouette, deformation. |
| 2 | Gore contract + Blender plane-cut/cap/rigid-seam export for G1. | QA JSON: watertight gibs, 0 mixed seam weights, cap tris > 0, names match. Exits non-zero on failure. | Cap texture/look (Blender renders are a preview only, not a pass). |
| 3 | `UAshenGoreProfile` sync + `UAshenGoreComponent` + subsystem pools (gib pose copy spike first). | Zone resolution from the hit bone; threshold gating; seeded variant choice is identical for the same seed; gib bone world transforms within 1 cm of the source at spawn; pool caps hold under 200 simulated kills; reset restores everything. | Pose pop, flop, cap seam hidden, no pinching. |
| 4 | Wound layer + stump/burst Niagara + decals + weapon blood. | Ref-pose wound math round-trip; ring-buffer reuse; decal cap enforced. | Wound placement on a moving body; blood readability and amount; decal look. |
| 5 | Pack stress: 15-20 goblins, every kill gibs. | `stat` capture in a scripted PIE run: frame time and gib/decal counts stay within caps. | Feel: frequency, satisfaction, hitstop timing; 60+ fps on the 4080. |
| 6 | G2 legs, G3 waist; blunt crush variants. | Same test families. | Same. |
| 7 | Co-op: seed/mask replication, multicast RPC. | Two-client PIE automation: both clients' `SeveredZoneMask` equal after host and client kills; late-join applies the mask. | Both screens look the same. |
| 8 | Migrate Troll, Hound and Rival; delete legacy code and chunks; Mutable gear on gibs (Phase 2D). | Old tests rewritten against the profile. | Gear on severed parts. |

**Biggest risks:**
1. Whether the pose copy holds into the physics start (step 3 spike) [UNVERIFIED].
2. `HideBoneByName` on leader-pose and Mutable followers [UNVERIFIED].
3. Getting gib frequency against performance right for packs. Vermintide cut it on console, so budget caps are essential.
