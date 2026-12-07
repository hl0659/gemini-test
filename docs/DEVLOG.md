# Ashen Spire — Development Log (Active Window)

> Keeps the **most recent 3 sessions** only (~4–8 KB cap). Older entries live in git history (no archive file).

---

## 2026-12-07 — Gemini — A1.5 1P L1 cock-back/arc & Active-aligned Kick + 7.5° cam dip   (branch: a15/1p-motion-pass, commits: a8e0d94..HEAD)

Status: Checked (Blender FK gates + UE 5.9 import + build + 25/25 logic + 4/4 real DX12 PIE render + 5s PIE MP4 + repo checks passed; visual sign-off needs Hayden-approved in live PIE)

Changed:
- `tools/blender/author_1p_winner.py`, `Content/Art/Animations/JohnAshenSpire/FirstPerson/A_John_1P_{LightSlash_L1,Kick}.uasset`: kept `GuardIdle` byte-identical; re-authored FK `L1` with visible 2-o'clock cock-back (`f03–f06`, `4/4` on screen), brief left-hand windup brace before clearing, wider diagonal cleave (`f08–f10` `tip_ndc` `+0.248 → -0.847`, `ratio=2.92`, `elb_pk=f7 < wri_pk=f9`), and low-arc recovery (`0` reticle hits); re-authored FK `Kick` with peak hip push moved into the `0.18–0.30 s` Active window (`f06→f09`, `foot_f09_z=1.317 m` inside `[1.18, 1.34] m`, `push_bend=12.0°`, `hold_drift=0.0025 m`, `planted_r_reach=0.9589`).
- `Source/AshenCombat/{Public,Private}/AshenCharacter.*`: overrode `CalcCamera` to apply a local-viewer-only `-7.5°` pitch dip (`ComputeKickCameraPitchDipDeg`, smoothed back via `SmoothedKickCameraPitchDipDeg` on mid-Kick interrupt) without mutating `ControlRotation`, `CameraPunchPitch`, or external cameras.
- `tools/blender/render_1p_anim_review.py`: fixed `CLIP_PHASES["kick"]` to `(0,0.18)/(0.18,0.30)/(0.30,0.77)`, fixed left-foot `ball_l` telemetry (kept `sy <= 0.55`), mirrored `-7.5°` 1P Kick camera dip.
- Flagged Rule-5 commits (`742f871`, `be199a9`): registered `AshenPIE.A15CombatMotionCapture` in `tools/expected_render_tests.txt`; shifted Kick gate check frames to Active `f06–f09` and added stricter L1 windup/reticle + Kick dipped-boot/torso-clearance gates (all existing numeric thresholds unchanged); added fail-closed `PlayerCameraManager` `-7.5°` 1P dip & `0°` external-view dip-target assertions to `AshenPIE.A15CombatMotionCapture`.

Checked (command → result):
- `author_1p_winner.py` → exit 0 (`L1`: `windup_guard=4/4`, `recovery_reticle_hits=[]`, `ratio=2.92`, `elb_pk=f7 < wri_pk=f9`, `min_cam=0.434 m`; `Kick`: `foot_f09_z=1.317 m`, `push_bend=12.0°`, `hold_drift=0.0025 m`, `ball_dipped_ndc_y=-0.463` at `f09`, peak `-0.461` at `f10`).
- `tools/ue5_import_1p_anims.py` → `A15_1P_ANIM_IMPORT`: `errors: []`, `worst_finger_3d_rot_err_deg: 0.0` on all 3 clips.
- `.\tools\run_checks.ps1 -All` → `[BUILD] PASS`, Logic `25/25 PASS`, Render `4/4 PASS` (`FPS=85.3, Moved=129.6cm, Mutable=True`, incl. `A15CombatMotionCapture` S2 camera-dip assertions); `a15_1p_combat_pie.mp4` (`1,201,549 bytes`) & `a15_review_contact_sheet.png` visually inspected.
- `python tools/check_repo.py` → `[CHECK_REPO] OK - 617 game-path refs, 33 catalog refs, 77 python files, 29 listed tests, 101 doc links, 0 problems`.
- `python tools/test_check_repo.py` → `[CHECK_REPO_SELFTEST] OK - clean repo passes, 9/9 planted violations caught by exactly their rule`.

Not checked:
- Live interactive PIE playtest & feel (needs Hayden, incl. getting hit mid-Kick to verify S1 smooth ease-out); `L2/L3/H1–H3/Block/Push` (deferred until L1 + Kick PIE sign-off); `NM_Client` co-op replication of Kick/L1. Noticed, not touched: `CameraPunchPitch`/`CameraPunchRoll` in `AshenCharacter.cpp` are written/decayed but not wired into `CalcCamera`; `tools/peer_claude.ps1` does not check `%APPDATA%\npm` on PATH; `A15CombatMotionCapture` should fold into `VisualHarnessTier1` presets later.

Known problems / still broken:
- Kick still has no 3P clip for remote observers; `a15/review-followups` STR Kick tuning (`Base=200, PerSTR=36`, blocking `HeavyBrute` knockdown) still awaiting Hayden PIE call.

Needs from Hayden:
- Live PIE visual sign-off on `a15/1p-motion-pass` (L1 cock-back/diagonal cleave/recovery + `[Q]` Kick 1P boot visibility & `-7.5°` camera dip) + Rule-5 sign-off on `742f871` and `be199a9`.

Next step:
- Hayden live PIE sign-off on `a15/1p-motion-pass`, then proceed to held visual/PIE branches (`a0/lookdown-collar`, `a3/gore-hitbone`).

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
