# Ashen Spire — Decisions

The one record of Hayden's design and scope calls. Agents maintain this file; Hayden makes the calls in chat. When a
call changes, edit it here in place (git history keeps the old wording). Long-term vision that is not yet a scheduled
build lives in `docs/vision/GAME_SYSTEMS_DESIGN.md`; lore in `docs/WORLD_BIBLE.md`; active gameplay direction in
`docs/DESIGN_BIBLE.md`; the active task in `docs/ROADMAP.md`.

## Project-wide (Hayden, 2026-12-06)
- **Personal, non-commercial game.** Never sold; at most shared with friends. Non-commercial tool licences are OK
  (still check each licence's terms on *sharing* builds with friends).
- **Asset spend rule (updated 2026-12-07):** Generation + free/non-commercial tools + Meshy (with approval) by default; Hayden purchased **$37.96** of Fab animations + combat SFX staged in external UE 5.9 vault `D:\UE5\fabs\AshenFabVault` alongside 13 free animation/fauna/VFX packs (full manifest in `docs/ASSET_SOURCES.md`; Hayden sign-off required before any further spend). Keep tone **wide-spectrum grounded fantasy** (not grimdark-only).
- **Co-op is a design target.** All new gameplay code is server-authoritative: the server decides hits, damage, AI and
  abilities; clients receive results. Gore/VFX are cosmetic and simulated per client. Existing code is converted as it
  is touched (AI first; `docs/research/ENEMY_AI_RESEARCH.md` phase 7). Up to 3 players in the host's world, on
  expeditions and dungeons; no shared persistent world; no "player 0" assumptions. Implemented and tested after the
  vertical slice.
- **Design docs are the long-term vision, not the backlog.** Nothing from `docs/vision/GAME_SYSTEMS_DESIGN.md` is built
  until an earlier milestone shows it is needed.
- **Agents may author anything, character motion included** (`AGENTS.md` rule 5). Hayden judges every visual result in
  live PIE.
- **Docs and chat:** rules live in `AGENTS.md` rule 10 (doc length, chat brevity, agents maintain docs, design choices
  raised to Hayden in chat).
- **Asset sources** (FBX, `.blend`, Meshy downloads) may stay on Hayden's PC; list each in `docs/ASSET_SOURCES.md`.
- **Real UE5 Foundations Standard (Hayden, 2026-12-08):** No band-aid runtime hacks (`LoadSynchronous` at hit time, hardcoded C++ weapon DataAssets, or legacy placeholder synth MetaSounds mixed into real combat). Every combat subsystem uses real UE5 architecture: `UAshenAudioSubsystem` (SoundMix/SoundClass/Attenuation/Concurrency + per-event cooldowns + `DA_CombatAudioConfig` + curated/layered `cplomedia` SoundCues), `UAshenCombatVFXSubsystem` (preloaded Niagara + bounded 48-slot 60 s fading damage-scaled multi-splat `BloodDecals` ring buffer with `MI_Blood_Trail` restricted to vertical walls, large `MI_Blood_PoolFootprints` reserved for lethal kills, and `bReceivesDecals=false` on characters — **Blood decals Hayden-approved 2026-12-08**), reusable per-combo-node `FAshenComboCameraFeel` (windup anticipation, whip roll, FOV snap, body lunge, hit-confirm kick authored on any `UWeaponDataAsset`; `+35%` pass **Hayden-approved 2026-12-08**, open to pre-final tuning), and on-disk `UPrimaryDataAsset`s registered in `AssetManagerSettings` (`CookRule=AlwaysCook`) as the sole source of truth with fail-loud error logging (no silent C++ fallback).
- **`.agents/skills/ashen-rig-dismember` rejected and deleted.** Dismemberment is redesigned from
  `docs/research/DISMEMBERMENT_RESEARCH.md`.

## Studio workflow (Hayden, 2026-12-14)
- **Studio workflow approved** (rules in `AGENTS.md` v3.0): John (PM bot) owns `docs/ROADMAP.md` and Review Builds;
  Kael gates the Code lane; Tychus gates the Art/Animation lane; Mira (Codex) is the advisory AI critic. The
  Claude/Gemini alternating pairing is retired.
- **Gate-approved** sits between Checked and Hayden-approved; only Hayden-approved closes visual work.
- **Review Builds are daily for now** (early stages); more autonomy once Floor 1 is set up well.
- **Hayden decides** feel and taste, design calls, money/credits, golden-image baselines, and what reaches `main` —
  not tooling, refactors, build health, or anything a measurement can judge.
- **Ash Hound parked to Milestone C.** From the Ash Hound work only the shared retargeter merges.
- **On trial:** "Hayden 2026-12-15: codebase-map check rule and anim slop gate thresholds (Config/QA/anim_slop_thresholds.json) adopted on trial; final sign-off after the full animation audit results."

## Milestone A scope (Hayden, 2026-12-06)
One one-handed sword, first person only, so the early gates test melee feel and nothing else.

| Item | Call | Why |
| --- | --- | --- |
| Test weapon | Arming sword (one-handed) | A 118 cm longsword held one-handed only makes sense with something in the off-hand; the arming sword is the historical one-handed knightly sword. |
| Shield | Deferred; core to the Knight specialization, returns with the Knight (removed from player, enemies and Rival in Milestone A) | Doubles the grip work; caused most 1P framing/clipping problems (view blocking, strap vs. gauntlet cuff, fingers through the boss). |
| Longsword | Deferred, returns later as a true two-hander | Two grips plus off-hand IK held through every swing. |
| Spells | Out of Milestone A | Spells come from multiclassing, a later feature. |
| Free off-hand | Loose fist near the chest in guard, out of frame during swings | It can't hang at the side in first person. |
| Third-person camera | Not in Milestone A | Combat is always first person; an exploration-only 3P camera comes later. |

- **One-handed Sword moveset (VT2 Kruber 1H Sword — Hayden, 2026-12-08):** 7-node branching flowchart stored on disk in `DA_Weapon_ArmingSword` using `FName` NodeIds: `L1` (diag R→L) → `L2` (diag L→R) → `L3` (single-target armor-piercing vertical overhead chop) → `L1`; `H1` ↔ `H2` (wide horizontal heavy sweeps R→L / L→R); mixups `L1→H2`, `L2→H1`, `H1→L2`, `H2→L3`; `Push` = Sasuke-style open-left-palm flat against the horizontal blade shoving forward (**Hayden-approved 2026-12-08**; `BlockLoop` stays right-hand-only with left hand out of frame); `PushAttack` = fast diagonal sweep chaining into `L3` or `H1`; `bUnblockable` reserved for spells.
- **Grounded VT2 Push Stagger (Hayden, 2026-12-09 — reverses A3 airborne shove `940 cm/s + 175 lift`):** Block-Push and Kick shove enemies backward **on their feet** (`Z=0`, `MOVE_Walking`, `max ΔZ <= 5 cm`) via CMC `FRootMotionSource_ConstantForce` (`Override`, `IgnoreZAccumulate`, content decay curve `/Game/Data/Combat/Curve_PushStaggerDecay`) scaled by `MassScale`, targeting VT2 body-height recoil ratios (`~0.50–0.90×` body height = `~72–130 cm` for Floor 1 Goblins over `~0.38 s`, `0.68 s` stagger lock) with immediate directional hit-react montage crossfade (never hard-stopping montages at `0.0 s` into an airborne glide).
- **VT2 Per-Weapon Block Coverage Arc & Hit-Anchored Sparks (Hayden, 2026-12-09):** Weapons will eventually carry VT2-style block coverage expressed as a percentage of `360°` (distinct per weapon/shield); parry and block sparks should stay charted to where the incoming hit actually connects on the block volume rather than pinned to a fixed screen/1P-blade position.
- **Base warrior kit** (Q/E, any one-handed melee weapon; the base kit carries players for a long time):
  **Kick (Q, replaces Shield Charge)** — left-leg teep front kick to belly/lower-sternum height (`1.18–1.34 m`, works
  with anything in the right hand), authored in **FK on the kicking leg** as knee-lift chamber (`0.18 s` windup, knee
  high, shin tucked) → straighten almost fully at the knee (≤15° bend) & pelvis forward push inside the `0.18–0.30 s`
  Active window (`0.12 s` active + `0.45 s` recovery, total `0.75 s`, weighted hold + retract); locks out sword swings
  until complete. **1P visibility (Hayden, 2026-12-07):** hybrid — keep leg near top of belly/sternum (`~1.30–1.34 m`)
  + local-only `~6–8°` 1P camera pitch dip (`7.5°` in `AAshenCharacter::CalcCamera` via `ComputeKickCameraPitchDipDeg`)
  so the boot rises cleanly into lower-center view without kicking over goblins. **Strength-scaling impact (2026-12-07):** scales via a Strength check (like the earlier
  Shield Charge) — low STR guard-breaks weak-enough opponents; high STR delivers ragdoll knockback/launch.
  **Battle surge (E)** — clean damaging melee hits (capped at once per swing, not Push), blocks and parries build a
  server-authoritative meter (~8 events at 12.5 each → 100); spending it gives 6 s of +25% melee attack speed (sword
  only, not Kick) and no flinching (full posture break and lethal hits still apply).
- **Drawn-sword idle fidgets (2026-12-07):** reserved for enemy NPCs / 3P only; 1P `GuardIdle` stays clean and steady.
- **1P Guard Idle framing (Hayden, 2026-12-07 — "good enough for now", kept untouched):** right sword hand pulled back
  so only the first three fingers + thumb and crossguard sit in frame (pommel/pinky below bottom edge, straight wrist);
  empty left off-hand pulled back slightly less with thumb/index ridge angled up-inward. Brief off-hand brace on L1
  windup is approved before clearing out of frame during the slash.
- **1P Rig Architecture & Combat Kinematics (Hayden, 2026-12-07 — supersedes single-mesh 1P IK overlay):**
  - **Split-Rig committed (`a16/mutable-arms1p` + `a16/split-rig`, upgraded to 3-component `Body1P` on `a0/mutable-body1p-lookdown`, Hayden Option 1 2026-12-08):** Three-component UE 5.9 Mutable `CO_Ashen_Hero_Base`:
    1. `"Arms1P"` (`FirstPersonArmsMesh`): owner-only camera-attached arms/sleeves/gauntlets/weapon (`BaseBody + Chest + Hands + Shoulders` clipped by `SM_ClipHull_1PBodyMask` with `_A1P` tags, rendered via `EFirstPersonPrimitiveType::FirstPerson` + `FirstPersonFieldOfView=84°` / `FirstPersonScale=0.45`).
    2. `"Body1P"` (`FirstPersonBodyMesh`): owner-only `LeaderPose` follower of `GetMesh()` (`BaseBody + Chest + Legs + Feet + Waist` clipped by `SM_ClipHull_1PUpperBodyMask` with hull `z_cut=138.0 cm` and `_B1P` tags — yielding `max_z=140.8 cm` bare / `151.2 cm` coarse Gambeson straddle, zero raised collar `>152.5 cm`, `bDisablePostProcessBlueprint=true` so twist is never double-applied) for look-down & 3P Kick with zero hollow neck hole and zero collapsed shoulder blobs, paired with `LookDownEyeOffsetCm=(28, 0, 2)`, `LookDownFullPitchDeg=58°`, and `LookDownMinPitchDeg=-80°` (`ViewPitchMin`, restored on leaving local 1P).
    3. `"Body"` (`GetMesh()`): canonical intact full 3P body centered at `(0, 0, -96)` with ZERO `HideBoneByName` hacks — set `OwnerNoSee(true)` + `bCastHiddenShadow=true` + `AlwaysTickPoseAndRefreshBones` ONLY when `IsLocalFirstPersonViewer()` (restoring the full armed local world shadow), while co-op teammates, listen-server copies, and external inspection cameras see the intact 3P body + head + weapon.
  - **1P Sword Motion Source & Cleanup (2026-12-07):** Runtime Two-Bone IK arm driving and spine-pitch follow (`FAshen1PViewLayerState`) deleted on `a16/split-rig`. Hayden approved and purchased **$37.96** of Fab animation + combat SFX packs staged in `$ASHEN_FAB_VAULT` (Exouch 1P Sword $13.99, AniBearlee 3P 1H Sword $18.99, SoerGame 3P Sword $2.49, SoerGame Monsters $2.49, cplomedia Combat SFX $2.49 — plus 13 free Motifect/Animaster/Mega Spear/Rolling/fauna/VFX packs; full manifest in `docs/ASSET_SOURCES.md`) alongside local NVIDIA GEM-X (`tools/motion/extract_gemx_soma.py`).
  - **Server-Safe Hit Sweeps (T2 kept):** `FAshen1PSwingPath` stays as the camera-space sweep format, exported directly from the authored/retargeted 1P clip via `tools/ue5_export_1p_swing_path.py` so visuals and hit sweeps share one source of truth; `FirstPersonArmsMesh` combo clips phase-lock directly to `CombatComponent`'s authoritative `(Phase, PhaseAlpha)` clock (`UAshenAnimInstance::SetPrimaryActionTimeLocked` + `AddTickPrerequisiteActor`, with seamless Heavy Windup hold→Active remapping) so variable FPS, Chill, Battle Surge, and heavy-apex holds stay synced. Sampled from deterministic `FirstPersonCameraBaseWorldLocation`; gameplay `ReachCm` (`165 cm` on `L1`) stays per-weapon/node in data; Heavy windup hold uses `FAshenComboNode::HeavyApexHoldSeconds`. Approved live-PIE gate (at level pitch): **socket-space** `FirstPersonArmsMesh` `weapon_r_socket` blade tip vs T2 sweep ray `<= 6.0°` (note: does not model the `84°` 1P vs `92°` world FOV screen-space projection offset; `hand_r <= 5.0 cm` runtime-IK gate retired on `a16/split-rig` when runtime arm IK was deleted).
  - **1P Kick:** Stays on the **3P body legs** (`GetMesh()`, left-leg teep `1.18–1.34 m`, `-7.5°` local-only `CalcCamera` dip, `foot_dorsi_deg = -16°` flat-sole). Swapped to centered Motifect `front_kick.fbx` (`A_John_1P_Kick`, `peak_x=-0.033 m`, `peak_z=1.204 m`, **Hayden-approved** 2026-12-08 for crosshair aim).
  - **Fab 1P Sword, VFX/SFX, S2 Active Sway Cut & Combat Test Room (Hayden, 2026-12-07):**
    - **Exouch 1P Sword:** Retargeted all 8 Arming Sword combo nodes (`L1–L3`, `H1–H3`, `Push`, `PushAttack`) + Block (`BlockStart`/`BlockLoop`/`ParrySnap`/`BlockHit_01/02`) + synthesized Exouch-anchored `GuardIdle` (`0.0063 cm` frame-0 parity) + Block-based forward-shove `Push` onto Split-Rig `Arms1P` (`FirstPersonArmsBaseOffsetCm = (-9, 0, -163)`), with real `FAshen1PSwingPath`s exported for all 8 nodes (`ue5_export_1p_swing_path.py` batch + Heavy hold parity).
    - **S2 Active Sway Cut:** Ease all passive 1P `Arms1PRigPivot` offsets (mouse sway, stride bob, breathing, landing dip, airborne lift, strafe/dodge bank, sprint tuck) to `0` over ~40 ms during `Active` sword swings, keeping impact `HitConfirmRattleAlpha` and `BashPunchAlpha` (re-evaluate once seen live in PIE).
    - **Starter Fab VFX/SFX:** Migrated randomized `cplomedia` combat `SoundCue`s (`SwingLight`/`SwingHeavy`/`ParryClash`/`HitArmor`/`BlockThud`/`SwordDraw`), CGHOW `NS_Sparks08` (mesh-free bouncing sparks, `0.45s`/`0.35s` auto-deactivate) for Parry/Metal, and Vefects `NS_Blood_Splat_Directional_01_Floor_Once` (floor-projected via downward trace) paired alongside mid-air `NS_Ashen_Blood_Hit`.
    - **Well-Lit Combat Test Room (`/Game/Maps/L_CombatTestRoom`):** Locked `1.0x` exposure bright training hall (`AAshenTestRoomGameMode`, `[G]` resets player + dummies, no Gauntlet spawns) with Station A killable Strike Dummy (3 s auto-respawn, 5 s idle heal), Station B stationary Parry/Block Sparring Dummy (never chases; swings ONLY when player is inside the visible `240 cm` red ring, `270 cm` disengage), and Station C destructible Chaos crates.
  - **T3 skipped:** 1P `GuardIdle` stays clean and steady; `GripTightness` squeeze-on-windup/hit parked in Polish list.
- **First real playtest = goblin pack slice** (A3.5), not the full Floor 1 roster.
- **Visual bar for combat:** sword, hands, grip and enemy tells must read clearly in motion. Non-combat polish (cloak
  clipping etc.) waits.
- **1P weapon framing reference: Vermintide 2** ("elite framing for all the weapons"). The 1P view layer's per-weapon
  guard poses aim for that look (full body stays; framing is local-viewer only).
- **Enemy variety & RPG-party AI vision (2026-12-07):** Different enemies need genuinely different, intelligent
  behaviour. Encounters coordinate complementary roles like **fighting an actual RPG party** (frontliner/tank holding
  space & peeling, flanker/skirmisher taking side slots, ranged/support/caster behind frontliners, Rival Climber
  squads) via one server-only `UAshenCombatDirectorSubsystem` (`docs/research/RPG_PARTY_AI_DESIGN.md`). Temporary
  per-floor baseline: ~3–4 enemy families with variants + 1–2 Rival Climbers + 1 boss (~8–10 distinct behaviours).
  - **Rival squads:** start with `SquadBudget` sequencing (tune in PIE; supersedes earlier "no fairness cap" note).
  - **Off-screen attacks:** allowed (e.g., sneaky goblins flanking/backstabbing) **with** directional audio warning +
    extra windup (`+0.15 s` placeholder).
  - **Opening Window (Tank stagger → Flanker punish):** priority in the token queue under `K` (does not bypass `K`).
  - **Ring anchor yaw:** slow-follows player camera (`20°` deadband, `≤90°/s` cap).
  - **Co-op pressure scaling:** **shared encounter budget scaled up moderately for 2+ players** (e.g., solo `K=2`,
    2-player duo `K=3`, not `2×`) — solo feels very hard, while two Chosen Ones feel genuinely powerful together.
  - **Ownership, barks, morale & placeholders:** `UAshenEnemyArchetype` takes ownership of poise/reaction/cooldown from
    `FAshenDuelWaveConfig` when Phase 3 wiring lands (deleting legacy copies); audible/subtitled Rival callouts on;
    broken goblin pack = seeded 50/50 coin flip (flee permanently vs regroup with reinforcements); placeholder caps
    `K=2, H=1, S=1, gap=0.35 s, lease=3.0 s` approved as starting point.
- **A2 AI architecture rebuild calls (Hayden, 2026-12-08):**
  - **Scope:** Humanoid swordsmen / Rival Climbers + Fireball Mage only in A2 (AniBearlee 1H Sword + SoerGame 3P Sword on `SK_Ashen_MetaHuman`); creature/goblin rigs wait for A3/A4.
  - **MotionWarping:** Built-in UE 5.9 `MotionWarping` plugin approved (Windup-only warping; target locked at Active so sidesteps remain honest).
  - **Parry tell & future screen indicator:** Cut parry spark glint completely in A2 (including on `L_CombatTestRoom` ParrySparring dummy) — **Hayden confirmed in PIE (2026-12-08) that pure 3P windups read easily without glint**; off-screen flank attacks satisfy the director tell via directional audio warning + `+0.15 s` windup. Future tell direction (if needed after multi-enemy PIE): subtle **VT2-style directional screen-edge incoming-attack indicator** (not sparks) across all angles.
  - **Enemy 3P grip, parry stagger & frontliner gap-closer (Hayden PIE, 2026-12-08):**
    - **Dual-hand finger grip layer (Hayden-approved 2026-12-08):** `ABP_Ashen_Enemy3P` applies a `LayeredBoneBlend` after `DefaultSlot` using `A_Enemy3P_HandPose_Combat` (right hand from Hayden-approved `A_John_Grip_ArmingSword`, left hand mirrored from `A_John_Hand_OffhandReady`, clean RefSkeleton translations) so IK-retargeted finger twists never deform MetaHuman hands.
    - **Timed Parry vs Posture Break stagger (Hayden-approved 2026-12-08):** Timed Parry deflects the attacker **standing upright** (`IsParriedStagger()` → standing recoil, stays Riposte-open, never drops to knees); kneeling (`AM_Enemy3P_Groggy_Start` + `A_Enemy3P_Groggy_Loop`) is reserved strictly for true **Posture / Guard Breaks** (`IsKneelingPostureBreak()`).
    - **Frontliner gap-closer lunge & smooth guard return (Hayden-approved 2026-12-08; pacing may speed up further later):** `Thrust` (`AM_Enemy3P_Thrust`) uses chest-height horizontal `SoerGame/AS_LungeForward` (`blade_fwd=+0.99`, `181 cm` reach) with a baked smooth `130 cm` Windup-only `+Y` root-motion lunge (`W=130 cm`, `A=0`, `R=0`, warped up to `220 cm` via `MotionWarping`), placed 2nd in Station B's sparring cycle (`SparSwingIntervalSeconds=1.00 s`); all montages use `HermiteCubic` blend curves (`0.36–0.38 s` BlendOut, `0.42 s` ease-out on `Recovery → Idle`, `0.14 s` cross-fade for chained attacks); `AM_Enemy3P_DashAttack` (`W=259 cm`) stays loaded for long-range Branch 2 gap-closers.
  - **Varied fighter temperaments:** Data-driven `Aggression` and `Defense` metrics on `UAshenEnemyArchetype` (pure-function evaluation with a clean hook for future world stats & skill loadouts) vary per-fighter block/parry/feint/dodge/pressure behavior.
  - **Squad callouts & 1v3 party:** Unreliable-multicast HUD subtitle callouts from a DataTable wired to `UAshenCombatDirectorSubsystem` squad events; 1v3 party test uses Frontliner + Skirmisher + Fireball Mage.
  - **Delete legacy Gauntlet & upgrade Test Room:** Remove obsolete 3-Wave Gauntlet (`L_CombatGauntlet`, `FAshenDuelWaveConfig`, `UAshenDuelWaveDataAsset`, obsolete wave spawners/assets) so `UAshenEnemyArchetype` is the sole enemy config; add **1v1 Duel** and **1v3 RPG Party** stations to `/Game/Maps/L_CombatTestRoom` alongside `L_DungeonGym`.
  - **Branch 2/3 PIE calls (Hayden, 2026-12-08):**
    - **VT2-style off-screen visual warning:** Off-screen attacks (melee & Fireball) show a directional screen-edge dimming/vignette warning on the attacked edge paired with a subtle quiet cue (targeted player only in co-op), instead of relying on loud whoosh SFX alone.
    - **`DashAttack` gap-closer vector:** Wire `AM_Enemy3P_DashAttack` as its own `EAshenAttackVector::DashAttack` (`Combat.Attack.DashAttack`) strictly as a long-range gap-closer (`bIsGapCloser = true`, `340..580 cm`, never inside combo chains or feint follow-ups), paired with medium-range `Thrust` (`195..340 cm`).
    - **1P idle vs NPC 3P sword-only stance:** Remove the old crouched 3P combat idle (`A_John_Combat_Idle_01`) and 3P idle fidget from the local 1P player view (keep upright `A_John_Neutral_Stand_Idle_Loop` on local look-down body and `A_John_1P_GuardIdle` on 1P arms; co-op peers still see armed 3P idle). For shieldless 1H-sword NPCs, pair athletic 8-way Neutral walk/run legs (`A_John_Neutral_{Walk,Run}_Loop_*`) with an upper-body `A_John_Combat_Idle_01` sword-ready blend in `ABP_Ashen_Enemy3P` (**Hayden confirmed athletic 1H walk looks way better, 2026-12-08**); keep AniBearlee's `A_Enemy3P_{Idle,Walk_*,Run_*}` clips on disk for future **Sword-and-Shield Rival Climbers**.
    - **Systemic caster friendly fire, spell clearance & sightline-seeking (Hayden, 2026-12-08):** Friendly fire stays **ON** for AoE/projectile spells (`AAshenFireballProjectile`). Instead of disabling friendly fire, encode spell geometry on `FAshenArchetypeAttack` (`FriendlyFireSplashRadiusCm`, `ProjectileCorridorRadiusCm`, `bRequiresClearSightline`) and caster discipline on `UAshenEnemyArchetype` (`bRespectsFriendlyFire=true` for Rival Climber mages; `false` for future reckless monsters like Goblin Shamans). `DA_Archetype_FireballMage` carries both AoE `Skill.Elementalist.Fireball` (preferred when target is isolated) and precision single-target `Skill.Elementalist.FireBolt` (`0 cm` splash, `75 cm` sightline corridor, selected automatically via `PickClearRangedSpell` when allies are in melee — seed for future wards/zone spells). Disciplined casters actively seek open lateral sightlines when allies/geometry block their corridor and stay 100% planted during cast motions (`StopMovementImmediately` + montage blend-out on cast completion).
    - **Combined A2 live-PIE sign-off:** Hold `a2/statetree-brain` unmerged until Hayden can playtest live 1v1 and 1v3 (incl. Fireball Mage) directly in `L_CombatTestRoom` on `a2/squad-barks-testroom`.
  - **Git LFS (`Infra #3`, Hayden-approved 2026-12-08):** Configured **going-forward only** (no history rewrite) via `.gitattributes` + `git lfs install --local` (`*.uasset`, `*.umap`, `*.fbx`, `*.blend`, `*.glb`, `*.obj`, `*.psd`, `*.spp`, images, audio/video). `lockable` is intentionally omitted so Unreal Editor & headless builders don't hit read-only checkouts (`git lfs lock <path>` remains available on demand); CI (`repo-checks.yml`) keeps `lfs: false`.
- **Dismemberment & Death Drops (updated Hayden, 2026-12-08):**
  - Legacy static-chunk dismemberment (`TriggerLethalRagdollAndDismember`, `SpawnSeveredPhysicsChunk`, and the 6 `Content/Art/Meshes/Dismemberment/*` static meshes) is **deleted completely** — clean full-body ragdoll on death until A3.
  - **Real Dismemberment (built in A3 on Option A roadmap order):** author Meshy/creature meshes with separable limb geometry + clean bloody stumps; both the severed limb and the body stump bleed and produce a big blood pool; **enemies can survive a limb dismemberment** (triggered by high Strength, guard-broken enemies, big heavy attacks, etc. — and sometimes on lethal hits, though not unconditionally on every death); explicit hit bones always win over `AttackVector == Overhead`; never spawn phantom helmets.
  - **Physical World Drops vs. Body Looting (Hayden, 2026-12-08):** **only what is in hand drops physically** into the world as a physics pickup; all other equipped gear/items are **looted off the body, Skyrim-style**.
    - **Branch 2 UX & Rules (Hayden, 2026-12-08):** Unified **`[X]`** Interact (shrines, arena pads, physical dropped weapon pickups, and opening a **true Skyrim-style corpse loot menu** with mouse click to Take, **`[R]`** Take All, **`[Esc]`/`[X]`/`[Tab]`** Close; suppresses attacks while open without pausing co-op); **`[C]`** on a dead body triggers **quick-loot for currencies** (monster cores, crystals, coin) without opening the menu. Ash Shards stay automatic on kill (soul absorption); corpse loot is shared first-come-first-served in co-op. Earned + punchy gore: heavy / guard-broken / riposte / high-STR hits can sever alive or dead (~50% lethal sever on heavy, ~25% on light; explicit hit bone always wins); right-arm loss physically drops the weapon and blocks weapon swings; leg loss drops the enemy into downed bleed-out (no crawl anim yet).
- **Dungeon mission graph (2026-12-07):** Seed **both** hard-gating progression lever-gates and optional return-shortcut
  lever-gates; named per-lock keys (`key_1` → `lock_1`) for now.
- **A1.5 1P animation & visual harness calls (2026-12-07):** `LightSlash_L1` needs cock-back/brace anticipation and a
  longer arc; 1P Kick must raise into lower-center 1P camera view; Tier 1 Visual Harness close-up/readability presets
  should run in a **well-lit test room** alongside real game-lit shots (`0.95` SSIM placeholder; added to
  `tools/expected_render_tests.txt`); `tools/run_pie_verify.ps1` retired in favor of `tools/run_checks.ps1 -Render`;
  Kick STR / enemy poise-breakpoint stat tuning deferred until the stats pass; duel AI uses deterministic
  `FRandomStream` (fixed `1337` in tests; live PIE duelists may use run-time seed when touched).
- **Goblin asset, lore & A3 animation calls (Hayden, 2026-12-08):**
  - **Identity & scale:** Floor 1 goblins are **grounded, primarily nocturnal** scavengers (~140–150 cm **Skaven-sized hunched** silhouette, Concept C `docs/concept/concept_goblin_v1.jpg`, *Moria / Dark Messiah / Elden Ring* tone — not cartoon green, not ankle-biter height). Regional folklore goblin variants (e.g., Goblin Redcap Assassins) are reserved for later reused highland floors so biome reuse stays fresh.
  - **Model route:** Meshy `image_to_3d` (`meshy-7.1` + `2k` + `meshy-7` 2K PBR, unarmed A-pose, 35 credits confirmed; `task_id=01a25741-0360-7683-949a-43e09dc4fea2`) → Blender Cycles PBR bake + canonical UE5-compatible biped rig (so Fab vault retargeting and `Config/Gore/Goblin.json` dismemberment share one bone contract) + separate physical crude weapons on `weapon_r_socket` (rusty cleaver/shiv/hatchet) for in-hand physical drops.
  - **Animation route:** Curated feral retarget from owned `AshenFabVault` packs (`SoerGame/MonsterAnims` + `SoerGame/SwordCombatAnimations` + `Motifect` crouch/panic/injured) + hunched Skaven posture layer in `ABP_Ashen_Goblin` (skipping Meshy's generic animations; surgical Blender/GEM-X tweaks only if needed after motion-reel review).
  - **A3 3-branch split:** Branch 1 `a3/goblin-asset-and-anims` (model + rig + crude weapons + feral retarget + `ABP_Ashen_Goblin` + motion reel & Test Room preview for early visual sign-off) → Branch 2 `a3/live-dismemberment-and-drops` (plane-cut gibs/stumps, survivable limb loss, physical in-hand weapon drops, Skyrim-style body looting) → Branch 3 `a3/goblin-pack-ai-and-slice` (~8-goblin nocturnal pack AI, Director tokens, seeded 50/50 morale break, `L_DungeonGym` & `L_CombatTestRoom` encounter → A3.5 playtest).
  - **Goblin pack combat & behavior calls (Hayden live PIE, 2026-12-08):**
    - **Keep Attempt #2 animations:** Goblin movement & 1H swings read well in live PIE (no mocap pivot needed for Floor 1 Goblin).
    - **No human comms:** Goblins must never use Rival Climber English squad barks (`DT_AshenSquadBarks` human lines); gate squad comms by species/faction and use feral goblin screeches/vocal cues instead.
    - **Roar triggers (`AM_Goblin_Shout`):** One goblin in the pack performs the feral roar/screech on initial player detection, and again if the player disengages/runs to rally the chase.
    - **Speed, aggression & blocking:** Goblins ~~are fast — slightly faster than a Level 1 player~~ (**superseded, Hayden 2026-12-15 via John: looks come first; goblins may be slower than the player.** Move speeds = the prowl/chase clips' measured planted-foot speeds at 1.0× play rate, set from `Config/Animation/Goblin_Locomotion.json` by the archetype builder) attack relentlessly/aggressively, and **practically never block** (`Defense`/`BlockProbability` near zero) so packs of 5–10 goblins overwhelm the player and force **block-shove (`Push`)** for breathing room or **dodge/run** to reposition. **Grounding (John, 2026-12-14, keeps Hayden's call):** every goblin move speed must be one its clips' feet carry at ≤ 1.5× play rate (`Config/Animation/Goblin_Locomotion.json`, test `AshenCombat.AI.LocomotionSpeedsWithinClipPlayRate`), so speed comes from faster clips, not floating. Shaman Pack Frenzy Rally move multiplier drops from our own `1.22` to `1.06` (set 2026-12-15 in `Goblin_Locomotion.json`; rallied chase `731 cm/s` ≤ Run_F `488 cm/s` × 1.5 = `732`, still above the `660` player sprint): the surge reads through roar and animation tempo, not raw speed.
    - **PIE bug logged for Branch 3:** Occasional mid-fight stall where a goblin stops moving and looks around (investigate StateTree orbit/perception/token-wait transition).
  - **A3 Branch 2 & Branch 3 follow-up calls (Hayden, 2026-12-08):**
    - **Rule-5 test commits approved:** Branch 2 (`5729598`, `cca1b8d`) and Branch 3 (`03fc5ad`, `c8b0fc8`, `b274ac9`).
    - **Quick-loot currencies bind:** Rebound from `[C]` to **`[Z]`** (crosshair quick-loot + loot menu Coin/Cores shortcut) so `[C]` stays pure Quick-Push with zero overlap.
    - **Morale & disarm behavior:** No room auto-clear while fleeing goblins remain; disarmed melee enemies retreating while bleeding out is approved as default. (Initial `455 cm/s` stumble-flee was superseded by full-sprint refuge fleeing below after live PIE feedback.)
    - **Dungeon goblin hordes (`L_MiniDungeon`):** Pure Floor 1 nocturnal Goblin dungeon for A3.5 (3 Entry Hallway, 5 Atrium, 4 Stairwell, 6 Side Alcove, 7 Ambush, 8 Guardhouse, 12 Deep Crypt, 12 Boss Vault Nest; legacy Ash Hound, Highland Troll, and Vault Guardian held until A4 rebuild). Also `1v12` Test Room step & `10` in `L_DungeonGym`.
    - **Fleeing goblins & Block-Push (Hayden live PIE, 2026-12-08):** Fleeing goblins sprint at full run speed (`610 cm/s`) out of their room to alert & join living beasts in another uncleared dungeon room (or bolt for the dungeon entrance/exit); Block-Push (`RMB+LMB` / `[C]`) physically shoves swarming enemies radially backward (`940 cm/s` + `175 cm/s` lift + `MaxCleave=8`, designer-tunable on `UAshenCombatComponent`) to carve real Vermintide 2 breathing room.
    - **No dungeon pop-in spawns, LOS room alerts, choke-point ambushes & active waiting packs (Hayden live PIE, 2026-12-08):**
      - `RegroupWithReinforcements` in `L_MiniDungeon` never spawns goblins out of thin air inside the active room — regrouping survivors sprint to join real living goblins in the next uncleared room (dedicated wall-burrow/hole spawners wait for future Goblin Hive dungeons).
      - Room aggro alerts all same-room squadmates with clear LOS (ignoring other goblins blocking vision) or within earshot; when escaping/regrouping goblins alert the next room while the player is back down the hall, they tuck beside the doorway choke point in an ambush stance until the player approaches or gains LOS.
      - Waiting goblins continuously prowl tangentially around the player and occasionally play non-attack feral snarls/taunts so they never freeze in idle stance mid-brawl (Hayden PIE feedback: "current danger level as a level 1 is good").
    - **Corpse ash-dissolve, partial physical loot & auto-collected Monster Cores (Hayden live PIE, 2026-12-08):**
      - Monster Cores are automatically collected into player inventory on kill (never cluttering corpse menus).
      - Not every goblin drops physical corpse loot (`DA_LootTable_Goblin_Floor1` ~55% drop physical items, ~45% empty); empty corpses dissolve into ash after a brief ragdoll settle (`1.5 s` + `1.1 s` dissolve) so bodies never stack up and hurt performance.
      - Corpses that DO have physical loot stay on the ground (rigid bodies sleep at `2.6 s` for zero idle physics cost) until looted — defined as opening and closing the corpse's loot menu (`[X]` open → close) or emptying it via `[Z]` quick-loot — then dissolve cleanly into ash.
- **A4 — Floor 1 roster v1 calls (Hayden, 2026-12-09):**
  - **4-branch split (`$0` extra spend unless a bespoke gap arises):** (1) `a4/goblin-shaman` — Reckless Goblin Shaman + Test Room Monster Color Wall, (2) Ash Hound upgrade + plane-cut gore, (3) Highland Troll upgrade + plane-cut gore, (4) Rival Climber squad polish.
  - **Ash Hound parked (Hayden, 2026-12-14):** "Hayden 2026-12-14: Ash Hound parked to Milestone C; only the shared retargeter merges now." Branch 2 work stays on `a4/ash-hound` untouched; the multi-skeleton retargeter (`tools/ue5_retarget_rig.py` + `Config/Animation/RigProfiles/`) merges alone via `tools/shared-retargeter`.
  - **Goblin variant (Branch 1):** **Reckless Goblin Shaman** (`DA_Archetype_GoblinShaman`, `bRespectsFriendlyFire=false`, `bHasPackRallyBuff=true`) wielding Hayden's Hyper3D sculpted staff (`SM_Weapon_GoblinShamanStaff_01`, glowing violet crystal + hanging skull) with darker burnt-ochre ritual war-paint (`MI_Ashen_Goblin_Shaman`), sloppy AoE Cinderballs that can scorch allied Swarmers, periodic Pack Frenzy Rally (`Skill.Goblin.ShamanRally`), and full `DA_Gore_Goblin_Floor1` dismemberment (right-arm sever physically drops the Totem Staff, disables casting, and causes panicked flee). Tracked future polish: give the Shaman distinct ritual headgear/drip so he is immediately identifiable inside dense goblin packs.
  - **Test Room Monster Color-Validation Wall (Ash Hound & Highland Troll colors Hayden-validated 2026-12-09):** Placed existing `SKM_Monster_Goblin_Floor1` (Swarmer + Shaman variant & Staff), `SKM_Monster_AshHound`, and `SKM_Monster_HighlandTroll` on a bright neutral wall in `/Game/Maps/L_CombatTestRoom` (`NoCollision`, `can_ever_affect_navigation=false`, `6500K` front fill). Hayden confirmed both Ash Hound and Highland Troll colors look fine as-is (no re-tinting needed for Branches 2–3).
  - **Gore cuts on A4 monsters:** Add plane-cut gore profiles (`UAshenGoreProfile`) to Ash Hound (Branch 2) and Highland Troll (Branch 3) alongside the Goblin family.
  - **Meshy Animate workflow (`$0` default):** Keep owned Fab Vault packs as default (`$0`); anywhere our vault lacks a move, check `meshy_meshy:list_animations` (free) and give Hayden the clip name to download free via the Meshy webpage (avoiding the 3 cr/action `animate_model` API fee) into `ArtSource/Motion/Meshy/`.
- **"Push deeper or go home" tension is dropped.** Dungeon diving and progression remain core.

## Animation strategy
Three animation sets, the way Vermintide 2 does it. Only the first-person set has to be excellent.

| Set | Seen by | Quality bar | Source | When |
| --- | --- | --- | --- | --- |
| First-person combat | The player | VT2-level clarity; drives hit detection | Both agents try different avenues (e.g. Blender key poses, mocap/retarget), render footage, and visually review/critique motion quality before presenting candidates to Hayden in PIE | Milestone A |
| Enemy knights | The player, up close, reading tells | Weighty, readable windups | Mocap (self-recorded, wooden sword or broomstick for weight) | After 1P combat feels good |
| Player third-person | Co-op teammates, exploration camera | Readable | Reuses the enemy knight mocap | When co-op or the exploration camera needs it |

- One shared full-body set can't reach VT2-level 1P clarity: swings staged for the eyes look cramped from outside, and
  natural swings drop below the camera (what happened with the hip-level Mixamo clips).
- Readable tells come mostly from timing (windup length, a hold before release, silhouette), tunable in-engine.
- Mocap candidates: Epic's MetaHuman Animator Markerless Motion Capture plugin (free, commercial use OK, solves onto the
  MetaHuman skeleton, experimental) and toyxyz RGB MoCap (local on a 16 GB card with ExMR; SMPL-X licence is
  non-commercial). Run the same clip through both and compare.

## The grip fix (A0 plan)
The sword grip is posed by eye around the real sword mesh, replacing the angle table in code.
- **What's wrong** (limp hand, fingers through the handle): finger curls come from a hard-coded table
  (`GetFingerCurlProfile`) applied as one-axis bends (index 112°, pinky 130° total; a real hand on a 3.2 cm grip bends
  ~180–220°); metacarpals are locked flat so the palm can't cup (`min_grip_mm = -16.9 mm` on `pinky_02_r`); pose and
  `weapon_r_socket` were tuned separately in numbers, so every fix to one broke the other.
- **Plan:** (1) export the MetaHuman body with the player's gauntlets from UE as FBX; (2) in Blender, set the handle
  diagonally across the palm (index base to heel of hand), close the fingers with GripKit, cup the palm by bending the
  ring and pinky metacarpals slightly, judged against a photo of a real grip on a broom handle; (3) export one frame as
  an animation onto `SK_Ashen_MetaHuman`; (4) layer that pose onto the finger bones instead of the curl table;
  (5) with the sword as preview mesh in the skeleton editor, place `weapon_r_socket` by eye; (6) delete the curl table.
- **Fallback:** if the FBX round trip mangles the bones, pose the fingers in UE with the MetaHuman Control Rig in
  Sequencer and bake to an animation. Idle flexing/regrips come later (keyed per clip or a relaxed↔squeeze blend).

## Classes, weapons and specializations
- **Three base classes** (warrior, mage, rogue) with specializations. Multiclassing is what sets the player apart; it is
  a later feature, not part of the early gates. Only the player multiclasses (holds two classes).
- **Classes gate weapons, VT2-style.** The animation budget is set by the number of weapon move sets, not classes.
- **Fixed weapon kits:** a main hand + off-hand pairing is one item with its own move set (e.g. sword and shield). No
  Skyrim-style free mixing.
- **Warrior:** melee weapons, no daggers. **Rogue:** stealth, bow and arrows, mobility. **Mage:** open-handed essence
  channeling, no specializations (see Magic).
- **No base-class slump.** Each base class has engaging core mechanics from hour one; specializations add to the kit.
- **Rogue comes second.** Its slippery feel is mostly movement code and camera (dodge timing, momentum, slides).
  Stealth starts from a Skyrim-style detection system minus instant forgetting: guards hold alert state after e.g. a
  death in front of them, later linked to the information system. Bows come after the sword grip process is proven
  (every bow anim is a hand-contact problem); bow feel is draw weight via camera and sound, slight shake on long holds,
  and arrow flight.
- **A specialization** (e.g. Knight or Duelist for the warrior) **is an addition to the soul.** Three routes: kill a
  carrier, be granted a copy by a master, or find it in rare dungeons. The shield is core to the Knight, not the base
  warrior. Training on dummies is allowed.
- **Not permanent:** classes and specializations swap for free at any safe area (camp, home); a thousand-hour game on
  one world needs that freedom.
- **Masters:** a master isn't necessarily stronger, just someone who carries a piece. The first pieces came out of the
  Spire's dungeons and spread through grants and killings. All warrior and rogue masters live in the main city on
  Floor 1 and appear as the simulation runs (see census below); the player hears of them through the information
  system. Masters teach anyone who meets their requirements (reputation, class level, dungeons cleared or similar); a
  grant is a copy, not succession.
- **Census and retirement:** (1) the simulation tallies classes/specializations among NPC climbers and steers new
  climbers toward scarce ones, so every specialization eventually has carriers; (2) for each specialization, if not
  every player character in the world has it, the next NPC carrier who would die retires to Floor 1 instead and becomes
  its master; (3) pieces belong to characters — whoever kills a master (host or guest) takes the piece and the check
  reopens; (4) no cover story needed (an injury line in the master's dialogue is optional).

## Magic
Mages cast open-handed, channeling one of six essences. Shapes decide gesture and spell; fusion is built into slots.
- **Slots:** Q and E = main class, R = second class, F fuses the two. Knight + Knight picks 4 knight skills. Mage + Mage
  channels essences on Q/E/R; F fuses the last two channeled. Same essence twice = overchannel (amplified shape).
  Martial + mage: R channels one essence and F is the class's fusion verb in that essence (Knight + Mage = an aura).
- **Inputs while channeling:** LMB tap/hold cast the player's crafted spells for that essence; RMB is a fixed ward;
  RMB + LMB a fixed, expensive nova. Switching essences costs time (old light fades, new one ignites — a visible tell).

| Essence | Role | Status | Acquired through |
| --- | --- | --- | --- |
| Fire | Damage over time, area denial | Burn | Teachers and guilds |
| Frost | Control | Slow, freeze, shatter | Teachers and guilds |
| Lightning | Burst, chains | Stun | Teachers and guilds |
| Force (Force + Space merged) | Push, pull, blink, levitate, self or others | Stagger, posture damage | Rare: deep exploration, discovery, elite trade |
| Life | Healing, regeneration, mage light; sun-like look | Blessed | The church, or self-taught (mages' guild doesn't teach it) |
| Death | Drain, curses, necromancy | Wither (cuts healing and posture recovery) | Rare: deep exploration, discovery, elite trade |

- **Fusions:** 15 cross-essence pairs + 6 overchannels, from rules combining essence properties with the current shape,
  not 21 hand-authored spells. Elemental floors give their monsters resistance to their essence.
- **Necromancy:** raise only what you've killed (reuses that enemy's model, anims, AI); cap scales with Death rank;
  gated behind high Death rank or extreme rarity; minions don't count toward the party cap of 3; not a crime.
- **The church hoards Life magic.** Most healers are church healers on loan (major church income); a rented healer takes
  one of a party's 3 slots. High-tier guilds need independent healers or bend the knee — real political leverage.
- **Animation cost:** one base hand pose per essence (light VFX, BioShock-style) + one gesture per shape, on the same
  hand-pose layer as the sword grip. Out-of-combat effects are out of scope, except Force movement.

## World and systems decisions
- **Church (2026-12-06):** the Spire Church never knew the First Ascendant multiclassed. Nothing was scrubbed or hidden.
- **Home/camp builder (2026-12-06):** a nice-to-have future feature, not needed any time soon; revisit when settlements
  are worked. Until then, buying houses (plus inn rooms and camp bedrolls) is the housing system.
- **2026-12-05 systems session** (details in `docs/vision/GAME_SYSTEMS_DESIGN.md`):

| Area | Decision |
| --- | --- |
| Rivals | Called the Rival system. Persistent named climbers, neutral until in-game actions make them otherwise. Strong guilds hold more named slots. |
| Church | Sincere, not a villain faction. Class absorption is seen as stealing from the Spark cycle. |
| Respawn | A game convention; the world does not react to it. |
| Factions | Every faction gains and loses influence per settlement. |
| Guilds | Neutral to each other by default. Tier set by frontier floor. Housing from slum barracks to multi-floor halls. Members can be summoned to the front. |
| Succession | Most guilds reject open murder for the seat; only murderous guilds accept it. Covert killings are possible. |
| Player guilds | Same simulation as NPC guilds, plus promote, demote and dungeon assignments. |
| Reputation | Faction numbers plus personal memories for named NPCs; spillover to allies and rivals. |
| Crime | Fully villainous play allowed; criminals lose normal services and use black markets. Planned murder and cleanup must be possible. Assault, theft and murder are core. No smuggling. |
| World advance | The world advances without the player; clearing the tower alone takes decades or centuries. Rates tuned by simulation. |
| Spire Doors | The player's artifact seals the door behind them, so curated content is always theirs to clear. |
| Pacing | ~200 hours Floor 1→100 with perfect knowledge. 3–5 Awakening cohorts per typical playthrough. Starting village to Spire City is 12 in-game hours. |
| Economy | Simulated in the background, spawning visible caravans and commerce. Building quality, bandits and goods are connected. |
| Prices | Buyers have individual demand; bulk selling works only across many buyers. Merchant couriers carry price news. |
| Wealth | The player may become very wealthy; currency is limited or backed so wealth has real effects. |
| Building magic | Expensive one-use items let towns improve over weeks or months. |
| Named merchants | A few key service NPCs per town, all in the merchant guild. |
| Crafting | No full crafting; commissions with named craftspeople; bandages and cooking only; no potion crafting. |
| Map | Given by a parent at 18; grows from recording to sensing to heatmap to full map with power. Map and dungeons start hidden. |
| Dungeons | Every dungeon has a heart: destroy it for a permanent resource site, or leave it alive as a repopulating core source. Living dungeons overflow in limited numbers, growing to a cap. |
| Shared dungeons | Open-world entry; anyone can be inside a dungeon at the same time as the player. |
| Dungeon rewards | Gear, materials, cores and claims. Best rewards after the boss or in hidden rooms. |
| Sensory stats and map | Sight, Hearing and Perception reveal hidden dungeon rooms. The map artifact scales with overall level. |
| Quests and content | Side content from simulation contracts. Authored: Alter Ego arc, Spire Door mysteries, storylets for strong named guild leaders and childhood friends. No per-guild storylines. LLM at development time only. |
| Childhood friends | Two or three awaken in the player's cohort as climbers; a couple stay ordinary villagers. |
| Alter Ego commentary | Talks often, reacting to events; bond level sets how much and how he talks. |
| Housing | Living on Floor 1 is an option, not a requirement. Players buy houses; home/camp builder is future (see above). |
| Wilderness ecology | Living monster populations outside dungeons: seasonal migration, growth when unhunted, named beasts with bounties. |
| Town life and weather | Townsfolk keep schedules. Weather is a simulated system. |
| Weather danger | Atmosphere and modifiers only, no survival mechanics. Floor-specific hazards (e.g. roving blizzards) allowed. |
| Spire Door mysteries | Reusable mystery types with floor theming. Every 10th floor is hand-authored, among the strongest, and introduces a new major floor or biome type. |
| Biome bands | Floors come in bands of ten; procedural floors build on the biome their authored 10th floor introduces. |
| Class-training guilds | Arena, mages' and thieves' guilds let early players develop their class without climbing. |
| Home and family | The village stays mostly the same, changing slowly. Enemies can deliberately reach the family. |
| Climber AI | Light temperament- and reputation-based behaviours. Every class needs AI able to fight the player, hunt and clear dungeons. |
| Party size and floor bosses | Parties capped at 3 for players and NPCs. Floor bosses vary in size, are massively difficult, need an overpowered player to solo, and are the main cause of guild wipes. The simulation knows the odds; the guild leader decides whether to attempt. |
| Boss size | Capped around Skyrim-dragon size; truly huge bosses are long rather than tall (e.g. giant centipedes). |
| Goods model | Category × tier; 10 tiers, one per biome band. Staples are untiered. |
| Materials per tier | One new material per category per tier (e.g. a volcanic band's ashen wood, volcanic steel, rubies). |
| Production | Food is tiered (staples vs. ingredients). Raw materials need extraction camps; guilds can run their own camp-to-gear chains if they have the personnel. |

## Open questions for Hayden (vision; not blocking Milestone A)
- [ ] Overflow tuning: pressure rate, per-floor limit on active overflows, overflow cap.
- [ ] Encounter template list and how many concurrent NPC parties a dungeon allows.
- [ ] Confirm the two-tier currency: Floor 1 coin plus monster cores.
- [ ] Confirm the calendar: a 180-day Cycle (4 seasons of 45 days) at about 1–1.25 real hours per in-game day.
- [ ] Punishment tiers: confirm penal conscription, jail and exile.
- [ ] Can the Rogue Climber player register with the city later, and what does registering change?
- [ ] Guild dues: loot cut or something else?
- [ ] Who controls Spire transit between floors, and is it tolled?
- [ ] How deep cooking goes and what food does.
