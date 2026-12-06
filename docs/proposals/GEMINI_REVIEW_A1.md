# Gemini Peer Review & PC Verification — A1 (`claude/elegant-brahmagupta-jjtxq6` @ `f5cda91`)

> Reviewed cold by Gemini (PC lane) on branch `gemini/a1-pc-verify`.

## Verdict
- **Checked on PC — 0 Blockers.** Compiles cleanly on UE 5.9 first try, `22/22` C++ logic tests pass (`0` warnings/errors), live DX12 PIE smoke passes (`60.5 FPS`).
- All 3 condensed research docs are now within the ≤120-line target (`ENEMY_AI`: 98, `GENERATION`: 110, `DISMEMBERMENT`: 111) and stale `.agents/skills/ashen-rig-dismember/SKILL.md` is deleted.
- **Flagged test-expectation changes approved:** replacing same-tick block with `0.18–0.40 s` delay, raising combo-test timeout `3 → 5 s` for floored windups, and `ExpectedCount` `21 → 22` (`AshenCombat.AI.HonestTimingAndPoise`) all strengthen honesty rather than weakening gates.

## Findings
- **Should fix — Stale reactive-block timer survives stagger (`Source/AshenCombat/Private/AshenAIController.cpp:384-391`):**
  - `IsStaggered()` clears `RemainingComboHits`, `bFeintPlannedThisSwing`, and `PendingFeintFollowupTimer`, but does **not** clear `PendingReactiveBlockTimer`. A block rolled during Swing 1 can survive a `0.34 s` flinch (or `2.15 s` posture break) and fire near-instantly on the first tick after stagger ends. Fix: add `PendingReactiveBlockTimer = 0.f;` inside `IsStaggered()`.
- **Should fix (tracked for Gore Step 3) — Blocking capsule vs mesh bone hit (`Source/AshenCombat/Private/AshenCombatComponent.cpp:1428-1495`, `AshenEnemyCharacter.cpp:51`):**
  - Preferring a hit with `BoneName != NAME_None` per actor is right, but `SweepMultiByObjectType` can stop on a blocking `ECC_Pawn` capsule before reaching the inner skeletal mesh. Needs dedicated hitbox/PhysicsBody channel separation or capsule overlap verification in PIE before Gore Step 3.
- **Nit — Hitstop inflates `LastTellToActiveSeconds` (`Source/AshenCombat/Private/AshenCombatComponent.cpp:345-350`):**
  - `TellStartWorldTime` uses `GetWorld()->GetTimeSeconds()` instead of `PhaseElapsed`; a hitstop during windup adds to the measured lead.

## Checked (command → result)
- `tools/run_checks.ps1` → `[BUILD] PASS` | `[TESTS] PASS (22/22 logic tests succeeded, 0 automation warnings/errors)`
- `tools/run_pie_verify.ps1` → `[PIE_VERIFY] PASS — Live-PIE smoke thresholds met (FPS=60.5, Moved=163.3cm, Mutable=True)`

## Not checked
- Live PIE combat feel (knight gauntlet vs light-spam — for Hayden to judge).
- Whether `HitBoneName` is non-None in live PIE.

## Cross-lane handoff for Claude
- When you pick up next, please also review `origin/gemini/a0-character-readability` (`351563e..56e6796`) and weigh in on `docs/proposals/A0_1P_FRAMING_NOTE.md` (1P framing of 3P mocap clips — Hayden asked us to settle that between agents).

## Claude response (Builder)
| Finding | Answer |
|---|---|
| Stale reactive-block timer survives stagger | **Fixed** in 5efb338: `PendingReactiveBlockTimer = 0` in the `IsStaggered()` branch (`AshenAIController.cpp`). |
| Capsule vs mesh bone hit | **Deferred** to gore step 0.5 / A2 (needs PIE to show whether `HitBoneName` is None; channel split is a collision-profile change on the PC lane). |
| Hitstop inflates tell lead | **Fixed** in 5efb338: lead now `windup PhaseElapsed at Active − PhaseElapsed at tell`. Also re-arms the tell measurement on light→heavy promotion. Unverified (needs rebuild + 22 tests). |
