## 2026-12-15 — Claude (Builder) — Player fireball: the real look (WIP, stopped for the day)   (branch: fix/fireball-look, commits: cbdd514..HEAD)

Status: Unverified (look). Code Checked by the logic suite; no package, clips or probes yet.

Changed:
- cbdd514 merge art/wave1-notch-b-vfx @ fb44162 (--no-ff): no conflicts.
- cc69fcf S1-S3: generators split to tools/pipeline/gen_wave1_vfx_textures.py; noise in tools/lib/proc_noise.py (also used by
  gen_fire_noise_textures.py); textures imported via ue5_gym_common.import_texture_2d (new address= option).
- 0d61696 tools/ue5_build_wave1_vfx.py: trail (inherit 0.50-0.55, life 0.25-0.35, 20 cm HotRibbon ~0.7 m, gold head 30-36 cm
  quads), impact (0.06 s CoreFlash, billows, 22 colliding embers, smoke 1.2-1.8 s), new NS_Ashen_Fireball_CastFlash, scorch
  material (SpawnTime/EmberFadeSeconds cooling, roughness 0.94-0.98, specular 0.05). Rebuilt Fireball assets; NS_TEMP deleted.
- e358f98 UAshenProjectileVfxSettings: FAshenProjectileLightPhase cast/travel/impact (candela, SourceRadius 25), scorch size/
  hold 17.5 s/fade 5 s/ember 2.5 s; ini on NS_Ashen_* + M_Decal_Scorch_Mark, bUseCoreSphere=False, cap 300 cd.
  AAshenFireballProjectile: one light runs the phases; scorch on the floor under the blast. UAshenGA_Fireball spawns the
  cast flash 0.12 s before release on the 1P camera. AAshenCharacter: greybox gather sphere + 2nd light deleted (hotspot).
- ceb8a54 new test AshenCombat.VFX.FireballLightPhasesAndNotchBWiring (+ expected_tests.txt, an addition).

Checked (command -> result):
- cmp of all 11 generated PNGs before/after S1-S3 -> 11 SAME; re-imported texture uassets: source FileMD5 identical for all 8
  (only import path/timestamp differ), so those re-saves were reverted.
- UnrealEditor-Cmd -ExecutePythonScript=tools/ue5_build_wave1_vfx.py -> WAVE1_VFX_BUILD_OK textures=8 decals=2 sprite_mats=5 niagara=7
- run_checks.ps1 -Logic -SkipBuild (at 0d61696 code) -> [TESTS] PASS (40/40 logic tests succeeded, names match tools/expected_tests.txt, 0 automation warnings/errors)
- check_repo.py -> OK, 0 problems; check_lfs_diff.py --base origin/review/rb4 -> OK, 21 valid pointers, 0 problems
- Uncooked dev run (UnrealEditor.exe -game, not evidence for a Review Build): review_probe_check -Stations 3 -Demo fireball
  -FramesSec 26 -RecordAudio -> PASS station 3; `demo: fireball cast=1 at AshenEnemyCharacter_1 (788 cm)`; 781 frames,
  no Error: lines. Frames in Saved/Temp/fbl/dev_s3 (local, not looked at yet).
- window_watch (scope claude.exe, from the dev run on) -> WINDOW_WATCH new_visible=0 other_visible=3

Not checked:
- Any look in motion: no package, no 1P mp4s, no scorch stills, mini dungeon not run, no CI run; dev frames not viewed.
- Test edit after the logic run (NS_TEMP path built from parts for check_repo) is not compiled/re-run.
- Editor build and builder runs happened before window_watch was started.

Known problems / still broken:
- Cast-flash size, trail length, impact size and white-out are unmeasured. Shaman PyroCastLight has no SourceRadius (not touched).

Next step:
- Rebuild, re-run -Logic, package to E:\AshenReview\fireball-look\Current, station 3 + mini dungeon mp4s, scorch stills, probes.
