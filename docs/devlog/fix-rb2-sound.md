## 2026-12-15 â€” Builder (Claude, Kael item 53) â€” RB2 combat sound bugs   (branch: fix/rb2-sound, commits: b6fde58..HEAD)

Status: Checked (code, probe). Every sound is Unverified by ear: Tychus co-gates by ear, then Hayden in live PIE.

Changed:
- Merge: origin/fix/vfx-blockers (fix/combat-sfx + VT2 pack) into origin/fix/rb2-goblins-move, no text conflicts. Two merge interactions fixed: ffmpeg spawn in build_vt2_sfx_pack.py now hidden (check_repo hidden-launch), and AshenEnemyVisualsComponent.cpp include order (own header first; the game-target build failed packaging). fix/goblin-locomotion-grounding not merged: footsteps use a stride timer, not its sync markers.
- 5a armor vs flesh: `UAshenEnemyArchetype::bMetalBodyArmor` / `bMetalHelm` (default false) replace `bHasMetalArmor = bShowHelm`. **Rule:** a hit sounds metal only where real metal is worn. The rival wears the shared gambeson (cloth) and no shared metal helm or chest exists, so all rival hits are flesh; heavy and posture-break go to HitFleshHeavy. A future metal chest or helm sets the flag in data.
- 5b: the player Fireball skill's SFX_Cast/SFX_Impact use SFX_Ashen_Fireball_Cast/Impact (same assets as the archetype defaults).
- 5c player: armored stone steps (walk/run set by speed, pitch 0.97-1.04, no pitch-down). Armor foley Move plays on move start/stop (from move input), and Heavy on landing and dodge. Steps fire at the existing 1P stride-bob foot-strike trough. MS_Ashen_FootstepStone slot removed (asset kept; a test checks it exists). Player sounds play at the capsule, inside SA_Combat_3D's 80 cm non-spatialized radius and its 160 cm full-volume radius. That attenuation has no low-pass, so it is not the muffling.
- 5d goblins: new UAshenEnemyAudioComponent reads `FAshenCreatureSoundSet` from `UAshenEnemyVisualProfile::CreatureSounds` (both goblin VPs, set in AshenEnemyAIBuilder):
  - Attack at Active, Windup at Windup.
  - Hurt: 0.9 s per goblin plus a 0.25 s pack gap.
  - Death: on a lethal hit.
  - Chatter: every 3.5-7 s while moving out of an attack, with a 1.6 s pack gap.
  - Steps: one per 65 cm on the ground.
  - Lists pick at random with no immediate repeat; one voice per goblin (transient concurrency, newest wins).
  - Hurt, death and chatter are server-decided and sent by multicast. AshenEnemyCharacter change: +1 component only.
- Audio: 32 Tychus takes, sha256 verified, in ArtSource/Audio/ElevenLabs (LFS) and ElevenLabsCues.json. Targets remapped to flat /Game/Audio/Combat/SFX_*; `draft_target` keeps his path. They are imported via build_vt2_sfx_pack.py + ue5_build_combat_foundations_assets.py. StepStone onset trim is 8 % (data): Run_02 had a 66 ms pre-scuff. Byte-only resaves of about 100 unchanged assets were reverted.
- Probe: `min_sound_events` counts `Creature.*` events only, and >0 also needs â‰¥1 vocal and â‰¥1 step. goblin_pack = 20; duel stays 0 (the rival has no creature sound set). JSON lists events by name. Capture runs:
  - `-ReviewAudio` records the master submix on the offline `-DeterministicAudio` device, so nothing reaches the speakers.
  - `-ReviewDemo=move|fireball|heavy` drives scripted input through the bound handlers.
  - review_probe_check `-RecordAudio/-Demo`.
- Arena (Tychus): unlit sky dome, horizon #6E747D to overhead #8F96A0 (NoCollision, builder fails otherwise). Floor 0.18 / rough 0.80, 1 m lines plus 25 cm ticks. Walls #585E66.

Checked (command â†’ result):
- Probe FAIL before (new probe code, goblin VPs without sound data, uncooked -game): `goblin_pack pass=0 ... sounds=0/20 vocals=0 steps=0 all_sounds=38` (the old all-sounds count would have passed).
- Probe PASS after (packaged, Saved\PackageTest): `review_probe_check` â†’ `PASS - 5 station(s)`; `goblin_pack pass=1 ... attacks=14/1 sounds=340/20 vocals=30 steps=310`.
- run_checks -Logic â†’ `[TESTS] PASS (38/38 ...)`. Run 1 failed: the world-outered voice concurrency leaked test worlds (fixed c161b84). run_checks -Render -SkipBuild â†’ `PASS (7/7 ...) FPS=88.6` (run at ea18c2c, before the demo/foley/include commits).
- check_repo OK; test_build_vt2_sfx_pack OK; build_vt2_sfx_pack `wavs=80`; check_lfs_diff `0 problems`; test_review_manifest `36 checks`; package_review_build `PASS` (attempt 1 failed on the include order).
- Captures (Saved/QA/RB2Sound/*_sound.mp4, submix WAV + 10 fps frames). Duel heavy: `SwingHeavy 1, HitFleshHeavy 1, HitArmor 0`. Fireball: `Fireball_Cast 2` (player + shaman), `Fireball_Impact 1`. Move: `Step.Walk 5, Step.Run 5, Foley.Heavy 2`.
- window_watch (scope claude.exe, from the first import onward) â†’ see report.

Not checked:
- Listening: Tychus must judge every cue by ear. Numbers: walk steps are darker than run steps (>2.2 kHz 1-14 % vs 41-88 %), and Goblin_StepStone_02/04 are low-heavy.
- About 30 goblin steps/s for a pack of 8 may be a patter. Not tuned (StrideCm 65 is data).
- Co-op client playback, and deaths that don't come through OnReceivedHit.

Needs from Hayden: nothing now. Later: ear sign-off on the new takes.

Next step:
- Tychus listens to the four MP4s and the band table; Kael reviews the diff.
