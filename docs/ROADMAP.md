# Ashen Spire — Ground-Truth Roadmap

> **Current Focus:** Milestone A — "Ten Minutes of Real Combat" (UE 5.9, co-op-ready), cut down 2026-12-06 to one
> arming sword, first person only (`docs/SCOPE_DECISIONS.md`; where it and this file disagree, it is newer).
> **What "done" means depends on the system:** simulation must *work* (checks), combat & progression must be *fun*
> (Hayden plays), terrain must *look natural* (Hayden vs. references), dungeons must *flow* (metrics, then Hayden).
> **Visual gate:** Hayden's eyes in live PIE. Automated tests prove logic only. Hayden should never have to load UE
> just to find that a known problem is still there — builds go to Hayden only with a short "try this / known broken" note.

---

## Decisions (Hayden, 2026-12-06)
- **Milestone A scope cut** (made outside the repo, recorded in `docs/SCOPE_DECISIONS.md`): arming sword with a free
  off-hand, first person only, base warrior kit = kick + battle surge. Shield (returns with the Knight specialization),
  longsword (returns as a true two-hander), spells and the third-person exploration camera are out of Milestone A.
- **First real playtest = goblin pack slice** (A3.5), not the full Floor 1 roster.
- **Agents may author anything, character motion included** (AGENTS.md rule 5 relaxed). Hayden still judges every
  visual result in live PIE.
- **Personal, non-commercial game.** Never sold; at most shared with friends. Non-commercial tool licences are OK
  (still check each licence's terms on *sharing* builds with friends).
- **Co-op multiplayer is a design target from now on.** All new gameplay code is server-authoritative: the server
  decides hits, damage, AI and abilities; clients receive results. Gore/VFX are cosmetic and simulated per client.
  Existing code is converted as it is touched (AI first). See `docs/research/ENEMY_AI_RESEARCH.md` phase 7.
- **No asset purchases.** Generation + free/non-commercial tools + Meshy (with approval) only.
- **Design docs are the long-term vision, not the backlog.** Nothing from `GAME_SYSTEMS_DESIGN.md` is built until an
  earlier milestone shows it is needed.
- **"Push deeper or go home" tension is dropped.** Dungeon diving and progression remain core.
- **Visual bar for combat:** the sword, hands, grip and enemy tells must read clearly in motion (a hideous sword game
  loses the nuance). Non-combat polish (cloak clipping etc.) waits.
- **Asset sources** (FBX, `.blend`, Meshy downloads) may stay on Hayden's PC; list each in `docs/ASSET_SOURCES.md`.
- **Enemy variety matters.** Different enemies need genuinely different, intelligent behaviour; too much of one enemy
  is boring. Temporary per-floor baseline (Hayden-approved 2026-12-06): ~3–4 enemy families with variants + 1–2 Rival
  Climbers + 1 boss (~8–10 distinct behaviours).
- **1P weapon framing reference: Vermintide 2** (Hayden 2026-12-06: "elite framing for all the weapons"). Reference image sent to
  Gemini; the 1P view layer's per-weapon guard poses aim for that look (full body stays, framing is local-viewer only).
- **Goblin asset route:** Meshy (generate free concept preview and confirm credits with Hayden before spending).
- **Doc & chat brevity (Hayden, 2026-12-06):** Keep research/proposal/review docs ≤100–120 lines; keep Hayden-facing
  chat to plain-English decisions/blockers only (technical back-and-forth stays in git docs).
- **`.agents/skills/ashen-rig-dismember` rejected and deleted.** Dismemberment is redesigned from
  `docs/research/DISMEMBERMENT_RESEARCH.md`.

## Work lanes
- **PC lane (Gemini, or Claude through the desktop link, + Hayden):** anything needing UE/PIE/Blender on Hayden's
  machine — builds, imports, animation, playtests. Claude reaches Blender through Blender MCP and the repo through
  the desktop link when Hayden has it connected.
- **Cloud lane (Claude, git only):** design docs, C++ logic written for the PC lane to build, tooling/CI, research,
  headless prototypes (dungeon graphs, terrain heightmaps, simulation).

---

## What Genuinely Works Today (Verified in UE 5.9)
- **Combat logic (`AshenCombat`):** branching combo graph (`UWeaponDataAsset`), parry/clash/block/riposte, directional
  dodge, swept blade traces, 4-slot GAS skills + cooldowns, knockdown ragdoll, Chaos crates. Hayden: player attacks and
  spells "felt good".
- **Dungeon loop logic (`AshenWorld`):** room-tile stitcher (`FAshenDungeonLayoutGenerator`), camp bedroll rest, death
  rollback + Fragmented Soul recovery, Crystal Threshold transit, Floor 1 look-dev rig.
- **UE 5.9 foundation:** Mutable + MetaHuman + ChaosCloth, `L_DungeonGym`, `MHC_JohnAshenSpire_Body/Head` with 69
  retargeted clips. Existing monster meshes: Ash Hound, Highland Troll, Vault Guardian (`/Game/Art/Characters/Monsters/`).
- **Pipelines:** sole socket writer (`socket_contract.json`), data-driven gear (`GearCatalog.json` → Mutable).
- **Not good:** enemy AI ("terrible, even 1v1" — causes diagnosed in `docs/research/ENEMY_AI_RESEARCH.md`), no
  dismemberment worth keeping, no replication code.

---

## Process
- [x] Adopt `AGENTS.md` v2.2 (Hayden-approved 2026-12-06; `.agents/rules/*` archived to `docs/archive/agents_v1/`).
- [x] Infra #1: `tools/check_repo.py` + self-test + GitHub Actions `repo-checks` (Checked: CI run 47596332761 green);
      central `UE5_ROOT` / `BLENDER_EXE` via `tools/AshenEnv.ps1` / `tools/ashen_paths.py`.
- [ ] Infra #2: `run_checks.ps1` matches test names to `tools/expected_tests.txt` (Checked on PC: 22/22 exact names); Logic/Render
      filter split still to do.

## Milestone A — Ten Minutes of Real Combat (ACTIVE)
Goal: Hayden plays ~10 minutes in one dungeon, first person, with a one-handed arming sword + kick + battle surge
against varied, smart enemies that come apart when hit — and wants to play again. First real playtest: the goblin
slice (A3.5).
- [ ] **A0 — Sword grip & readability:** arming sword mesh (Forma-Pipe, hard surface) on `weapon_r_socket`; grip posed
      by eye in Blender around the real sword mesh, layered onto the finger bones; socket placed by eye in the posed
      hand; `GetFingerCurlProfile` curl table deleted (plan: `SCOPE_DECISIONS.md` "The grip fix"). Free off-hand:
      loose fist near the chest in guard, out of frame during swings. Live PIE sign-off.
      Already Checked and kept: forearm twist under Mutable, `A_John_Combat_*` wiring + root-lock, grip measurement,
      1P view layer (`FAshen1PGuardPose`; its number tuning is past the two-attempt cap, A1.5 replaces it in 1P).
      Parked with the shield: shield grip, the shield 1 cm self-test failure (-0.8 mm baseline).
      **Known bug (Hayden PIE 2026-12-06):** looking down with weapons drawn puts the camera inside the gambeson
      collar/chest. Fix in the 1P view layer: camera near-clip/forward offset or local-viewer-only collar/neck
      hiding; add a "look down 60°" shot preset + a check that the camera is outside the body.
- [x] **A1 — AI instrumentation + honest attack timing (pure C++, cloud lane writes / PC lane builds):** *(Hayden-approved 2026-12-06 as "a good step in the right direction… pretty good for now". Follow-up for A2: the spark/glint
      tell may be too easy once real attack anims carry the tell; revisit then. Checked on PC @ ba87501 incl. review fixes 5efb338:
      `tools/run_checks.ps1` → `[TESTS] PASS (22/22)`, see `docs/proposals/GEMINI_REVIEW_A1.md`; clip-timestamp timing deferred to A2)* telemetry;
      single windup scaling with a readable minimum; strike no longer re-aims every frame; human-like reaction delays;
      per-archetype poise / flinch budget on `UAshenCombatComponent` (fixes light-spam stunlock — Hayden: knight duels
      "way too easy"); phase timing from authored per-clip timestamps at PlayRate 1.0; hit traces return the real bone
      (capsule currently eats the hit → `BoneName == None`). *(Current `UAshenAnimInstance` has no montages/notifies/root
      motion, so montage work waits for A2.)*
- [ ] **A1.5 — First-person combat set + base warrior kit:** a 1P set authored for the camera (VT2 clarity; replaces
      the hip-level Mixamo clips + IK in first person): guard idle, light combo, heavy, block, kick. Source: open
      (proposal: agent-authored key poses in Blender, Hayden judges). Mocap stays for third person (enemy knights,
      player 3P) per `SCOPE_DECISIONS.md`. Kick = posture-breaking boot; battle surge = meter from clean hits/blocks/
      parries, spent for a few seconds of faster attacks and no flinching. Both on Q/E, any one-handed weapon.
      Done so far (branch `claude/remove-shield`, Checked): shield + Shield Charge removed; combo graph = VT2 Sword
      moveset (H1 heavy sweep, Push from the guard, Push-Attack stab); Kick on Q (`UAshenGA_Kick`, no kick clip yet).
- [ ] **A2 — AI architecture rebuild** (phase 3): minimal AnimBP with a montage slot + Motion Warping on new rigs;
      StateTree + C++ tasks replace the `Tick` switch; server-side director with attack slots/tokens around each
      player; one data asset per enemy type; targets any player, not player 0; server-authoritative from day one.
- [ ] **A3 — Goblin pack vertical slice** (phase 4): new goblin enemy (Meshy, free preview before credit spend;
      animation via Meshy rig/animation, mocap retarget or agent-authored, VT2-rough 3P bar), director + attack
      tokens, pack of ~8 vs arming sword + kick + surge, first dismemberment pass on goblins.
- [ ] **A3.5 — First real playtest (goblin slice):** Hayden plays ~10 min in `L_DungeonGym` with a short "judge only /
      known broken" card → fun yes/no + notes.
- [ ] **A4 — Floor 1 roster v1:** goblins (fodder + at least one variant role), wolves (pack flankers, reuse Ash
      Hound), troll (early elite, reuse Highland Troll), one Rival Climber (no fairness cap). Each gets distinct
      behaviour, not a reskin.
- [ ] **A5 — Pacing:** encounter mixing/director so 10 minutes has rhythm (research phase 5).
- [ ] **A6 — Milestone A playtest → fun? yes/no + notes.**

## Milestone B — Dungeon Diving & Progression
- Generated multi-room dungeons that flow (mission graph → room templates; `docs/research/GENERATION_TOOLING_RESEARCH.md`
  §4), loot, attribute/proficiency/class growth. Dungeon-graph generator + flow metrics can start early in the cloud lane.

## Milestone C — Floor 1 Vertical Slice
- Generated Floor 1 terrain (own heightmap/erosion pipeline + UE Landscape + PCG; free/non-commercial tools for
  look-dev), village hub, multiple dungeons, boss, co-op playable with a friend.

## Milestone D — Scale-Up Generation
- One seed + recipe per floor (`FloorSpec.json`), `build_floor.py --floor N --seed S` regenerates a floor headlessly.
  Learning path in the generation research doc.

## Polish list (not scheduled)
- Gear mm-fit items from DEVLOG Session 31 (shield rear handle, crossguard seam/UVs, belt/scabbard, cuff flare),
  replace temporary `Starter_Boots`, cloak clipping, reproducible base body FBX/blend (`ASSET_SOURCES.md`).

## Open questions for Hayden
- None blocking right now (v2.2, Milestone A roadmap, temporary per-floor enemy baseline, and Meshy-with-preview goblin route approved 2026-12-06).
