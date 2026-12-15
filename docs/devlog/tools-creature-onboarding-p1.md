## 2026-12-14 — Claude (Builder) — C3 phase 1: one creature onboarding path, import + gore   (branch: tools/creature-onboarding-p1, commits: c198bfa..HEAD)

Status: Checked

Changed:
- `tools/lib/creature_profile.py` + `tools/test_creature_profiles.py`: pure-Python schema/validator/step parser + planted-defect test (CI step + judge tripwire).
- `tools/lib/ue5_asset_import.py`, `tools/lib/ue5_gore_import.py`, `tools/ue5_onboard_creature.py`: shared UE path, one entry point (`retarget` → "not yet").
- `Config/Creatures/Goblin.json`: goblin profile; SKM/skeleton/zone/gib paths are read from `Config/Gore/Goblin.json`, not copied.
- `tools/run_ue_python.ps1`: `-WithRHI` switch. Old and new scripts compile materials, which raises under `-NullRHI`.
- Deleted `tools/ue5_import_goblin_assets.py`, `tools/ue5_import_goblin_gore.py`; refs fixed in `docs/ASSET_SOURCES.md`
  (+ missing shaman-staff texture row the validator found), `Config/Gore/Goblin.json` note, `build_goblin_gore_parts.py`, `docs/CODEBASE_MAP.md`.

Checked (command → result):
- Equivalence, own worktree, headless, 5 folders (`Goblin_Floor1` incl. Gore, `Animations/Goblin`, `Meshes/Weapons`, `Art/Materials`, `Data/AI`;
  all 43 files the old scripts wrote are inside them). Old scripts byte-identical to `edaabc2`.
  - A = committed; B = old import (`GOBLIN_ASSETS_IMPORT_ALL_OK`) + old gore (`GOBLIN_GORE_IMPORT_ALL_OK`); C = `ue5_onboard_creature.py --creature Goblin --steps import,gore` (`CREATURE_ONBOARD_OK`). Content restored between runs.
  - `diff_asset_dump.py B C` → `ASSET_DIFF_SAME 226 assets identical`; B and C wrote the same 43 files.
  - A vs B (info) → `ASSET_DIFF_SAME 226 assets identical`. A, B, C are byte-identical (SHA-256 `99cd4c737ae90a54…`).
  - End state: 0 Content changes beyond the 67 pre-existing LFS-noise files, each byte-identical to `HEAD` (`git hash-object --no-filters`).
- `python tools/test_creature_profiles.py` → `OK - 1 profile(s) valid, 23 planted defects rejected, 40 assertions`; validate() stubbed → `FAIL - 23 problem(s)`.
- Local-source preflight: renamed one gore FBX → `missing_local_sources` named it.
- `python tools/test_diff_asset_dump.py` → `OK - 50 assertions: identical dumps exit 0, 14 planted differences exit 1, bad input exits 2`
- `python tools/check_repo.py` → `[CHECK_REPO] OK - 866 game-path refs, 34 catalog refs, 110 python files, 43 listed tests, 118 doc links, 0 problems`
- `tools/run_checks.ps1 -Logic` → `[BUILD] PASS`, `[TESTS] PASS (36/36 logic tests succeeded, names match tools/expected_tests.txt, 0 automation warnings/errors)`

Not checked:
- Things the dump can't see: material expression graphs (gore + staff materials), PhysicsAsset bodies, StaticMesh sockets.
- Troll-only paths (`cleanup`, `build_niagara_vfx`, `ue_normal_ref_up`, weapon `length_cm_range`) are never run by the goblin profile.
- No PIE or visual check. Nothing visual is meant to change: B and C dump identical.

Decision — hand-pose FBX lives in the creature profile: `rig_goblin_ue5.py` emits it alongside the SKM FBX; import needs it immediately
for the fail-closed grip verify; `ue5_retarget_rig.py`/RigProfiles have no hand-pose concept; `ue5_import_hand_poses.py` is John-only.

Troll rework map (`origin/a4/highland-troll`, read-only). OPEN = not covered or behaviour differs:
| Troll function / step | Replacement |
|---|---|
| `_import_texture`, `_create_or_update_mi` | `import_texture`, `create_or_update_mi` ← `import.textures`, `import.materials` (`dest: /Game/Art/Materials`) |
| `_delete_legacy_troll_anims`, stale SKM/Skeleton/PhysAsset + stray hand-pose deletes | `cleanup` ← `import.cleanup.delete_folders` / `delete_assets` |
| `_import_troll_skm` (215–250 cm gate) | `import_skeletal_mesh` ← `import.mesh` (SKM path from `Config/Gore/HighlandTroll.json`) |
| `_import_troll_handpose` | `import_hand_pose` ← `import.hand_pose`. OPEN: library also sets exported-time length, keeps redundant keys, locks root; re-check the troll pose |
| `_import_troll_maul` (+2K textures, MI, 175–235 cm gate) | texture group + MI + `weapons[]` with `length_cm_range`. OPEN: troll set slot 0 even with no slots |
| SKM slot assign (in-place edit) | `assign_all_slots` (new `SkeletalMaterial`s, goblin behaviour). OPEN: compare slot data on rework |
| `build_goblin_physics_asset_and_verify_gore_bones` | `import.mesh.build_gore_physics_asset` |
| `apply_highland_troll_contract` | `import.socket.apply`. OPEN: function exists only on the troll branch; validator rejects it until it lands |
| `build_all_niagara_vfx` + GroundSlam check | `import.build_niagara_vfx` + `require_assets` |
| gore `_import_static_mesh`, `_sample_ref_pose_bone_transforms`, `_map_effect_enum`, `_make_transform_from_axes` | `import_static_gore_mesh`, `sample_ref_pose`, `EFFECTS`, `transform_from_axes` |
| gore `_import_skinned_gib` | `import_skinned_gib`. OPEN: library sets `update_skeleton_reference_pose=False`, `use_t0_as_ref_pose=True` (troll used defaults) |
| gore `_build_ue_cut_basis` | `cut_basis("ue_normal_ref_up")` ← `gore.cut_basis` |
| tuck 1.4 cm, scale (0.76,0.76,0.90), `DA_Gore_HighlandTroll`, manifest | `gore.stump_tuck_cm`, `stump_scale`, `profile_asset`, `manifest` |
| loads existing gore mats; no archetype rebuild | `gore.build_gore_materials=false`, `rebuild_enemy_archetypes=false`, `ensure_dropped_weapon_collision=false` |
| `.get()` trigger-rule defaults (16.0 …) | none: all 7 keys required from `Config/Gore/HighlandTroll.json` (it has them) |
Old goblin gore read `max_world_gibs`/`gib_lifetime_sec` from the top level (always the defaults 20/35); the library reads `trigger_rules`, which hold the same values for the goblin.

Known problems / still broken:
- Dropped: `--calibrate-socket` (a second writer of `socket_contract.json`, AGENTS rule 7), the `[GOBLIN_BONE_AXIS]` log-only probe, and `--shaman-only`.
- Old and new runs both hit one Interchange `ensure` on the hand-pose import (`BakeKeyCountForAnimationPayload`); the run still passes.

Noticed, not touched:
- Onboarding relies on generated sources (FBX/PNG/gore manifest) that exist only on this PC, dated Dec 8–9 (copied read-only from the main checkout's
  ignored `ArtSource/`). A vs B is identical, so they still reproduce the committed goblin Content.
- `Source/AshenCombat/Public/AshenGoreTypes.h:47` comment still names `ue5_import_goblin_gore.py` (C++, out of scope).
- `Config/Gore/*.json` `gore_flesh_material` = `MI_Ashen_GoreFlesh`, which is missing from Content and read by no script.
- C++ builders keep goblin names (`BuildGoblinPhysicsAssetAndVerifyGoreBones`, `BuildGoblinGibPhysicsAsset`) but serve every creature (C4).

Needs from Hayden:
- nothing (the CI tripwire flags the workflow + new judge files: it adds a test step and tripwire paths and weakens no check).

Next step:
- Kael gate. Then C3 phase 2 (retarget), and the troll rework through `Config/Creatures/HighlandTroll.json`.
