# Ashen Spire — Development Log (Active Window)

> Keeps the **most recent 3 sessions** only (~4–8 KB cap). Older entries live in git history (no archive file).

---

## 2026-12-07 — Gemini — A1.5 T1/T2 1P SwingPath (L1) + Active-aligned flat-sole Kick & 7.5° dip   (branch: a15/1p-motion-pass, commits: a8e0d94..HEAD)

Status: Checked (Blender FK Kick + UE 5.9 import + build + 26/26 logic + 4/4 real DX12 PIE render + 5s PIE MP4 + repo checks passed; visual sign-off needs Hayden-approved in live PIE)

Changed:
- `WeaponDataAsset.{h,cpp}`, `AshenAnimInstance.{h,cpp}`, `AshenCharacter.{h,cpp}`: implemented T1 `FAshen1PSwingPath` (centripetal Catmull-Rom + shortest-arc Slerp on continuous `[0..3]` timeline) on `L1`, driving local-viewer right-arm IK directly (`bDirectWeights`, path-only `0.96` reach clamp, `LeftPosWeight=0` so underlying `A_John_1P_LightSlash_L1` keeps torso coil + off-hand brace/clear) with `0.10 s` smooth interrupt fade-out; added `AddTickPrerequisiteComponent(CombatComponent)` so visible 1P sword and Active sweep evaluate on the exact same tick (fixed `86.72° → 4.39°` live lag); moved hardcoded `0.30f` heavy hold to `FAshenComboNode::HeavyApexHoldSeconds`; added local-viewer-only `-7.5°` Kick camera pitch dip in `CalcCamera` (`SmoothedKickCameraPitchDipDeg`).
- `AshenCombatComponent.{h,cpp}`: implemented T2 server-safe unified sweep (`ComputeActiveSweepSegmentWorld`) sampling `ActiveNode->SwingPath` from deterministic `FirstPersonCameraBaseWorldLocation` (per-weapon extended `ReachCm` kept, `165 cm` on arming sword `L1`, Hayden 2026-12-07).
- `tools/blender/author_1p_winner.py`, `render_1p_anim_review.py`, `A_John_1P_Kick.uasset`: kept `GuardIdle` byte-identical; aligned FK Kick push to Active `f06→f09` (`foot_f09_z=1.317 m`, `push_bend=12.0°`, `hold_drift=0.0025 m`) and countered upward shin tilt (`foot_dorsi_deg=-16°`; flat-sole appearance is visual-only for Hayden in PIE).
- Flagged Rule-5 commits (`742f871`, `be199a9`, `4110da3`, + Hayden-approved PIE gate commit): registered `AshenPIE.A15CombatMotionCapture` & `AshenCombat.Combat.SwingPathAndUnifiedSweep`; added `PlayerCameraManager` `-7.5°` 1P dip / `0°` external-target asserts + Hayden-approved live PIE `hand_r` tracking (`<= 5.0 cm`) and live rendered `weapon_r_socket` blade-tip vs T2 sweep ray alignment (`<= 6.0°`) checks.

Checked (command → result):
- `author_1p_winner.py` + `ue5_import_1p_anims.py` → exit 0 (`errors: []`, `worst_finger_3d_rot_err_deg: 0.0` on all 3 clips; Kick `foot_f09_z=1.317 m`, `ball_dipped_ndc_y=-0.463`).
- `.\tools\run_checks.ps1 -All` → `[BUILD] PASS`, Logic `26/26 PASS` (incl. `SwingPathAndUnifiedSweep`), Render `4/4 PASS` (`FPS=87.9, Moved=121.5cm, Mutable=True`; `A15_PIE_CAPTURE`: `l1_active=12 kick_active=29 l1_path_samples=6 l1_path_max_err_cm=3.30 l1_live_sweep_align_max_deg=4.39`); `a15_1p_combat_pie.mp4` (`1,231,086 bytes`) & `a15_review_contact_sheet.png` visually inspected.
- `python tools/check_repo.py` & `test_check_repo.py` → `OK` (`30 listed tests`, `0 problems`, `9/9` planted violations caught).

Not checked:
- Live interactive PIE playtest & feel of T1/T2 L1 + flat-sole Kick (needs Hayden, incl. LMB-hold promotion / mid-Kick interrupt ease-out and ±30° pitch swings); `L2/L3/H1–H3/Push/Block` recipes (deferred until L1 + Kick lock); `NM_Client` co-op replication. Noticed, not touched: `CameraPunchPitch`/`CameraPunchRoll` unwired in `CalcCamera`; `tools/peer_claude.ps1` lacks `%APPDATA%\npm` PATH fallback; remote 3P observer blade won't match local 1P `SwingPath` arc (cosmetic).

Known problems / still broken:
- Kick still has no 3P clip for remote observers; `a15/review-followups` STR Kick tuning (`Base=200, PerSTR=36`, blocking `HeavyBrute` knockdown) still awaiting Hayden PIE call.

Needs from Hayden:
- Live PIE visual sign-off on `a15/1p-motion-pass` (T1/T2 `L1` slash feel & hitbox alignment + flat-sole `[Q]` Kick + `-7.5°` dip) + Rule-5 sign-off on flagged test commits.

Next step:
- Hayden live PIE pass on `a15/1p-motion-pass`, then scale `FAshen1PSwingPath` or proceed to Step #2 (`a0/lookdown-collar`, `a3/gore-hitbone`).

---

## 2026-12-07 — Gemini — Sculta/Hullyeah spike & OpenCode goblin wrapper   (branch: infra/wrong-systems-goblin-tooling, commits: 81bad28..HEAD)

Status: Checked (all CLI/repo/Sculta/Hullyeah checks passed; temporary UE showcase `/Game/Maps/L_WrongSystemsSpike` & `/Game/Test/WrongSystemsSpike/` cleaned up after Hayden's look)

Changed:
- `tools/goblin_opencode.ps1`: added headless OpenCode free-tier "work goblin" wrapper (`-Mode scout|draft`, UTF-8 stdin-piped to avoid non-TTY EOF hang, dynamic `%APPDATA%\npm` PATH lookup, default `opencode/deepseek-v4.1-flash-free`, fail-closed exit codes).
- `tools/pipeline/make_ucx.py`: added pure-Rust/WASM `hullyeah-3d` as default `--backend hullyeah` (`225 ms` vs `58.7 s` CoACD on `SM_Crypt_DoorArch_01.glb`, preserves part names & `MI_Ashen_*` materials, verified `convex_elems=16` in UE 5.9 Interchange); kept `--backend coacd` fallback.
- `tools/forma/build_kit_wallbay_400.forma`: nudged keystone box `at=(21, 0, 367)` / width `26` to fix non-manifold seam caught by `sculta 0.4.6` (`carved_stone_trim`, line 99).
- `docs/research/GENERATION_TOOLING_RESEARCH.md` & `docs/CODEBASE_MAP.md`: logged `Rootcause` watch-list (Milestone C/D), `Sculta 0.4.6`, `Hullyeah 0.4.0` UCX adoption (keeping Cycles `ashen-lookdev-bake` for hero/monster sculpts), and `tools/goblin_opencode.ps1`.

Checked (command → result):
- `sculta eval --strict --scene` sweep over `tools/forma/*.forma` → `SCULTA_SWEEP: PASS=23 FAIL=0`
- `python tools/pipeline/make_ucx.py --input ArtSource/Exports/CryptKit/SM_Crypt_DoorArch_01.glb --out <scratch>/test_make_ucx_hullyeah.glb` → `status: PASS`, `backend: hullyeah`, `ucx_hull_count: 16` (`MAKE_UCX_EXIT=0`)
- `.\tools\goblin_opencode.ps1 -Mode scout -Model opencode/big-pickle -Prompt "Reply with just the word PONG"` → `PONG` (`exit 0`); missing prompt → `ERROR: Provide either -Prompt or -PromptFile.` (`exit 1`)
- `python tools/check_repo.py` → `[CHECK_REPO] OK - 605 game-path refs, 33 catalog refs, 72 python files, 28 listed tests, 97 doc links, 0 problems`
- `python tools/test_check_repo.py` → `[CHECK_REPO_SELFTEST] OK - clean repo passes, 9/9 planted violations caught by exactly their rule`

Not checked:
- Re-importing updated `build_kit_wallbay_400.forma` into UE 5.9 (`SM_Kit_WallBay_400`); `--backend coacd` regression run after lazy-import refactor; full `run_checks.ps1` (no C++/UE gameplay files modified).

Known problems / still broken:
- `build_crypt_portcullis.forma` takes ~36.8 s in `sculta 0.4.6` WASM (`WT=ok`); Hullyeah `voxel_remesh(res=96)` melts fine organic detail (do not use for monsters).

Needs from Hayden:
- Merge `infra/wrong-systems-goblin-tooling` when ready (or start next chat on Milestone A `A1.5` / live PIE sign-off).

Next step:
- Return to Milestone A (`A1.5` 1P animation pass + `a0/lookdown-collar` / `a3/gore-hitbone` PIE sign-off).

---

## 2026-12-07 — Gemini + Claude — Overnight queue merges & Hayden design calls   (branch: main, merges: 6 branches)

Status: Checked (all 6 Hayden-approved branches merged to `main`, `tools/run_pie_verify.ps1` retired, `AshenPIE.VisualHarnessTier1` added to `tools/expected_render_tests.txt`, full integrated `-All` + Python/PowerShell self-tests green; visual branches `a0/lookdown-collar`, `a3/gore-hitbone`, `a15/1p-anim-bakeoff`, `a15/review-followups` held unmerged for live PIE / 1P anim pass)

Changed:
- Merged Hayden-approved branches: `docs/overnight-notes`, `fix/ai-combo-flake` (deterministic `FRandomStream` duel AI), `infra/logic-render-split` (`run_checks.ps1 -Logic/-Render/-All` + `CheckVerify.ps1` + `test_run_checks.ps1` + dual-manifest `check_repo.py`), `a2/combat-director` (`docs/research/RPG_PARTY_AI_DESIGN.md` + server-only `UAshenCombatDirectorSubsystem` + `UAshenEnemyArchetype` + 120 s soak test, unwired), `b1/dungeon-mission-graph` (`tools/dungeon/mission_graph.py` + `test_mission_graph.py`), and `infra/visual-harness-tier1` (`Config/QA/visual_harness_presets.json`, `AshenPIE.VisualHarnessTier1`, `tools/visual_harness.py`, `tools/test_visual_harness.py`).
- Retired `tools/run_pie_verify.ps1` (Hayden-approved 2026-12-07) and added `AshenPIE.VisualHarnessTier1` to `tools/expected_render_tests.txt` (`3/3` render gates).
- `docs/DECISIONS.md` & `docs/ROADMAP.md` & `docs/CODEBASE_MAP.md`: logged Hayden's 2026-12-07 calls (RPG Party AI `SquadBudget` + off-screen audio/windup + shared scaled co-op encounter budget + broken goblin 50/50 coin flip; full head/limb dismemberment with explicit hit bone winning over Overhead; dual progression+shortcut lever-gates; A1.5 slash cock-back & 1P kick visibility; well-lit visual harness test room; ticked Infra #2).

Checked (command → result):
- `.\tools\test_run_checks.ps1` → `[RUN_CHECKS_SELFTEST] OK - 6/6 planted failures caught, 2/2 manifests valid`
- `python tools/test_check_repo.py` → `[CHECK_REPO_SELFTEST] OK - clean repo passes, 9/9 planted violations caught by exactly their rule`
- `python tools/dungeon/test_mission_graph.py` → `[MISSION_GRAPH_TESTS] OK - 10/10 planted defects caught, 500/500 seeds valid`
- `python tools/test_visual_harness.py` → `[VISUAL_HARNESS_TESTS] OK - 9/9 checks passed`
- `python tools/check_repo.py` → `[CHECK_REPO] OK` (0 problems)
- `.\tools\run_checks.ps1 -All` → `[BUILD] PASS`, Logic `25/25 PASS`, Render `3/3 PASS`

Not checked:
- Held visual/PIE branches (`a0/lookdown-collar`, `a3/gore-hitbone`, `a15/1p-anim-bakeoff`, `a15/review-followups`) not merged yet; well-lit test room preset for Visual Harness not yet authored; real `NM_Client` multiplayer replication for `UAshenCombatDirectorSubsystem`.

Known problems / still broken:
- `a15/1p-anim-bakeoff` needs 1P animation pass (slash cock-back anticipation + longer arc, 1P kick raised into view, left-hand + wider motion); `VisualHarnessTier1` needs well-lit test room presets; `a3/gore-hitbone` needs explicit-hit-bone-wins tweak + bare-head/limb severing in A3.

Needs from Hayden:
- Pick next focus: 1P animation pass on `a15/1p-anim-bakeoff` or live PIE pass on `a0/lookdown-collar` / `a3/gore-hitbone`.

Next step:
- Continue Milestone A true next steps (A1.5 1P animation pass + A0/A3 PIE sign-off).
