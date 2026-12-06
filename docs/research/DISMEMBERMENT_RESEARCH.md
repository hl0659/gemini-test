# Dismemberment & Gore Research — Ashen Spire

*2026-12-06, revised after Gemini review (`docs/proposals/GEMINI_REVIEW_SESSION33.md`). Target: goblin packs with Vermintide 2 / Darktide feel. UE 5.9, solo dev, $0 assets, **non-commercial**, **co-op is a firm decision**.*
*Epic, Fatshark and PC Gamer pages were seen only through search summaries. GitHub repos were cloned and read directly. **[UNVERIFIED]** = check the primary page or run a spike before relying on it.*

## TL;DR
- **Today:** a lethal-only prototype with one cut per kill and 2 hard-coded zones per role. It hides the bone, spawns a **rest-pose static mesh** and plays one sprite burst. No stump cap, wounds, decals, pooling or determinism. **Missing assets fail silently.** **`Hit.BoneName` is always `NAME_None`** (see 1.1).
- **Shipped games:** pre-authored gibs and stump caps per zone, bone scaled to zero, data table gated by power vs. size, small wound-shader budget, pooled decals, and a seeded RPC for co-op.
- **Goblins:** use a data-driven `UAshenGoreProfile` and `UAshenGoreComponent`. Gibs are skinned meshes on the same skeleton that copy the pose at the cut. Blender plane-cuts are driven by one gore contract JSON per creature. Zones go 5 → 9 → 10.

## 1. Current-state audit
### 1.1 Runtime (C++), all in `Source/AshenCombat/Private/`
| Item | Where | Finding |
|---|---|---|
| Entry | `AshenEnemyCharacter.cpp:1614` → `TriggerLethalRagdollAndDismember` `:1671-1836` | Killing blow only. Fires when heavy, overhead, or `BaseDamage >= 36` (`:1690-1692`). |
| Zone choice | `:1703-1775` | Head if overhead, `head` bone or hit above +38 cm. Else **unseeded `FMath::RandBool()`** (`:1707`), which breaks co-op. |
| Hard-coded data | `:1714-1774`, reset `:1913`, ctor `:491-498` | Bones and `/Game/Art/Meshes/Dismemberment/*` paths live in C++. Not a DataAsset. |
| **Silent fallback** | `LoadChunk` `:1710-1713`, ctor `:491-498` | Missing package → `nullptr`, no log, but the bone is still hidden (`:1808`). **Breaks the fail-loudly rule.** |
| Sever | `:1802-1817` | `BreakConstraint` → `TermBodiesBelow` → `UpdateMeshForBrokenConstraints` → `HideBoneByName(PBO_None)`. Helm slot hidden by hand (`:1810-1813`). |
| Severed piece | `SpawnSeveredPhysicsChunk` `:1838-1865` | New `AStaticMeshActor` per death, 25 s lifespan. **No pool, no cap.** |
| Reset | `RespawnForNewDuel` `:1880-1925` | Destroys debris and unhides a fixed bone list. |
| **Hit bone (BUG, confirmed statically)** | `AshenCombatComponent.cpp:1361-1445`; capsule at `AshenEnemyCharacter.cpp:35-53` | Sweeps `ECC_Pawn \| ECC_WorldDynamic \| ECC_PhysicsBody` (`:1362-1365`). Keeps only the **first** hit per `HitActor` (`:1397` check, `:1428` add). The enemy capsule (default `Pawn` profile, `ECC_Pawn`) is hit first, so `Info.HitBoneName = Hit.BoneName` (`:1445`) gets `NAME_None`. The head and zone logic therefore only works through the height fallback. |
| Blood VFX | `AshenEditor/Private/AshenPillar2AssetBuilder.cpp:1012-1024`, used `AshenCombatComponent.cpp:1106-1117` | One 26-sprite burst. No stump spurt, decal or wound. |
| Tests | `Private/Tests/AshenCombatTests.cpp:312-420` | Cover hide, physics and respawn. **Logic only.** |
| Replication | none | — |

### 1.2 Authoring and content
- `tools/blender/rig_and_dismember_golden.py:534-643`:
  - Faces are picked by bone weight `>= 0.42` (`:552-554`), so the cut is jagged.
  - The cap is a triangle fan (`:607-626`) with no cross-section UVs.
  - The pivot is at the bbox centre (`:631-638`), but UE spawns at the bone in rest pose (`AshenEnemyCharacter.cpp:1816`). Expect a pop [needs your eyes in PIE].
  - The body stump exists only in the preview render (`:945`) and is never exported.
- `Content/Art/Meshes/Dismemberment/` holds 6 static meshes (Troll, Hound, Enemy). **There is no goblin asset or role yet.** Roles are at `AshenEnemyCharacter.h:29-32`.
- `.agents/skills/ashen-rig-dismember/SKILL.md` is **removed** because you rejected it. It is staged for deletion.
- `docs/ROADMAP.md:45`: Phase 2D, "death drops and dismemberment", is paused.

## 2. How shipped games do it (brief)
| Game | Method | Source |
|---|---|---|
| Darktide | Template per breed: zone → damage type → random variant, about 15 zones. Each entry has `gib_unit` (outfit variants), `stump_unit` cap at a parent node, `scale_node` set to 0, push force, VFX/SFX and `attach_inventory_slots_to_gib`. Gate: `gibbing_power >= threshold + size`, with `max_extra_hit_zone_gibs = 3`. Wounds: 3 per unit in bind-pose space. Blood decals use a ring buffer. Net: `rpc_minion_gib(...)` plus a **per-unit seeded `PortableRandom`**, and spawns are queued. | [Aussiemon/Darktide-Source-Code](https://github.com/Aussiemon/Darktide-Source-Code): `minion_gibbing_templates/chaos_poxwalker_gibbing_template.lua`, `settings/gibbing/gibbing_settings.lua`, `wounds/utilities/wound_materials.lua`, `blood_manager.lua:86-176`, `minion_gibbing.lua:25-38, 353-355, 369`, `minion_visual_loadout_extension.lua:906, 1080` (architecture reference only) |
| Vermintide 2 | Gibs on every killing blow on PC, crits only on console. A co-op bug stopped clients seeing host gibs. | [devtrackers](https://devtrackers.gg/vermintide2/p/7e705bdf-dismemberment-on-console), [Fatshark forum](https://forums.fatsharkgames.com/t/ps4-no-more-gibbing/32025) |
| L4D2 | Pose-space ellipsoid clips the base mesh in the shader, and an authored wound mesh fills the hole. Up to 2 active wounds. | [GDC 2010 slides](https://www.slideshare.net/alexvlachos/gdc-2010-left4dead2-wounds), [Valve wiki](https://developer.valvesoftware.com/wiki/Infected_(shader)) |
| Callisto Protocol (UE4) | Dismemberment "along certain seams", separate from general damage. | [Twinfinite](https://twinfinite.net/2022/12/the-callisto-protocol-interview-graphics/) |
| Dead Island 2 FLESH | Layered and proprietary [UNVERIFIED internals]. Out of scope. | [PC Gamer](https://www.pcgamer.com/dead-island-2-devs-detail-its-gruesome-procedural-violence-modelling-tech) |

**Takeaway:** fixed seams, pre-authored gibs and caps, a shader wound layer and budgeted VFX and decals. The satisfaction comes from frequency, variety, VFX/SFX timing and physics flop, not runtime slicing.

## 3. UE5 technique choices
- **Use:** pre-split zones + `HideBoneByName` ([API](https://dev.epicgames.com/documentation/unreal-engine/API/Runtime/Engine/USkinnedMeshComponent/HideBoneByName)).
  - Blended seam weights pinch ([UE-220481](https://issues.unrealengine.com/issue/UE-220481)). Fix with 1-2 rigid edge loops on each side of the cut plus a stump cap.
  - Attached components are not hidden ([forum](https://forums.unrealengine.com/t/hidebonebyname-does-not-affect-attached-components/2852162)).
  - Leader-pose and Mutable followers may not inherit the hide [UNVERIFIED] ([forum](https://forums.unrealengine.com/t/customizable-mesh-and-hide-bone-by-name/2319014)).
- **Skinned gib:** a pooled `USkeletalMeshComponent` on the same skeleton plus a cut-down Physics Asset. Copy the source pose with `CopyPoseFromMesh` or `SnapshotPose`, then call `SetAllBodiesBelowSimulatePhysics(root, true)` and apply the impulse. **Do not use `UPoseableMeshComponent`.** Both calls already appear in the repo (`AshenCharacter.cpp:1114`, `AshenAnimInstance.cpp:675`). Whether the pose holds into physics start needs a spike [UNVERIFIED].
- **Reject:**
  - Runtime skinned slicing: it loses skinning, and Epic staff call runtime re-rigging impractical ([forum](https://forums.unrealengine.com/t/cutting-skeletal-meshes-at-runtime/352919)). Paid plugin claims are [UNVERIFIED].
  - Chaos Geometry Collections on characters: they do not skin [UNVERIFIED for 5.9]. Use them for debris only.
- **Wound layer:** an enemy MID with 3 slots of `{pos, radius, type, time}` in ref-pose space, sampled with `PreSkinnedLocalPosition`. C++ converts the world hit through the hit bone into ref-pose space.
- **Blood:** Niagara stump fountain, directional burst and droplets; pooled `UDecalComponent` ring (about 64-128); weapon `BloodAmount` parameter.
  - Base on Epic's free Niagara examples ([news](https://www.unrealengine.com/news/discover-over-50-free-niagara-systems-ready-to-use-in-unreal-engine-5-7)). A blood system in that set is [UNVERIFIED]. Flipbooks come from Mantaflow sims, not hand-made sprites.
- **Physics Asset:** every zone root bone needs a body and a parent constraint. Assert this in `EnsureMonsterPhysicsAssets()` (`AshenPillar2AssetBuilder.h:37`).
- **Co-op (firm):** replicated per-enemy `GoreSeed` (variants via `FRandomStream`) + `uint16 SeveredZoneMask` (`OnRep` applies hides and caps without VFX, covering late join). Server multicasts `{ZoneId, DamageType, QuantDir int8x3, bCrit}`. Gibs, decals and VFX stay local and pooled.
- **OSS refs** (read only, ports untested): [Lim-Young/SkeletalMeshDestruction](https://github.com/Lim-Young/SkeletalMeshDestruction) (MIT, UE 5.6, subsystem pool, DLOD swaps) and [Thyke/Dismemberment](https://github.com/Thyke/Dismemberment) (MIT, UE 5.4, `ULimbData` model). Neither has skinned gibs, caps, wounds or replication.

## 4. Recommended goblin approach
**Zones**
| Phase | Zones | Count |
|---|---|---|
| G1 | head (`neck_01`), upperarm_l/r, lowerarm_l/r | 5 |
| G2 | thigh_l/r, calf_l/r | 9 |
| G3 | waist split (`spine_01`) | 10 |

- **Variants:** slash → clean cap; blunt head → crushed cap, no flying head; overkill → 1-2 extra zones. Goblins are small, so nearly every lethal hit gibs.

**Data and runtime**
- **`Config/Gore/<Creature>.json`** is the single source of truth, read by Blender and by a UE sync script, the same pattern as `GearCatalog.json`. It holds the zone, bone, stump attach bone, cut offset and tilt, push force, threshold, VFX/SFX ids and variants.
- **`UAshenGoreProfile`** (`UPrimaryDataAsset`) is synced from the contract and never hand-edited.
- **`UAshenGoreComponent`:**
  - `ResolveZone(HitBoneName)` walks up the parent bones.
  - `TryGib` runs the gate, then the seeded variant, then:
    1. Hide the bone (`PBO_Term`).
    2. Show the stump cap.
    3. Take a pooled gib, copy its pose and start physics.
    4. Spawn VFX, SFX and decals.
    5. Set the zone in `SeveredZoneMask`.
  - `ResetGore()` replaces the hard-coded list at `:1913`.
  - **Missing mesh, bone or body → `Error` + `ensureMsgf`, and the bone is not hidden.**
- **`UAshenGoreSubsystem`:** gib and decal pools; caps of about 24 gibs and 96 decals (oldest recycled first); N gib spawns per frame; gibs sleep after about 4 s and collide only with WorldStatic.
- **Blender:** refactor `rig_and_dismember_golden.py` in place, or rename it and delete the old path. No per-creature scripts.
  1. Cut with `bmesh.ops.bisect_plane` at the bone plus an offset.
  2. Split off the gib faces.
  3. Fill the caps, inset them and UV them to a shared cross-section atlas.
  4. Make the seam weights rigid.
  5. Export body, gib and cap SKMs (`convert_rig_to_ue5_cm`).
  6. Write a QA JSON and `sys.exit(1)` on failure.
- **Later:** migrate Troll, Hound and Rival, then delete `AshenEnemyCharacter.cpp:1703-1775` and the 6 static chunks.

## 5. Phased steps and verification
| Step | Work | Headless (`-NullRHI` tests / Blender QA JSON) | Owner's eyes in live PIE |
|---|---|---|---|
| 0 | SKILL.md is already removed. Make the silent fallbacks (`:491-498`, `:1710-1713`) log `Error` and skip the hide. | Missing chunk → error logged, bone **not** hidden. | — |
| 0.5 | **Fix the `Hit.BoneName` bug** before zone selection. Either trace a hitbox/PhysicsBody-only channel that ignores capsules, or prefer the `USkeletalMeshComponent` hit with `BoneName != NAME_None` before the `HitActor` dedup (`:1397/:1428`). | A sweep through the capsule and mesh yields a real bone. A head-height hit resolves to `head`. | Hits register where the blade visibly connects. |
| 1 | Goblin asset: sculpt, rig, and a Physics Asset with zone bodies. | Contract bones exist, and each zone bone has a body and a constraint. | Silhouette, deformation. |
| 2 | Gore contract + Blender plane-cut/cap/rigid-seam export (G1). | Gibs are watertight, 0 mixed seam weights, caps have tris, names match, non-zero exit on failure. | Cap look (Blender renders are a preview, not a pass). |
| 3 | Profile sync, component, and pools. **Spike first:** pooled SKM `CopyPoseFromMesh`/`SnapshotPose` → physics. | Zone resolve, gate, same seed gives the same variant, gib bones within 1 cm of the source at spawn, caps hold over 200 kills, reset is clean. | Pose pop, flop, seam hidden, no pinching. |
| 4 | Wound layer, Niagara stump/burst, decals, weapon blood. | Ref-pose wound round-trip, ring reuse, decal cap. | Wound placement, blood readability. |
| 5 | Pack stress: 15-20 goblins, every kill gibs. | Scripted `stat` run: frame time and counts stay within caps. | Feel and hitstop; 60+ fps on the 4080. |
| 6 | G2 legs, G3 waist, blunt variants. | Same test families. | Same. |
| 7 | Co-op: seed and mask replication, multicast. | Two-client PIE: masks equal after host and client kills; late join applies the mask. | Both screens match. |
| 8 | Migrate the legacy roles and delete old code and chunks; Mutable gear on gibs (Phase 2D). | Tests rewritten against the profile. | Gear on severed parts. |

**Risks:** (1) pose copy holding into physics start [UNVERIFIED]; (2) `HideBoneByName` on leader-pose/Mutable followers [UNVERIFIED]; (3) gib frequency vs. pack performance, so caps are mandatory; (4) after the 0.5 fix, `CharacterMesh`/PhysicsAsset collision responses may need tuning so that sweeps hit bodies [needs a test].
