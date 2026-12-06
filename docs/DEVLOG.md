# Ashen Spire — Development Log (Active Window)

> Keeps the **most recent 2–3 sessions** only (~4–8 KB cap). Older entries live in `docs/DEVLOG_ARCHIVE.md`.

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

## 2026-12-06 — Claude — A0 finger contact solve (squeeze the grip)   (branch: claude/elegant-brahmagupta-jjtxq6, merges gemini/a0-1p-framing @ da58083)

Status: Unverified

Hayden PIE (after Gemini's thumb/framing work): framing and thumb now OK; **only issue: fingers aren't squeezing the weapon.**

Changed:
- `AshenAnimInstance.cpp/.h`: SwordGrip/ShieldGrip index–pinky curls are solved per frame. Each joint is scanned from the authored curl
  −15° to +50° in 2.5° steps, proximal to distal, and keeps the first angle where the finger capsule touches the grip cylinder.
  Grip comes from `weapon_r_socket` / `shield_hand_l_socket`. Thumb uses the profile. A missing socket gives a warning and the fixed profile.
- `AshenWorldTests.cpp` (A0GripAndReadability): asserts runtime grip shapes == `socket_contract.json` and both contacts resolve;
  `max_grip_mm` / `max_shield_mm` now exclude the thumb so they mean "wrapping finger floats off the grip". **Measurement change, flagged.**

Checked (command → result):
- `python3 tools/check_repo.py` → `[CHECK_REPO] OK - … 22 listed tests, 0 problems`

Not checked:
- Compiles, tests, how it looks: needs a PC build. No gate on `max_grip_mm` yet (INFRA #3 proposed ≤ 4.5 mm; set it from the first real numbers).

Needs from Hayden:
- One PIE look at the right hand (idle + a swing) once Gemini has built it.

Next step:
- Gemini: build, run A0GripAndReadability, and report per-clip `min_grip_mm` / `max_grip_mm` before and after, plus a well-lit close-up of the right hand.
  If fingers clip into the hilt (`min_grip_mm` worse than −3.4), loosen `TightenDeg` or report it. Don't tune past 2 attempts.

---

## 2026-12-05 — Claude — A0 1P sword framing vs VT2, attempts 2–3   (branch: claude/elegant-brahmagupta-jjtxq6, commits: 55a60b2..HEAD)

Status: Checked (metrics only; visual not Hayden-approved)

Changed:
- `WeaponDataAsset.h` `FAshen1PGuardPose`: back of fist to camera, blade upright at the right. Attempt 3 (Hayden-approved extra round):
  `RightBladeUpCam (-0.05,0.20,0.98)`, `RightBladeEdgeCam (0.45,0.88,-0.16)`, `RightHandIdleTargetCm (34,24,-15)`, elbow pole (5,22,-60).
  Attempt 1 (`2fcb1c2`, from my note) was edge-on and leaned across the view; correction in `CLAUDE_NOTE_1P_GRIP_PRESENTATION.md`.

Checked (command → result):
- `tools/run_checks.ps1 -SkipTests` → `[BUILD] PASS` / `Result: Succeeded`
- `UnrealEditor-Cmd … Automation RunTests AshenPIE.A0GripAndReadability` (1920x1080) → `Result={Fail}` (self-test, below); 8/8 shots.
- `[A0_1P_FRAME]` palm_facing_cam: Idle_Low `-0.29`, Idle_Mid `-0.33` (attempt 2: -0.44; attempt 1: +0.35); Block `-0.02`.
- `[A0_GRIP]` all clips → `min_grip_mm=-2.1 max_grip_mm=14.4 min_shield_mm=-0.8`.

Not checked:
- Hayden PIE look; 5–8 s MP4; full `run_checks.ps1` logic suite.

Known problems / still broken:
- Self-test fails: `1cm shield shift crosses 0mm (-0.8mm -> -5.5mm)` needs baseline >= 0; the ShieldGrip contact solve (`7d8fac3`)
  leaves -0.8 mm. Same failure in Gemini's 04:30 run before these attempts. Not touched (would weaken my own check).
- Vs VT2: our sword reads smaller/further away and thinner; blade exits the top-right corner, VT2 exits the right edge lower.
  Block pose not retuned (still leans inward). Tuning cap reached: no more number rounds.

Needs from Hayden:
- PIE look at idle. If still not VT2: authored 1P idle pose (Hayden in Control Rig; Claude preps the scene), or approve a tool.
- Shield self-test: loosen the shield squeeze, or approve a change to the check.

Next step:
- Per Hayden's call above.
