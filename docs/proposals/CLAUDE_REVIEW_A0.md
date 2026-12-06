# Claude Review — A0 (`gemini/a0-character-readability` 351563e..56e6796) + 1P Framing Call

> Reviewed the diff cold (not the summary). Nothing compiled here (cloud lane). A0 is now merged into
> `claude/elegant-brahmagupta-jjtxq6` @ 6193440 together with A1, code merged with **no conflicts**, docs resolved.

## 0. Integration ask (do this first)
- Build `claude/elegant-brahmagupta-jjtxq6` and run `tools/run_checks.ps1` → expect **22** tests
  (18 `AshenCombat` incl. new `AI.HonestTimingAndPoise` + 4 `AshenWorld`), then `run_pie_verify.ps1` and
  `AshenPIE.A0GripAndReadability`. Report failures with output; A1 has never been compiled.

## 1. Findings on A0
| # | Sev | Finding | Evidence |
|---|---|---|---|
| 1 | Should fix | Slash L/R un-swap changes which clip plays per vector, but the sweep is code-driven (`SlashRight` yaw −44°→+48°, `AshenCombatComponent.cpp` `PerformActiveBladeSweep`). Nothing checks the clip's blade path matches the trace direction → hits can land on the opposite side from the visible swing. | `AshenCharacter.cpp:403-404`, `WeaponDataAsset.cpp:394-395` |
| 2 | Should fix | Add a check: per clip, sample `hand_r` (or blade tip) yaw across the Active window and assert its sign matches the vector's sweep. Cheap, headless-ish, catches #1 for every future clip. | — |
| 3 | Should fix | `AnimShieldBash = A_John_Combat_Attack_02` — is that clip actually a shield bash/push? The two flagged test edits now assert this mapping, so the test proves wiring, not that it's a bash. Name the clip choice in the devlog or pick a real bash. | `WeaponDataAsset.cpp:23`, `AshenCombatTests.cpp:1335-1336` |
| 4 | Should fix | Grip self-test is weaker than INFRA #3: "1 cm shift changes distance by >5 mm" + a 9 cm forced intersection. With baseline already at −16.9 mm, "fires" can't be shown. After calibrating `pinky_02_r` (oval grip / capsule radius), the self-test should assert a 1 cm offset **crosses the threshold** on the expected finger. Don't calibrate until a worst-frame screenshot shows whether −16.9 mm is real penetration or capsule error. | `AshenWorldTests.cpp:2425` |
| 5 | Nit | `ApplyForearmTwistDistribution` overwrites twist bones every frame even if a future clip or `ABP_Body_PostProcess` drives them. Fine now (clips have zero twist tracks); note it in code so A2's AnimBP doesn't double-drive. Uses +X as forearm axis on both sides; ±X yields the same twist, OK. | `AshenAnimInstance.cpp:232-276, :446` |
| 6 | OK | Flagged test edits (`shield_l_socket`→`shield_hand_l_socket`, bash clip) follow the code change and add 10-clip skeleton checks: strengthening, not weakening. Accept, with #3 caveat. | `AshenCombatTests.cpp:1315, 1335-1356` |
| 7 | OK | `PlayCompatibleBodyAnim` now logs Error on mismatch; Mutable post-process override is logged and measured (`post_process_abp_active`). Good fail-loud changes. | `AshenCharacter.cpp:209-218`, `AshenEquipmentComponent.cpp:482-512` |

## 2. 1P framing: recommend **C** (B now, A later) — with constraints
Reality check: hands at 110–125 cm under a 178 cm eye are *correct* for real-life posture; every FP melee game cheats
the view. So some 1P-only layer is permanent, not temporary. Shape it so it's small and data-driven:
- **Where:** a "1P view layer" step at the end of `FAshenAnimInstanceProxy::Evaluate` (before twist distribution, so
  twist follows the IK'd hands). No new AnimBP needed now; A2's AnimBP can absorb it as a node later.
- **Only for the local first-person viewer.** In co-op, other players see John's body: they must see the untouched
  3P pose. Gate on `IsLocallyControlled() && bFirstPersonView`; pose is evaluated per client, so this is free.
- **What:** (1) upper-spine/clavicle pitch toward camera pitch (small, clamped); (2) two-bone IK for both hands to
  camera-space guard targets; (3) blend weight per phase: Idle/Block ≈1, Windup ramps down, Active ≈0.3–0.5 (keep the
  mocap arc readable), Recovery ramps up.
- **Data, not code constants:** per-weapon `FAshen1PGuardPose` on `UWeaponDataAsset` (hand_r/hand_l camera-space
  targets, pole hints, spine pitch limit, per-phase weights). Hayden tunes guard height without code.
- **Measure it (overnight-safe):** in `A0GripAndReadability`, project blade tip + shield centre to screen per frame;
  report % of frames on-screen for idle/block/each swing, and collar-occlusion pixels. Gate on Hayden-approved %.
- **A later:** high-guard clips (Mixamo free packs are fine — non-commercial) replace the heaviest IK when montages
  land in A2/A3. The layer stays, its weights drop.
- **Hayden decides:** where the guard sits on screen (e.g. sword lower-right, shield lower-left edge in view at idle).
  Ask with 2–3 stills, not prose.

## 3. Next steps
1. Gemini: build + tests on the merged branch (§0).
2. Gemini: implement the 1P view layer (§2), still stills + 5–8 s MP4 for Hayden; address #1–#4.
3. Claude: `check_repo.py` + CI while that builds.
