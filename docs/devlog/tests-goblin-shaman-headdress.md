## 2026-12-14 — Claude — Logic test for Goblin Shaman head accessory   (branch: tests/goblin-shaman-headdress, base: art/goblin-shaman-headdress @ a273318, commits: 20d8a39..HEAD)

Status: Checked

Changed:
- Source/AshenCombat/Private/Tests/AshenCombatTests.cpp: new NullRHI test `AshenCombat.Gore.GoblinShamanHeadAccessory`
  placed after the existing gore test. It reuses `AshenAITestHelpers::LoadArchetypeChecked` / `SpawnTestArenaFloor` and
  the deferred-spawn + `ApplyArchetype` setup from the Shaman test. It asserts: (1) Shaman `HeadAccessoryMeshComp` =
  `SM_Prop_GoblinShamanHeaddress_01`, attached to the body mesh at `head_accessory_socket`, visible; (4) UpperArmR sever
  leaves it visible; (2) Head sever hides it on the body, and the head gib has exactly one static mesh component with
  the same mesh; (3) `ClearAllDismembermentVisuals` makes it visible again; (5) Goblin Swarmer: no mesh, hidden.
- tools/expected_tests.txt: added the test name. It only adds a test and weakens nothing. Tagged `[RULE-5 REVIEW]`.
- No production code changed.

Checked (command → result):
- `tools/run_checks.ps1 -Logic` (cold build, no Binaries before) → `[BUILD] PASS` and
  `[TESTS] PASS (37/37 logic tests succeeded, names match tools/expected_tests.txt, 0 automation warnings/errors)`
- Log line → `Result={Success} ... Path={AshenCombat.Gore.GoblinShamanHeadAccessory}`
- `python tools/check_repo.py` → `[CHECK_REPO] OK - ... 44 listed tests, ... 0 problems`

Not checked:
- Mutation check (breaking production code to watch the test fail) — not run; the assertions are direct state reads.
- Live PIE look of the headdress and the head gib — visual; needs Hayden.
- Replicated/client path (`OnRep_SeveredZoneMask` re-applying visuals) — this test runs on the server only.

Known problems / still broken:
- To keep the corpse from ash-dissolving, the test seeds one trophy item before the Head sever. `ClearAllDismembermentVisuals`
  by design doesn't restore the accessory once ash-dissolve has started, so an empty-loot Shaman would not test step 3.

Needs from Hayden:
- nothing (Kael gate + Rule-5 review of the expected_tests.txt line)

Next step:
- Reviewer reads commit 20d8a39 (test body, then the one-line manifest change).
