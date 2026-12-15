## 2026-12-14 — Claude (worker) — VFX blockers   (branch: fix/vfx-blockers, stacked on fix/combat-sfx)

Status: Checked (awaiting Kael code gate + Tychus visual gate; nothing visual judged)

Changed:
- Source/AshenCombat/Public|Private/AshenProjectileVfxSettings.*: new UDeveloperSettings; Fireball and Cinderball entries (TrailNiagara, ImpactNiagara, ImpactDecal, bUseCoreSphere, CoreScale, light cd/colour/radius), MaxProjectileLightCd 2500, ShamanCastMaxIntensityCd 200, desaturated ShamanCastColor / ShamanRallyColor. Stored in Config/DefaultGame.ini.
- AshenFireballProjectile.*: reads the entry per EAshenProjectileType; trail system attached in flight, impact system + optional decal on detonation; lights 14,000/48,000 cd -> 1800/2400 (Cinderball 1500/2000), hard-clamped. Sphere stays only while bUseCoreSphere.
- AshenEnemyCharacter.cpp / AshenEnemyVisualsComponent.cpp: PyroCastLight intensity clamped to 200 cd (was up to 230), colours from settings (neon violet 0.70/0.34/1.0 -> muted ember-crimson; orange -> smoked amber); enemy bolts use Cinderball.
- tools/ue5_build_combat_foundations_assets.py: builds placeholder Content/Art/VFX/Niagara/NS_TEMP_Projectile_Trail / _Impact (duplicates of existing embers/sparks systems).
- AshenCombat.Build.cs: DeveloperSettings module. docs/CODEBASE_MAP.md updated.

Checked (command → result):
- run_checks.ps1 -Logic -SkipTests → [BUILD] PASS
- run_checks.ps1 -All -SkipBuild -RenderTimeoutSeconds 900 → [TESTS] PASS (36/36 logic tests succeeded, names match tools/expected_tests.txt, 0 automation warnings/errors); [TESTS][RENDER] PASS (7/7 render tests succeeded, names match tools/expected_render_tests.txt, 0 automation warnings/errors); PIE telemetry OK (FPS=81.6)
- python tools/check_repo.py → OK, 0 problems

Not checked:
- Item 1 (troll GroundSlamShockwave timing): SKIPPED on purpose. The symbol exists only on a4/highland-troll and dev, not main; for the Wave 2 troll rework. Drive it from Config/Animation/*_MontageTimings.json impact frame or an anim notify there. The ImpactDecal slot for GroundSlam is also left for that branch.
- No fireball capture exists: the harness has no fireball preset (4 presets, all 1P/ext sword). Shaman stills exist from CombatTestRoomShowcase: Saved/QA/CombatTestRoom/15_TestRoom_GoblinShamanPack.png and 14_TestRoom_MonsterColorWall.png (git-ignored, local). Whether those frames show the cast light is unverified.
- The placeholder Niagara visuals and any light look were never viewed. Light values are numbers only (no lux/photometric check).
- ini struct parsing of Fireball=/Cinderball= verified only by the game loading and tests passing, not by reading the values back.

Known problems / still broken:
- Placeholders are plain duplicates of torch embers / parry sparks; "temporary" is by name only.

Needs from Hayden: nothing.

Next step:
- Tychus repoints the settings entries at NS_Ashen_Fireball_*/Cinderball_* and decals; Wave 2 adds slam timing.
