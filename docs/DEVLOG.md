# Ashen Spire — Development Log (Active Window)

> Keeps the **most recent 2–3 sessions** only (~4–8 KB cap). Older entries live in `docs/DEVLOG_ARCHIVE.md`.

---

## 2026-12-06 — Claude — A0 grip, poses and look-down in UE   (branch: claude/scope-cut-milestone-a, commits: c8424d2..26c72a1)

Status: Checked (mechanical + PIE checks); visual result needs Hayden-approved in live PIE

Changed:
- `tools/ue5_import_hand_poses.py`, `ue5_import_arming_sword.py`, `socket_contract.json`: poses, sword, socket from Blender grip.
- `AshenAnimInstance.*`: hands copy the pose anims (new `OffhandReady`); curl table + contact solve deleted.
- `AshenCharacter.*`: player = arming sword, free off-hand, no shield; 1P camera blends to the eye point at 30–60° down.
- Tests (commit 5d97419, flagged): shield asserts off the player; A0 adds `06_1P_LookDown60` + neck-off-screen check.

Checked (command → result):
- `ue5_import_hand_poses.py` → worst bone-angle error 0.24° (wrong-pose control: 29 bones flagged)
- `tools/run_checks.ps1` → `[TESTS] PASS (22/22 logic tests succeeded, ... 0 automation warnings/errors)`
- `AshenPIE.A0GripAndReadability` → `Result={Success}`, shots 8/8, self_test 1cm=9.7mm / 9cm=-19.5mm, lookdown bones on screen: none
- `tools/run_pie_verify.ps1` → `PASS — Live-PIE smoke thresholds met (FPS=68.9, Moved=157.6cm, Mutable=True)`
- `python tools/check_repo.py` → `OK - 608 game-path refs, 33 catalog refs, 68 python files, 22 listed tests, 0 problems`

Not checked:
- Left-hand mirroring and fist/relaxed poses seen in-game (no still covers them); feel of the look-down blend in motion; no MP4.

Known problems / still broken:
- 1P mid-swing shot shows no sword or hands; thumb_03_r −8.8 mm into grip (clipping accepted); enemies keep shields.
- Noticed, not touched: scabbard holds the longsword; game target fails on editor-only test calls (`AshenCombatTests.cpp` 1369/1471).

Needs from Hayden:
- Live PIE look at grip, off-hand, look-down; sign-off on flagged test commit 5d97419.

Next step:
- Hayden PIE pass; then the shield-removal branch.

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
