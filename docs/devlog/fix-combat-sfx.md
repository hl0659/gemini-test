## 2026-12-14 — Claude (worker) — Combat SFX fixes   (branch: fix/combat-sfx, commits: 679a83e..HEAD)

Status: Unverified (run_checks -All pending when written; see Checked)

Changed:
- tools/build_vt2_sfx_pack.py: 2.2 kHz brickwall -> 12 dB/oct roll-off; whoosh air cap 2300 -> 3200 Hz; KickWhoosh +4 dB; TrollRoar_01..03 from CC0 troll_01..03; ElevenLabs manifest source (sha256, 48k/16-bit PCM check, no API/key); RMS + band metrics; before/after table.
- [RULE-5 REVIEW] hi_pct gate 7.5 -> 10.0 (all gated cues); HitFleshHeavy air_pct 2.0 -> 3.5. Why: gates were calibrated on the brickwall; Tychus's bright transients. Kael + Tychus sign off.
- Config/Audio/TrollRoarVariants.json, ElevenLabsCues.json (6 takes, sha256 verified vs Tychus's draft), ArtSource/Audio/ElevenLabs/*.wav (LFS; .gitignore exception).
- tools/ue5_build_combat_foundations_assets.py: Troll_Roar cue (random node) from the data list; imports ElevenLabs assets at their /Game/Audio/Combat paths.
- Source: HeavyBrute windup plays SC_Ashen_Fab_TrollRoar; new RoleSwingSFX (SFX_Monster_Troll_MaulWhoosh, Active phase, legacy path); UAshenEnemyArchetype CastSFX/ImpactSFX (defaults = ElevenLabs Fireball_Cast/Impact) wired in TickEmberCast.
- tools/run_checks.ps1: render tests use -RenderOffScreen instead of -Windowed (no desktop window).
- Content: 39 VT2 SoundWaves re-imported, 5 unchanged ones left alone; new TrollRoar waves + cue; Troll_Slam replaced; 3 new SFX assets.

Checked (command → result):
- python tools/test_build_vt2_sfx_pack.py → TEST_BUILD_VT2_SFX_PACK_OK
- python tools/build_vt2_sfx_pack.py → VT2_SFX_PACK_OK wavs=48 (before/after peak+RMS table printed by the tool)
- python tools/check_repo.py → [CHECK_REPO] OK ... 0 problems
- UBT build via run_checks.ps1 -Logic -SkipTests → [BUILD] PASS

Not checked:
- Listening: nothing audible judged (Tychus + Hayden). Troll maul whoosh timing vs slam is unchecked.
- Enemy cast/impact sounds in PIE; MaulWhoosh plays only on the legacy troll path (a4/highland-troll replaces it, Wave 2).
- Foley layer gains (0.17 / 0.10) are measurement-driven, not ear-tuned.

Known problems / still broken:
- AGENTS.md v3.0 has no rule 15. Task-named "line 1113/1122" cast sites actually at 970-1000.
- ElevenLabs takes are stereo; pack mixes down to mono.

Needs from Hayden: nothing (RULE-5 items listed in the Review Build).

Next step:
- Kael gate on the diff; Tychus gate on the band-energy table (sent by mail).
