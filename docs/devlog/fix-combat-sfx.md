## 2026-12-14 — Claude (worker) — Combat SFX fixes (WIP)   (branch: fix/combat-sfx, commits: 679a83e..)

Status: Unverified (work in progress, paused for Orca restart)

Changed:
- tools/build_vt2_sfx_pack.py: added per-WAV `rms_dbfs` and `above_2k2_pct` to sfx_pack_metrics.json (measurement only, no DSP change yet).

Checked (command → result):
- python tools/build_vt2_sfx_pack.py → VT2_SFX_PACK_OK wavs=41 (baseline; saved to Saved/QA/VT2/metrics_before.json, git-ignored)
- Baseline confirms the band limit: above_2k2_pct is 0.04–1.2 for swings, hits, whooshes (SwingLight_01 0.744, KickWhoosh_01 0.1).

Not checked:
- Everything below. No DSP edit, no UE import, no run_checks yet.

Known problems / still broken:
- AGENTS.md v3.0 has no rule 15 (rules stop at 14); asked-for rule 15 not applied.
- GroundSlamShockwave exists only on a4/highland-troll and dev, not main (matters for branch 2).

Agreed with Tychus (bot:Tychus): KickWhoosh +4 dB; Config/Audio/TrollRoarVariants.json; cue SC_Ashen_Fab_TrollRoar; CastSFX/ImpactSFX on UAshenEnemyArchetype; he wants a Troll maul whoosh slot or the existing path.

Needs from Hayden: nothing

Next step:
- Replace fft_bandpass hard high edge with a 6 dB/oct roll-off and lift the 2.3 kHz whoosh cap; +4 dB KickWhoosh; TrollRoar_01..03 from troll_01..03 (ffmpeg decode); JSON variants list; cue in ue5_build_combat_foundations_assets.py; archetype SFX slots in AshenEnemyCharacter.cpp; run commandlet and run_checks -All.
