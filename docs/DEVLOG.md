# Ashen Spire — Development Log (Active Window)

> Keeps the **most recent 2–3 sessions** only (~4–8 KB cap). Older entries live in `docs/DEVLOG_ARCHIVE.md`.

---

## 2026-12-06 — Claude — A0 arming sword + hand-posed grip in Blender   (branch: claude/scope-cut-milestone-a)

Status: Hayden-approved (grip pose in Blender, palm-side view); not yet in UE

Changed:
- `tools/forma/build_arming_sword.forma` → `ArtSource/Forma/SM_Weapon_ArmingSword_01.glb`: 95.8 cm arming sword; grip oversized
  to ~4.24 x 3.45 cm because John's fingers (knuckle..tip ~9-10.6 cm) are longer than a 3.3 cm grip's circumference.
- `tools/blender/ashen_grip_wrap.py`: the approved workflow - Hayden places the handle, each finger wraps base→tip
  (joint closes until the NEXT segment lands), ring/pinky pressed ~3-4 mm into neighbours. Helpers in
  `ashen_grip_solver.py`; `ashen_grip_guard.py` = live "solid hand" readout for manual posing.
- `tools/blender/grip_placements.json`, `grip_reference_poses.json`: approved placement + pose `step6_four_fingers_pressed`.

Checked (command → result):
- `forma-3d eval --strict --scene` → `OK parts=4`, all parts watertight, 0 non-manifold edges.

Not checked:
- UE import, FBX round trip of the pose onto `SK_Ashen_MetaHuman`, in-game look. `socket_contract.json` grip_shapes still
  describe the longsword (radius 1.7) - update when the arming sword replaces it on `weapon_r_socket`.

Known problems / still broken:
- Physics-squeeze and automatic grip search approaches failed (fingers hooked or closed backwards); abandoned.
  `tools/blender/ashen_grip_physics.py` left untracked, not committed.

Needs from Hayden:
- Nothing; next is exporting the pose to UE.

Next step:
- Export the grip pose as a 1-frame animation, layer it onto the finger bones in `UAshenAnimInstance` (applied after
  the metacarpal reset), place `weapon_r_socket` from `weapon_matrix_in_hand_space`, delete the curl table.

---

## 2026-12-06 — Claude — Record Milestone A scope cut in repo docs   (branch: gemini/a0-1p-ready-presentation, uncommitted)

Status: Unverified (docs only)

Changed:
- `docs/SCOPE_DECISIONS.md`: added to the repo (was written outside it, untracked).
- `docs/ROADMAP.md`: Milestone A rewritten to the cut scope (arming sword, 1P only, kick + battle surge, no shield/spells);
  new A1.5 (1P combat set + base kit) and A3.5 (first real playtest = goblin slice); work lanes note Claude's desktop link.
- `AGENTS.md`: rule 5 relaxed (agents may author motion/art; Hayden still judges); rule 6 = combat 1P, 3P exploration later.
- `docs/DESIGN_BIBLE.md`: dummy training allowed (per scope doc).

Checked (command → result):
- `python3 tools/check_repo.py` → `[CHECK_REPO] OK - 606 game-path refs, 33 catalog refs, 62 python files, 22 listed tests, 0 problems`

Not checked:
- Other docs (README, DESIGN_BIBLE §4 class acquisition) still describe the old scope; `SCOPE_DECISIONS.md` wins where they disagree.

Needs from Hayden:
- A1.5 animation source call; commit/push of these doc changes.

Next step:
- A0: arming sword via Forma-Pipe, then pose the grip by eye in Blender.

---

## 2026-12-06 — Gemini — A0 1P View Layer (VT2 Framing), Root-Lock, Palm-Seated Grip & Review Fixes #1–#5 (branch: gemini/a0-1p-framing)

Status: Checked (mechanical checks + 8/8 PIE stills; A0 visual sign-off still open — right-hand thumb pose handed to Claude for fresh eyes)

Changed:
- `WeaponDataAsset.h`, `AshenAnimInstance.*`, `AshenCharacter.*`, `AshenCombat.Build.cs`: implemented data-driven `FAshen1PGuardPose` local-viewer-only 1P view layer (`IsLocallyControlled() && !bExternalView && bArmedNow`) tuned to Hayden's Vermintide 2 sword & shield framing (tucked left shield ~24% width, lower-right sword + 30° CW blade angle, open center ~60%); added hard root-lock + 14 cm horizontal pelvis drift clamp in `SampleSequencePose` (fixing H1 `A_John_Combat_Attack_02` walking ~140 cm out of the 1P camera); documented twist overwrite (Nit #5).
- `tools/pipeline/socket_contract.json`, `SK_Ashen_MetaHuman.uasset`: moved `weapon_r_socket` to curled-palm center `[-8.0, 2.8, +0.55]` via `ue5_apply_socket_contract.py` (fixing finger clipping: `min_grip_mm` `-16.9 mm` → `-3.4 mm`, `min_guard_mm = +13.6 mm`); `SwordGrip` thumb left at neutral RefPose (`0/0/0`, `Oppose=0`) after hitting 2-attempt cap.
- `AshenCombatTests.cpp` *(Review #1/#2/#3)*: added deterministic isolated-mesh sweep-direction assertions in `Pillar2LifeInTheHands` confirming `SlashLeft`, `SlashRight`, `Overhead`, and `ShieldBash` (`hand_l` `+68 cm` in-place) match `PerformActiveBladeSweep`.
- `AshenWorldTests.cpp` *(Review #4 + well-lit QA)*: added 1 cm threshold-crossing self-test on `shield_hand_l_socket`, `r.MotionBlurQuality 0` crisp hand close-ups, and a bright well-lit 1P inspection shot (`01c_1P_Idle_WellLit.png`).

Checked (command → result):
- `tools/run_checks.ps1 -SkipBuild` → `[TESTS] PASS (22/22 logic tests succeeded, names match tools/expected_tests.txt, 0 automation warnings/errors)`
- `Automation RunTests AshenPIE.A0GripAndReadability` → `Result={Success}` (`min_guard_mm=13.6`, `min_grip_mm=-3.4`, `self_test=1`, `shots=8/8`)
- `tools/run_pie_verify.ps1` → `[PIE_VERIFY] PASS — Live-PIE smoke thresholds met (FPS=67.9, Moved=156.6cm, Mutable=True)`
- `python tools/test_check_repo.py` & `python tools/check_repo.py` → `6/6 planted violations caught` / `0 problems`

Not checked:
- 5–8 s PIE MP4 motion capture (deferred pending right-hand thumb pose); live Hayden sign-off on A0 & A1 feel.

Known problems / still broken:
- **Right-hand thumb pose (hit 2-attempt cap, handed to Claude):** `ApplyHandPoseLayer` only exposes 2 Euler axes (`Pitch` + `Yaw`, no `Roll`) on `thumb_01_r`; neutral `0/0/0` sits flush on the leather between index & crossguard (`+13.6 mm`), but Hayden rejected the look vs VT2. Needs fresh eyes (3-DOF thumb `Roll` + contact solve, or a real authored 1-frame grip pose asset).
- In 1P PIE smoke, `max_forearm_twist_deg` hits `100.7°` during IK wrist alignment (3P external view stays `8.3°`).
- Noticed, not touched: `AshenCombat.AI.CombosFeintsAndReactiveBlock` hit a one-off RNG flake (`>= 3 windups`) on one run, passed on re-run.

Needs from Hayden:
- Nothing right now — handing `gemini/a0-1p-framing` to Claude for cold review + fresh eyes on the right-hand sword thumb pose.

Next step:
- Claude: cold-review `gemini/a0-1p-framing` (1P view layer, root-lock, isolated sweep test) and propose/implement a clean fix for the right-hand thumb pose (or approve parking thumb micro-pose for A2/A3 authored clips).

---
