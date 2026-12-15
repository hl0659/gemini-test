## 2026-12-15 — Gemini (Builder) — Wave 1 #7 (Item 38): Notch B Combat VFX Assets   (branch: art/wave1-notch-b-vfx, commits: ce634c3..HEAD)

Status: Checked (visual sign-off requires Tychus gate + Hayden live PIE)

Changed:
- `tools/ue5_build_wave1_vfx.py`: $0 deterministic procedural texture generator (`numpy`+`PIL`) + UE 5.9 material/decal/Niagara builder (`ToolsetRegistry` `NiagaraToolsets.NiagaraToolset_System`); zero C++, `.umap`, `M_AshenMaster`, or `M_AshenCharacter` edits.
- Niagara systems (`/Game/Art/VFX/Niagara/`, 3 CPU emitters each, 1:1 with `UAshenProjectileVfxSettings` & GroundSlam hooks):
  - `/Game/Art/VFX/Niagara/NS_Ashen_Fireball_Trail` (warm 2200–2800K Mantaflow flame + charcoal soot plume + orange-gold embers)
  - `/Game/Art/VFX/Niagara/NS_Ashen_Fireball_Impact` (concussive fireburst + billowing soot + scatter embers, ~0.8–1.2s)
  - `/Game/Art/VFX/Niagara/NS_Ashen_Cinderball_Trail` (tighter smoked ember-crimson + dirty ash-soot + jagged cinder flecks, zero magenta)
  - `/Game/Art/VFX/Niagara/NS_Ashen_Cinderball_Impact` (crimson-ember cinder burst + dense ash puff + flying cinders)
  - `/Game/Art/VFX/Niagara/NS_Ashen_Shaman_Cast` (smoked ember-amber/crimson ritual flame + soot wisps + crackling cinders; read-only inspection of `Content/Art/VFX/`, `AshenEnemyVisualsComponent.cpp`, `AshenEnemyAIBuilder.cpp`, and `AshenEnemyCharacter.cpp` confirmed no Shaman Cast Niagara asset existed on `main` — only `PyroCastLight`, which `fix/vfx-blockers` clamps/desaturates)
  - `/Game/Art/VFX/Niagara/NS_Ashen_GroundSlam_Impact` (dark-slate rock chunks with gravity & collision bounce + low-hugging damp-stone dust + radial splinter ring; note: `/Game/Art/VFX/NS_Ashen_GroundSlam_Shockwave` exists only on `a4/highland-troll`, not on `main`)
- Deferred Decal & Sprite materials (`/Game/Art/VFX/Materials/`): `M_Decal_Scorch_Mark`, `M_Decal_GroundSlam_Crack`, `M_AshenVFX_NotchB_Flame` (reuses 4K 8x8 `/Game/Art/Textures/VFX/T_Ashen_VFX_TorchFire_4K_8x8`), `M_AshenVFX_NotchB_SootSmoke`, `M_AshenVFX_RockChunk` (`BLEND_Masked` DefaultLit), `M_AshenVFX_CinderFleck`.
- Procedural textures (`/Game/Art/VFX/Textures/`, LFS-tracked): `T_AshenVFX_Scorch_{BC_A,Ember_R}`, `T_AshenVFX_Crack_{BC_A,N,R}`, `T_AshenVFX_RockChunk_4x4`, `T_AshenVFX_DustBillow_4x4`, `T_AshenVFX_CinderFleck_4x4`.

Checked (command → result):
- `UnrealEditor-Cmd.exe AshenSpire.uproject -ExecutePythonScript=tools/ue5_build_wave1_vfx.py -RenderOffscreen -Unattended -NoSplash -NoSound` → `WAVE1_VFX_BUILD_OK textures=8 decals=2 sprite_mats=4 niagara=6` (0 shader compile errors, 0 reload ensures).
- Offscreen dual-lighting 14-panel DX12 QA sheet (`vfx_notch_b_qa_sheet.png`, Dark Crypt Mood B + Neutral Studio 5500K) → `WAVE1_VFX_QA_CAPTURE_OK panels=14`, `blowout=0.00%` and `magenta=0.000%` on all 14 panels.
- `python tools/check_repo.py` → `[CHECK_REPO] OK - 877 game-path refs, 34 catalog refs, 109 python files, 43 listed tests, 114 doc links, 184 codebase-map refs, 0 problems`.
- `python tools/check_lfs_diff.py --base origin/main --head HEAD` → `[CHECK_LFS_DIFF] OK - 20 valid pointer(s), 0 problems`.
- `.\tools\run_checks.ps1 -Logic -SkipBuild` → `[TESTS] PASS (36/36 logic tests succeeded, names match tools/expected_tests.txt, 0 automation warnings/errors)`.
- Offscreen `AshenPIE` (`-RenderOffscreen -ResX=960 -ResY=540 -NoTextureStreaming -NoSplash -Unattended -NoSound`, graded by `tools/CheckVerify.ps1`) → `PIE_TELEMETRY FPS=81.4 Moved=141.6cm Mutable=True`, `[TESTS][RENDER][OFFSCREEN] PASS (7/7 render tests succeeded, names match tools/expected_render_tests.txt, 0 automation warnings/errors)`.

Not checked:
- Live combat PIE with `fix/vfx-blockers` C++ hooks (`UAshenProjectileVfxSettings` wiring + GroundSlam trigger timing live on `fix/vfx-blockers` / `a4/highland-troll`, not on this branch).
- Tychus art-director gate and Hayden live PIE visual sign-off.

Known problems / still broken:
- `NS_Ashen_Shaman_Cast` and `NS_Ashen_GroundSlam_Impact` + decals are unreferenced on `main` until wired alongside `fix/vfx-blockers` (`Config/DefaultGame.ini` `UAshenProjectileVfxSettings` slots) and `a4/highland-troll`.

Needs from Hayden:
- Live PIE visual sign-off once integrated with `fix/vfx-blockers` in a Review Build (after Tychus gate).

Next step:
- Tychus reviews `vfx_notch_b_qa_sheet.png` and `art/wave1-notch-b-vfx`; Kael points `UAshenProjectileVfxSettings` / GroundSlam / ShamanCast hooks at the exact `/Game/Art/VFX/...` paths above.
