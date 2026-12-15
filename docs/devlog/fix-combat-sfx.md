## 2026-12-14 — Claude (worker) — Combat SFX fixes   (branch: fix/combat-sfx, commits: 679a83e..HEAD)

Status: Checked (awaiting Kael + Tychus gates)

Changed:
- tools/build_vt2_sfx_pack.py: 2.2 kHz brickwall -> 12 dB/oct roll-off; whoosh air cap 2300 -> 3200 Hz; KickWhoosh +4 dB; TrollRoar_01..03 from CC0 troll_01..03; ElevenLabs manifest source (sha256, 48k/16-bit PCM check, no API/key); RMS + band metrics; before/after table.
- Gate limits now data (SFX_GATE dict near the top, defaults + per-family overrides; Kael S2). [RULE-5 REVIEW] hi_pct gate 7.5 -> 10.0 (all gated cues); HitFleshHeavy air_pct 2.0 -> 3.5. Why: gates were calibrated on the brickwall; Tychus's bright transients. Kael + Tychus sign off.
- Config/Audio/TrollRoarVariants.json, ElevenLabsCues.json (6 takes, sha256 verified vs Tychus's draft), ArtSource/Audio/ElevenLabs/*.wav (LFS; .gitignore exception).
- tools/ue5_build_combat_foundations_assets.py: Troll_Roar cue (random node) from the data list; imports ElevenLabs assets at their /Game/Audio/Combat paths.
- Source: HeavyBrute windup plays SC_Ashen_Fab_TrollRoar; new RoleSwingSFX (SFX_Monster_Troll_MaulWhoosh, Active phase, legacy path); UAshenEnemyArchetype CastSFX/ImpactSFX (defaults = ElevenLabs Fireball_Cast/Impact) wired in TickEmberCast.
- run_checks.ps1 is NOT changed here (reverted per Kael S1): -Render offscreen comes from chore/polite-unreal-jobs.
- Content: 39 VT2 SoundWaves re-imported, 5 unchanged ones left alone; new TrollRoar waves + cue; Troll_Slam replaced; 3 new SFX assets.

Checked (command → result):
- Round 2: python tools/build_vt2_sfx_pack.py → VT2_SFX_PACK_OK wavs=48 with gate limits from SFX_GATE; planted air default 0.1 → gate raised RuntimeError (fails closed). No -Render rerun (Python-only change).
- python tools/test_build_vt2_sfx_pack.py → TEST_BUILD_VT2_SFX_PACK_OK
- python tools/build_vt2_sfx_pack.py → VT2_SFX_PACK_OK wavs=48 (before/after peak+RMS table printed by the tool)
- python tools/check_repo.py → [CHECK_REPO] OK ... 0 problems
- UBT build via run_checks.ps1 -Logic -SkipTests → [BUILD] PASS
- run_checks.ps1 -All -SkipBuild → [TESTS] PASS (36/36 logic tests succeeded, names match tools/expected_tests.txt, 0 automation warnings/errors); render leg killed at the 300 s default after 7/7 successes (slow offscreen startup)
- run_checks.ps1 -Render -SkipBuild -RenderTimeoutSeconds 900 → [TESTS][RENDER] PASS (7/7 render tests succeeded, names match tools/expected_render_tests.txt, 0 automation warnings/errors); PIE telemetry OK (FPS=87.6)
- GitHub repo-checks on 7f300d1 → success

Post-import band energy (% of energy; peak/RMS dBFS):
| asset | peak | RMS | <120 | 120-2.5k | 2.5-8k | >8k |
|---|---|---|---|---|---|---|
| HitFlesh_01 (+light layer) | -1.62 | -16.47 | 69.99 | 23.64 | 5.38 | 0.99 |
| HitFleshHeavy_01 (+heavy layer) | -1.62 | -17.34 | 77.93 | 15.57 | 5.11 | 1.39 |
| TrollRoar_01 (troll_01) | -5.77 | -17.26 | 0.09 | 99.88 | 0.03 | 0.00 |
| TrollRoar_02 | -1.62 | -13.36 | 0.14 | 98.56 | 1.30 | 0.00 |
| TrollRoar_03 | -1.62 | -12.44 | 0.06 | 99.31 | 0.59 | 0.04 |
| Troll_Slam | -2.38 | -19.24 | 99.56 | 0.44 | 0.00 | 0.00 |
| Troll_MaulWhoosh | -1.62 | -11.84 | 58.16 | 41.60 | 0.24 | 0.00 |
| Fireball_Cast | -1.62 | -14.04 | 76.89 | 15.22 | 5.15 | 2.74 |
| Fireball_Impact | -1.62 | -12.23 | 43.10 | 53.73 | 0.97 | 2.20 |

Not checked:
- Listening: nothing audible judged (Tychus + Hayden). Troll maul whoosh timing vs slam is unchecked.
- Enemy cast/impact sounds in PIE; MaulWhoosh plays only on the legacy troll path (a4/highland-troll replaces it, Wave 2).
- Foley layer gains (0.17 / 0.10) are measurement-driven, not ear-tuned.

Known problems / still broken:
- AGENTS.md v3.0 has no rule 15. Task-named "line 1113/1122" cast sites actually at 970-1000.
- ElevenLabs takes are stereo; pack mixes down to mono.

Tychus sign-off (via John, 2026-12-14): both [RULE-5 REVIEW] limits approved: hi_pct 10.0 and HitFleshHeavy air_pct 3.5.
Tychus co-gate blocker (CC0 troll_01..03 sounded like thin human grunts) resolved: TrollRoar_01..03 are now Tychus's ElevenLabs roars (ArtSource/Audio/ElevenLabs/TrollRoar_0N.wav, LFS, sha256 verified, manifest target troll_roar_variant); Config/Audio/TrollRoarVariants.json no longer has a CC0 source. Peak/RMS dBFS after build: 01 -1.62/-8.50, 02 -1.62/-9.95, 03 -1.62/-9.02. Round 3: build_vt2_sfx_pack OK wavs=48, run_checks -Logic -> [TESTS] PASS (36/36 ...), check_repo OK, check_lfs_diff OK.
Needs from Hayden: nothing (RULE-5 items listed in the Review Build).

Next step:
- Kael gate on the diff; Tychus gate on the band-energy table (sent by mail).
