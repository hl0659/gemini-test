"""Build A16 real UE 5.9 Audio, VFX, BloodDecal, and BladeTrail foundation assets.

Runs inside UnrealEditor-Cmd.exe (-Run=PythonScript -NullRHI -Unattended -NoSplash):
  1. Creates /Game/Audio/Mix/ (SoundClasses, SM_AshenDefault, SA_Combat_3D, SConc_CombatSwing, SConc_CombatImpact).
  2. Builds 14 curated Fab cplomedia SoundCues under /Game/Audio/Combat/Fab/ routed to SC_SFX_Combat.
  3. Creates/saves /Game/Data/Audio/DA_CombatAudioConfig (UAshenCombatAudioConfig) mapping every EAshenCombatSoundEvent.
  4. Builds /Game/Art/VFX/Materials/M_Ashen_BladeTrail (unlit translucent two-sided VertexColor ribbon material).
  5. Verifies migrated /Game/BloodDecals/Materials/{MI_Blood_Splatter,MI_Blood_Trail} load with zero missing dependencies.
"""
from __future__ import annotations

import json
import os
import sys
import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from ashen_paths import repo_path

MIX_PKG = "/Game/Audio/Mix"
FAB_CUE_PKG = "/Game/Audio/Combat/Fab"
VT2_WAV_PKG = "/Game/Audio/Combat/VT2"
AUDIO_DATA_PKG = "/Game/Data/Audio"
TRAIL_MAT_PKG = "/Game/Art/VFX/Materials"
REPORT_PATH = repo_path("Saved", "QA", "Exouch1P", "combat_foundations_assets_report.json")

eal = unreal.EditorAssetLibrary
at = unreal.AssetToolsHelpers.get_asset_tools()
mel = unreal.MaterialEditingLibrary


def _get_or_create_asset(pkg_dir: str, name: str, asset_class, factory):
    eal.make_directory(pkg_dir)
    pkg = f"{pkg_dir}/{name}"
    if eal.does_asset_exist(pkg):
        existing = unreal.load_asset(pkg)
        if existing is not None and isinstance(existing, asset_class):
            return existing
        eal.delete_asset(pkg)
    asset = at.create_asset(name, pkg_dir, asset_class, factory)
    if asset is None:
        raise RuntimeError(f"Failed creating {asset_class.__name__} at {pkg}")
    return asset


def _build_audio_mix_assets():
    sc_master = _get_or_create_asset(MIX_PKG, "SC_Master", unreal.SoundClass, unreal.SoundClassFactory())
    sc_combat = _get_or_create_asset(MIX_PKG, "SC_SFX_Combat", unreal.SoundClass, unreal.SoundClassFactory())
    sc_foley  = _get_or_create_asset(MIX_PKG, "SC_SFX_Foley", unreal.SoundClass, unreal.SoundClassFactory())
    sc_amb    = _get_or_create_asset(MIX_PKG, "SC_Ambience", unreal.SoundClass, unreal.SoundClassFactory())
    sc_ui     = _get_or_create_asset(MIX_PKG, "SC_UI", unreal.SoundClass, unreal.SoundClassFactory())

    sc_master.set_editor_property("child_classes", [sc_combat, sc_foley, sc_amb, sc_ui])
    for child in (sc_combat, sc_foley, sc_amb, sc_ui):
        child.set_editor_property("parent_class", sc_master)
        eal.save_loaded_asset(child, only_if_is_dirty=False)
    eal.save_loaded_asset(sc_master, only_if_is_dirty=False)

    mix = _get_or_create_asset(MIX_PKG, "SM_AshenDefault", unreal.SoundMix, unreal.SoundMixFactory())
    eal.save_loaded_asset(mix, only_if_is_dirty=False)

    # Spatialized 3D attenuation with NonSpatializedRadiusStart=150 cm so owner 1P swings sound centered while 3P/enemies spatialize!
    atten = _get_or_create_asset(MIX_PKG, "SA_Combat_3D", unreal.SoundAttenuation, unreal.SoundAttenuationFactory())
    att_cfg = atten.get_editor_property("attenuation")
    att_cfg.set_editor_property("attenuate", True)
    att_cfg.set_editor_property("spatialize", True)
    att_cfg.set_editor_property("attenuation_shape", unreal.AttenuationShape.SPHERE)
    att_cfg.set_editor_property("attenuation_shape_extents", unreal.Vector(160.0, 0.0, 0.0))
    att_cfg.set_editor_property("falloff_distance", 2400.0)
    att_cfg.set_editor_property("non_spatialized_radius_start", 150.0)
    att_cfg.set_editor_property("non_spatialized_radius_end", 80.0)
    atten.set_editor_property("attenuation", att_cfg)
    rb = atten.get_editor_property("attenuation")
    r_start = float(rb.get_editor_property("non_spatialized_radius_start"))
    r_end = float(rb.get_editor_property("non_spatialized_radius_end"))
    if abs(r_start - 150.0) > 0.1 or abs(r_end - 80.0) > 0.1:
        raise RuntimeError(f"SA_Combat_3D non_spatialized_radius readback mismatch: start={r_start}, end={r_end}")
    eal.save_loaded_asset(atten, only_if_is_dirty=False)

    # Per-owner swing concurrency (bLimitToOwner=True so one fighter never cuts off another fighter's swings!)
    conc_swing = _get_or_create_asset(MIX_PKG, "SConc_CombatSwing", unreal.SoundConcurrency, unreal.SoundConcurrencyFactory())
    sw_cfg = conc_swing.get_editor_property("concurrency")
    sw_cfg.set_editor_property("max_count", 2)
    sw_cfg.set_editor_property("limit_to_owner", True)
    sw_cfg.set_editor_property("resolution_rule", unreal.MaxConcurrentResolutionRule.STOP_OLDEST)
    conc_swing.set_editor_property("concurrency", sw_cfg)
    eal.save_loaded_asset(conc_swing, only_if_is_dirty=False)

    # Global impact concurrency (MaxCount=6, stop oldest — supports 4+ target VT2 cleaves with zero dropped hits!)
    conc_impact = _get_or_create_asset(MIX_PKG, "SConc_CombatImpact", unreal.SoundConcurrency, unreal.SoundConcurrencyFactory())
    im_cfg = conc_impact.get_editor_property("concurrency")
    im_cfg.set_editor_property("max_count", 6)
    im_cfg.set_editor_property("limit_to_owner", False)
    im_cfg.set_editor_property("resolution_rule", unreal.MaxConcurrentResolutionRule.STOP_OLDEST)
    conc_impact.set_editor_property("concurrency", im_cfg)
    eal.save_loaded_asset(conc_impact, only_if_is_dirty=False)

    return {
        "master": sc_master,
        "combat": sc_combat,
        "foley": sc_foley,
        "ambience": sc_amb,
        "ui": sc_ui,
        "mix": mix,
        "atten": atten,
        "conc_swing": conc_swing,
        "conc_impact": conc_impact,
    }


def _build_sound_cue(name: str, pitch_min: float, pitch_max: float, vol_min: float, vol_max: float, wav_paths: list[str], sound_class, atten):
    waves = []
    for wp in wav_paths:
        w = unreal.load_asset(wp)
        if not isinstance(w, unreal.SoundWave):
            raise RuntimeError(f"Missing curated Fab SoundWave for {name}: {wp}")
        waves.append(w)

    cue = _get_or_create_asset(FAB_CUE_PKG, name, unreal.SoundCue, unreal.SoundCueFactoryNew())
    cue.set_editor_property("sound_class_object", sound_class)
    cue.set_editor_property("attenuation_settings", atten)

    mod_node = unreal.new_object(unreal.SoundNodeModulator, cue)
    mod_node.set_editor_property("pitch_min", pitch_min)
    mod_node.set_editor_property("pitch_max", pitch_max)
    mod_node.set_editor_property("volume_min", vol_min)
    mod_node.set_editor_property("volume_max", vol_max)

    rand_node = unreal.new_object(unreal.SoundNodeRandom, cue)
    rand_node.set_editor_property("randomize_without_replacement", True)
    wave_nodes = []
    for w in waves:
        wn = unreal.new_object(unreal.SoundNodeWavePlayer, cue)
        wn.set_editor_property("sound_wave_asset_ptr", w)
        wn.set_editor_property("looping", False)
        wave_nodes.append(wn)

    rand_node.set_editor_property("child_nodes", wave_nodes)
    rand_node.set_editor_property("weights", [1.0] * len(wave_nodes))
    mod_node.set_editor_property("child_nodes", [rand_node])
    cue.set_editor_property("first_node", mod_node)
    eal.save_loaded_asset(cue, only_if_is_dirty=False)
    return cue


def _import_vt2_sfx_wavs() -> int:
    """Import layered VT2 combat & CC0 goblin vocal WAVs from ArtSource/Audio/VT2 into /Game/Audio/Combat/VT2.

    Clean-clone safe (AGENTS.md Rule 9): if git-ignored ArtSource/Audio/VT2/ is absent locally, verifies
    that every tracked /Game/Audio/Combat/VT2/SFX_VT2_* SoundWave referenced by CUE_SPECS is present in
    Content/ and reuses it. Fails closed if neither local WAVs nor tracked SoundWaves exist.
    """
    src_dir = repo_path("ArtSource", "Audio", "VT2")
    wav_files = sorted(src_dir.glob("SFX_VT2_*.wav")) if src_dir.is_dir() else []
    if not wav_files:
        # Clean-clone path: verify all required tracked /Game/Audio/Combat/VT2/ SoundWaves exist in Content/
        needed = sorted({wp for (_, _, _, _, wavs) in CUE_SPECS.values() for wp in wavs if wp.startswith(VT2_WAV_PKG + "/")})
        missing = [wp for wp in needed if not isinstance(unreal.load_asset(wp), unreal.SoundWave)]
        if missing:
            raise RuntimeError(
                f"Missing {len(missing)} VT2 SoundWave(s) and local {src_dir} not found "
                f"(run tools/ue5_export_vt2_sfx_sources.py + tools/build_vt2_sfx_pack.py; first missing: {missing[0]})"
            )
        unreal.log(f"[VT2_SFX] Clean-clone mode: verified {len(needed)} tracked SoundWaves in {VT2_WAV_PKG}")
        return len(needed)

    eal.make_directory(VT2_WAV_PKG)
    tasks = []
    el_dir = src_dir / "ElevenLabs"
    for c in _el_cues():
        t = c["target"]
        if not t.startswith("/Game/Audio/Combat/"):
            continue
        name = t.rsplit("/", 1)[1]
        wf = el_dir / f"{name}.wav"
        if not wf.is_file():
            raise RuntimeError(f"ElevenLabs build output missing (run tools/build_vt2_sfx_pack.py): {wf}")
        task = unreal.AssetImportTask()
        task.filename = str(wf)
        task.destination_path = t.rsplit("/", 1)[0]
        task.destination_name = name
        task.automated = True
        task.replace_existing = True
        task.save = True
        tasks.append(task)
    for wf in wav_files:
        task = unreal.AssetImportTask()
        task.filename = str(wf)
        task.destination_path = VT2_WAV_PKG
        task.destination_name = wf.stem
        task.automated = True
        task.replace_existing = True
        task.save = True
        tasks.append(task)
    at.import_asset_tasks(tasks)
    for wf in wav_files:
        pkg = f"{VT2_WAV_PKG}/{wf.stem}"
        w = unreal.load_asset(pkg)
        if not isinstance(w, unreal.SoundWave):
            raise RuntimeError(f"Failed importing VT2 SoundWave: {pkg}")
        eal.save_loaded_asset(w, only_if_is_dirty=False)
    return len(wav_files)


CUE_SPECS = {
    # Layered VT2 1H sword swings (trimmed <5 ms onset, crisp steel air-cut)
    "SC_Ashen_Fab_SwingLight": (
        0.96, 1.08, 0.90, 1.02,
        [f"{VT2_WAV_PKG}/SFX_VT2_SwingLight_0{i}" for i in range(1, 5)],
    ),
    # Deep resonant heavy sweeps
    "SC_Ashen_Fab_SwingHeavy": (
        0.94, 1.05, 0.98, 1.10,
        [f"{VT2_WAV_PKG}/SFX_VT2_SwingHeavy_0{i}" for i in range(1, 5)],
    ),
    # Layered VT2 meaty flesh hits (wet slice + cplomedia cut + tight chest sub-thump)
    "SC_Ashen_Fab_HitFlesh": (
        0.94, 1.07, 0.94, 1.06,
        [f"{VT2_WAV_PKG}/SFX_VT2_HitFlesh_0{i}" for i in range(1, 5)],
    ),
    # Layered VT2 heavy cleave flesh hits (wet tear + bone crunch + deep sub-punch)
    "SC_Ashen_Fab_HitFleshHeavy": (
        0.93, 1.05, 1.00, 1.12,
        [f"{VT2_WAV_PKG}/SFX_VT2_HitFleshHeavy_0{i}" for i in range(1, 5)],
    ),
    # Crisp steel-on-armor strikes
    "SC_Ashen_Fab_HitArmor": (
        0.92, 1.06, 0.92, 1.05,
        [
            "/Game/cplomedia_UltimateMedievalWeapons/WAV/WAV_HittingArmor001",
            "/Game/cplomedia_UltimateMedievalWeapons/WAV/WAV_HittingArmor002",
            "/Game/cplomedia_UltimateMedievalWeapons/WAV/WAV_HittingArmor003",
        ],
    ),
    # Solid hollow wood thuds for crates / timber impacts
    "SC_Ashen_Fab_HitWood": (
        0.88, 1.02, 0.92, 1.05,
        [
            "/Game/cplomedia_UltimateMedievalWeapons/WAV/WAV_HittingAShield213",
            "/Game/cplomedia_UltimateMedievalWeapons/WAV/WAV_HittingAShield266",
            "/Game/cplomedia_UltimateMedievalWeapons/WAV/WAV_HittingAShield207",
            "/Game/cplomedia_UltimateMedievalWeapons/WAV/WAV_HittingAShield197",
        ],
    ),
    # Sharp steel-on-steel parry rings & clashes (harmonic steel SHING + lock transient)
    "SC_Ashen_Fab_ParryClash": (
        0.95, 1.07, 0.96, 1.06,
        [f"{VT2_WAV_PKG}/SFX_VT2_ParryRing_0{i}" for i in range(1, 5)],
    ),
    # Solid steel-brace block impact thuds (zero hollow wooden plank)
    "SC_Ashen_Fab_BlockThud": (
        0.94, 1.06, 0.94, 1.05,
        [f"{VT2_WAV_PKG}/SFX_VT2_BlockThud_0{i}" for i in range(1, 5)],
    ),
    # Grounded VT2 blade-brace shove impact (chest thump + steel rattle + air burst)
    "SC_Ashen_Fab_GuardPush": (
        0.94, 1.06, 0.96, 1.08,
        [f"{VT2_WAV_PKG}/SFX_VT2_GuardPush_0{i}" for i in range(1, 5)],
    ),
    # Heavy guard/posture break metallic stagger shatter
    "SC_Ashen_Fab_PostureBreak": (
        0.66, 0.78, 0.94, 1.06,
        [
            "/Game/cplomedia_UltimateMedievalWeapons/WAV/WAV_HittingArmor001",
            "/Game/cplomedia_UltimateMedievalWeapons/WAV/WAV_HittingArmor002",
            "/Game/cplomedia_UltimateMedievalWeapons/WAV/WAV_HittingArmor003",
        ],
    ),
    # Crisp wooden crate shatter (ear-safe volume + woody break snaps; paired with 90ms AudioSubsystem cooldown!)
    "SC_Ashen_Fab_PropShatter": (
        0.92, 1.08, 0.48, 0.58,
        [
            "/Game/cplomedia_UltimateMedievalWeapons/WAV/WAV_HittingAShield207",
            "/Game/cplomedia_UltimateMedievalWeapons/WAV/WAV_HittingAShield197",
            "/Game/cplomedia_UltimateMedievalWeapons/WAV/WAV_HittingAShield004",
            "/Game/cplomedia_UltimateMedievalWeapons/WAV/WAV_Catapult05",
        ],
    ),
    # Steel draw / weapon inspect
    "SC_Ashen_Fab_SwordDraw": (
        0.95, 1.05, 0.90, 1.02,
        [
            "/Game/cplomedia_UltimateMedievalWeapons/WAV/WAV_DrawingTheSword001",
            "/Game/cplomedia_UltimateMedievalWeapons/WAV/WAV_DrawingTheSword002",
            "/Game/cplomedia_UltimateMedievalWeapons/WAV/WAV_DrawingTheSword003",
        ],
    ),
    # Subtle metallic blade shift for idle fidgets
    "SC_Ashen_Fab_IdleFidget": (
        0.94, 1.06, 0.65, 0.78,
        [
            "/Game/cplomedia_UltimateMedievalWeapons/WAV/WAV_DrawAKnife005",
            "/Game/cplomedia_UltimateMedievalWeapons/WAV/WAV_DrawAKnife012",
            "/Game/cplomedia_UltimateMedievalWeapons/WAV/WAV_DrawAKnife007",
        ],
    ),
    # Warm boot/cloth air sweep for Kick (replaces arrow whiz!)
    "SC_Ashen_Fab_KickWhoosh": (
        0.94, 1.06, 0.92, 1.04,
        [f"{VT2_WAV_PKG}/SFX_VT2_KickWhoosh_0{i}" for i in range(1, 5)],
    ),
    # Soft leather/cloth lateral rush for Dodge (replaces arrow whiz!)
    "SC_Ashen_Fab_DodgeWhoosh": (
        0.94, 1.06, 0.86, 0.98,
        [f"{VT2_WAV_PKG}/SFX_VT2_DodgeWhoosh_0{i}" for i in range(1, 5)],
    ),
    # Goblin Swarmer aggro cry (FeralRoarSFX): Tychus's RB3 Windup_04 + Attack_01/02 takes. Replaces the old CC0 GoblinRoar hiss.
    "SC_Ashen_Fab_GoblinAggro": (
        0.95, 1.05, 0.92, 1.05,
        ["/Game/Audio/Combat/SFX_Goblin_Windup_04", "/Game/Audio/Combat/SFX_Goblin_Attack_01", "/Game/Audio/Combat/SFX_Goblin_Attack_02"],
    ),
    # Distinct Goblin Shaman occult rally cry (real CC0 creature vocals + dark resonance)
    "SC_Ashen_Fab_GoblinShamanRally": (
        0.95, 1.06, 0.94, 1.06,
        [f"{VT2_WAV_PKG}/SFX_VT2_GoblinShamanRally_0{i}" for i in range(1, 3)],
    ),
}


def _el_cues() -> list:
    el_path = repo_path("Config", "Audio", "ElevenLabsCues.json")
    return json.loads(el_path.read_text(encoding="utf-8")).get("cues", []) if el_path.is_file() else []


def _extend_cue_specs_from_data():
    """Troll_Roar cue from Config/Audio/TrollRoarVariants.json plus ElevenLabs 'troll_roar_variant' takes
    (SFX_VT2_TrollRoar_04.. in the order tools/build_vt2_sfx_pack.py emits them)."""
    troll = json.loads(repo_path("Config", "Audio", "TrollRoarVariants.json").read_text(encoding="utf-8"))
    variants = [v["asset"] for v in troll["variants"]]
    n = 0
    for c in _el_cues():
        if c["target"] == "troll_roar_variant":
            n += 1
            extra = f"{VT2_WAV_PKG}/SFX_VT2_TrollRoar_{n + sum(1 for v in troll['variants'] if v.get('cc0_source')):02d}"
            if extra not in variants:
                variants.append(extra)
    CUE_SPECS[troll["cue"]] = (0.94, 1.04, 0.95, 1.05, variants)


_extend_cue_specs_from_data()


def _build_temp_projectile_niagara():
    """Clearly temporary placeholder systems for UAshenProjectileVfxSettings (Config/DefaultGame.ini). Art points the slots at final systems."""
    pairs = (("/Game/Art/VFX/NS_Ashen_Torch_Embers", "NS_TEMP_Projectile_Trail"),
             ("/Game/Art/VFX/NS_Ashen_Sparks_Parry", "NS_TEMP_Projectile_Impact"))
    made = []
    eal.make_directory("/Game/Art/VFX/Niagara")
    for src, name in pairs:
        dst = f"/Game/Art/VFX/Niagara/{name}"
        if not eal.does_asset_exist(src):
            raise RuntimeError(f"Placeholder Niagara source missing: {src}")
        if not eal.does_asset_exist(dst) and not eal.duplicate_asset(src, dst):
            raise RuntimeError(f"Failed duplicating {src} -> {dst}")
        a = unreal.load_asset(dst)
        if not isinstance(a, unreal.NiagaraSystem):
            raise RuntimeError(f"{dst} is not a NiagaraSystem")
        eal.save_loaded_asset(a, only_if_is_dirty=False)
        made.append(dst)
    return made


def _build_combat_audio_config(mix_assets: dict, cues: dict):
    eal.make_directory(AUDIO_DATA_PKG)
    pkg = f"{AUDIO_DATA_PKG}/DA_CombatAudioConfig"
    if eal.does_asset_exist(pkg):
        eal.delete_asset(pkg)
    factory = unreal.DataAssetFactory()
    factory.set_editor_property("data_asset_class", unreal.AshenCombatAudioConfig)
    da = at.create_asset("DA_CombatAudioConfig", AUDIO_DATA_PKG, unreal.AshenCombatAudioConfig, factory)
    if da is None:
        raise RuntimeError(f"Failed creating DA_CombatAudioConfig at {pkg}")

    da.set_editor_property("default_sound_mix", mix_assets["mix"])
    da.set_editor_property("master_sound_class", mix_assets["master"])
    da.set_editor_property("combat_sound_class", mix_assets["combat"])
    da.set_editor_property("foley_sound_class", mix_assets["foley"])
    da.set_editor_property("ambience_sound_class", mix_assets["ambience"])
    da.set_editor_property("ui_sound_class", mix_assets["ui"])
    da.set_editor_property("combat_attenuation3d", mix_assets["atten"])
    da.set_editor_property("swing_concurrency", mix_assets["conc_swing"])
    da.set_editor_property("impact_concurrency", mix_assets["conc_impact"])

    ev = unreal.AshenCombatSoundEvent
    event_map = {
        ev.SWING_LIGHT:     cues["SC_Ashen_Fab_SwingLight"],
        ev.SWING_HEAVY:     cues["SC_Ashen_Fab_SwingHeavy"],
        ev.HIT_FLESH:       cues["SC_Ashen_Fab_HitFlesh"],
        ev.HIT_FLESH_HEAVY: cues["SC_Ashen_Fab_HitFleshHeavy"],
        ev.HIT_ARMOR:       cues["SC_Ashen_Fab_HitArmor"],
        ev.HIT_WOOD:       cues["SC_Ashen_Fab_HitWood"],
        ev.HIT_STONE:      cues["SC_Ashen_Fab_HitArmor"],
        ev.PARRY_RING:     cues["SC_Ashen_Fab_ParryClash"],
        ev.BLOCK_THUD:     cues["SC_Ashen_Fab_BlockThud"],
        ev.GUARD_PUSH:     cues["SC_Ashen_Fab_GuardPush"],
        ev.POSTURE_BREAK:  cues["SC_Ashen_Fab_PostureBreak"],
        ev.WEAPON_INSPECT: cues["SC_Ashen_Fab_SwordDraw"],
        ev.IDLE_FIDGET:    cues["SC_Ashen_Fab_IdleFidget"],
        ev.KICK_WHOOSH:    cues["SC_Ashen_Fab_KickWhoosh"],
        ev.DODGE_WHOOSH:   cues["SC_Ashen_Fab_DodgeWhoosh"],
        ev.PROP_SHATTER:   cues["SC_Ashen_Fab_PropShatter"],
    }
    da.set_editor_property("default_event_sounds", event_map)
    eal.save_loaded_asset(da, only_if_is_dirty=False)
    return da


def _build_blade_trail_material():
    """Create high-contrast VT2 dual-band steel-and-air-wake blade trail material (Unlit, Two-Sided, Translucent).
    Dark slate-charcoal inner air-wake reads boldly on bright walls/sky; sharp gleaming steel tip edge pops in dark dungeons."""
    mat = _get_or_create_asset(TRAIL_MAT_PKG, "M_Ashen_BladeTrail", unreal.Material, unreal.MaterialFactoryNew())
    mel.delete_all_material_expressions(mat)
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property("two_sided", True)

    def _wire(src, src_pin: str, dst, dst_pin: str, label: str):
        if not mel.connect_material_expressions(src, src_pin, dst, dst_pin):
            raise RuntimeError(f"M_Ashen_BladeTrail failed wiring {label}: ({src.get_class().get_name()}.{src_pin!r} -> {dst.get_class().get_name()}.{dst_pin!r})")

    def _wire_prop(src, src_pin: str, prop, label: str):
        if not mel.connect_material_property(src, src_pin, prop):
            raise RuntimeError(f"M_Ashen_BladeTrail failed wiring property {label}: ({src.get_class().get_name()}.{src_pin!r} -> {prop})")

    vc = mel.create_material_expression(mat, unreal.MaterialExpressionVertexColor, -640, -140)
    uv = mel.create_material_expression(mat, unreal.MaterialExpressionTextureCoordinate, -920, 140)

    mask_u = mel.create_material_expression(mat, unreal.MaterialExpressionComponentMask, -720, 40)
    mask_u.set_editor_property("r", True)
    mask_u.set_editor_property("g", False)
    mask_u.set_editor_property("b", False)
    mask_u.set_editor_property("a", False)

    mask_v = mel.create_material_expression(mat, unreal.MaterialExpressionComponentMask, -720, 220)
    mask_v.set_editor_property("r", False)
    mask_v.set_editor_property("g", True)
    mask_v.set_editor_property("b", False)
    mask_v.set_editor_property("a", False)

    # Width (V) mask: pow(V, 0.35) * (1 - pow(V, 24)) -> strong body across blade width, razor-clean tip feather
    pow_v_in = mel.create_material_expression(mat, unreal.MaterialExpressionPower, -500, 180)
    pow_v_in.set_editor_property("const_exponent", 0.35)
    pow_v_out = mel.create_material_expression(mat, unreal.MaterialExpressionPower, -500, 300)
    pow_v_out.set_editor_property("const_exponent", 24.0)
    one_minus_v = mel.create_material_expression(mat, unreal.MaterialExpressionOneMinus, -320, 300)
    mul_v = mel.create_material_expression(mat, unreal.MaterialExpressionMultiply, -140, 220)

    # Length (U) mask: pow(U, 0.55) -> smooth tail fade at U=0, full bold density toward leading blade edge U=1
    pow_u = mel.create_material_expression(mat, unreal.MaterialExpressionPower, -500, 40)
    pow_u.set_editor_property("const_exponent", 0.55)

    mul_uv = mel.create_material_expression(mat, unreal.MaterialExpressionMultiply, 20, 140)
    mul_alpha_raw = mel.create_material_expression(mat, unreal.MaterialExpressionMultiply, 180, 120)
    mul_alpha_boost = mel.create_material_expression(mat, unreal.MaterialExpressionMultiply, 320, 120)
    mul_alpha_boost.set_editor_property("const_b", 1.15)
    clamp_alpha = mel.create_material_expression(mat, unreal.MaterialExpressionClamp, 460, 120)
    clamp_alpha.set_editor_property("min_default", 0.0)
    clamp_alpha.set_editor_property("max_default", 0.78)

    # Dark charcoal air-wake body (0.08x) + subtle muted gunmetal outer cutting edge (0.45x, pow 5.5) — NEVER blows out to white!
    pow_edge = mel.create_material_expression(mat, unreal.MaterialExpressionPower, -320, -40)
    pow_edge.set_editor_property("const_exponent", 5.5)
    lerp_em = mel.create_material_expression(mat, unreal.MaterialExpressionLinearInterpolate, -100, -60)
    lerp_em.set_editor_property("const_a", 0.08)
    lerp_em.set_editor_property("const_b", 0.45)
    mul_emissive = mel.create_material_expression(mat, unreal.MaterialExpressionMultiply, 160, -120)

    _wire(uv, "", mask_u, "", "UV->MaskU")
    _wire(uv, "", mask_v, "", "UV->MaskV")
    _wire(mask_v, "", pow_v_in, "Base", "MaskV->PowVIn")
    _wire(mask_v, "", pow_v_out, "Base", "MaskV->PowVOut")
    _wire(pow_v_out, "", one_minus_v, "", "PowVOut->1MinusV")
    _wire(pow_v_in, "", mul_v, "A", "PowVIn->MulV.A")
    _wire(one_minus_v, "", mul_v, "B", "1MinusV->MulV.B")

    _wire(mask_u, "", pow_u, "Base", "MaskU->PowU")
    _wire(pow_u, "", mul_uv, "A", "PowU->MulUV.A")
    _wire(mul_v, "", mul_uv, "B", "MulV->MulUV.B")

    if not mel.connect_material_expressions(vc, "A", mul_alpha_raw, "A"):
        if not mel.connect_material_expressions(vc, "Alpha", mul_alpha_raw, "A"):
            raise RuntimeError("M_Ashen_BladeTrail failed wiring VertexColor Alpha -> MulAlphaRaw.A")
    _wire(mul_uv, "", mul_alpha_raw, "B", "MulUV->MulAlphaRaw.B")
    _wire(mul_alpha_raw, "", mul_alpha_boost, "A", "MulAlphaRaw->Boost.A")
    _wire(mul_alpha_boost, "", clamp_alpha, "", "Boost->ClampAlpha")

    _wire(mask_v, "", pow_edge, "Base", "MaskV->PowEdge")
    _wire(pow_edge, "", lerp_em, "Alpha", "PowEdge->LerpEm.Alpha")
    _wire(vc, "", mul_emissive, "A", "VC.RGB->MulEmissive.A")
    _wire(lerp_em, "", mul_emissive, "B", "LerpEm->MulEmissive.B")

    _wire_prop(mul_emissive, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR, "EmissiveColor")
    _wire_prop(clamp_alpha, "", unreal.MaterialProperty.MP_OPACITY, "Opacity")

    mel.recompile_material(mat)
    eal.save_loaded_asset(mat, only_if_is_dirty=False)
    print("[TRAIL_MAT_OK] M_Ashen_BladeTrail dual-band shader pins verified & compiled!")
    return mat


def _verify_blood_decals():
    ar = unreal.AssetRegistryHelpers.get_asset_registry()
    checked = []
    for pkg in (
        "/Game/BloodDecals/Materials/M_BloodDecal_Master",
        "/Game/BloodDecals/Materials/MI_Blood_Splatter",
        "/Game/BloodDecals/Materials/MI_Blood_Trail",
    ):
        asset = unreal.load_asset(pkg)
        if asset is None:
            raise RuntimeError(f"Failed loading migrated BloodDecal asset: {pkg}")
        deps = ar.get_dependencies(pkg, unreal.AssetRegistryDependencyOptions()) or []
        missing = [str(d) for d in deps if str(d).startswith("/Game/") and not eal.does_asset_exist(str(d))]
        if missing:
            raise RuntimeError(f"Migrated BloodDecal {pkg} has missing /Game deps: {missing}")
        checked.append({"asset": pkg, "deps": len(deps), "missing": 0})
    return checked


def _export_ref_poses_for_blender():
    """Export A_John_1P_Exouch_BlockLoop & GuardIdle frame-0 bone transforms (world/local) as JSON for Blender authoring."""
    skm = unreal.load_asset("/Game/MetaHumans/JohnAshenSpire/MHC_JohnAshenSpire_Body.MHC_JohnAshenSpire_Body")
    actor_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    out = {}
    for label, pkg in (
        ("BlockLoop", "/Game/Art/Animations/JohnAshenSpire/FirstPerson/A_John_1P_Exouch_BlockLoop"),
        ("GuardIdle", "/Game/Art/Animations/JohnAshenSpire/FirstPerson/A_John_1P_Exouch_GuardIdle"),
    ):
        seq = unreal.load_asset(pkg)
        if not isinstance(seq, unreal.AnimSequence):
            raise RuntimeError(f"Missing {pkg}")
        # Export FBX cleanly so Blender imports exact UE->Blender bone transforms with zero axis guesswork!
        fbx_out = repo_path("Saved", "QA", "Exouch1P", f"ref_{label}.fbx")
        fbx_out.parent.mkdir(parents=True, exist_ok=True)
        task = unreal.AssetExportTask()
        task.set_editor_property("object", seq)
        task.set_editor_property("filename", str(fbx_out))
        task.set_editor_property("automated", True)
        task.set_editor_property("replace_identical", True)
        task.set_editor_property("prompt", False)
        opts = unreal.FbxExportOption()
        opts.set_editor_property("export_preview_mesh", False)
        opts.set_editor_property("force_front_x_axis", False)
        task.set_editor_property("options", opts)
        ok = unreal.Exporter.run_asset_export_task(task)
        if not ok or not fbx_out.is_file():
            raise RuntimeError(f"Failed exporting ref FBX for {pkg} -> {fbx_out}")
        # Also record exact camera-space weapon_r_socket at FirstPersonArmsBaseOffsetCm=(-9, 0, -163)
        actor = actor_sub.spawn_actor_from_class(unreal.SkeletalMeshActor, unreal.Vector(-9.0, 0.0, -163.0), unreal.Rotator(0.0, 0.0, 0.0))
        try:
            comp = actor.skeletal_mesh_component
            comp.set_skeletal_mesh_asset(skm)
            comp.set_world_location_and_rotation(unreal.Vector(-9.0, 0.0, -163.0), unreal.Rotator(0.0, 0.0, -90.0), False, True)
            unreal.AshenPillar2AssetBuilder.pose_skeletal_mesh_at_time(comp, seq, 0.0)
            tf = comp.get_socket_transform("weapon_r_socket", unreal.RelativeTransformSpace.RTS_WORLD)
            out[label] = {
                "fbx": str(fbx_out),
                "weapon_pos_cam_cm": [round(float(tf.translation.x), 2), round(float(tf.translation.y), 2), round(float(tf.translation.z), 2)],
                "blade_up_cam": [round(float(tf.rotation.get_axis_z().x), 4), round(float(tf.rotation.get_axis_z().y), 4), round(float(tf.rotation.get_axis_z().z), 4)],
                "blade_edge_cam": [round(float(tf.rotation.get_axis_x().x), 4), round(float(tf.rotation.get_axis_x().y), 4), round(float(tf.rotation.get_axis_x().z), 4)],
            }
        finally:
            actor_sub.destroy_actor(actor)
    return out


def main():
    vt2_count = _import_vt2_sfx_wavs()
    mix = _build_audio_mix_assets()
    cues = {}
    for name, (pmin, pmax, vmin, vmax, wavs) in CUE_SPECS.items():
        cues[name] = _build_sound_cue(name, pmin, pmax, vmin, vmax, wavs, mix["combat"], mix["atten"])
    da = _build_combat_audio_config(mix, cues)
    temp_niagara = _build_temp_projectile_niagara()
    mat = _build_blade_trail_material()
    decals = _verify_blood_decals()
    ref_poses = _export_ref_poses_for_blender()

    report = {
        "mix_assets": sorted(list(mix.keys())),
        "sound_cues": sorted(list(cues.keys())),
        "audio_config": da.get_path_name(),
        "blade_trail_material": mat.get_path_name(),
        "blood_decals": decals,
        "ref_poses": ref_poses,
    }
    REPORT_PATH.parent.mkdir(parents=True, exist_ok=True)
    REPORT_PATH.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(f"COMBAT_FOUNDATIONS_ASSETS_OK cues={len(cues)} decals={len(decals)} da={da.get_path_name()}")


if __name__ == "__main__":
    main()
