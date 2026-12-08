"""Build A16 real UE 5.9 Audio, VFX, BloodDecal, and BladeTrail foundation assets.

Runs inside UnrealEditor-Cmd.exe (-Run=PythonScript -NullRHI):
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

    # Global impact concurrency (MaxCount=2, stop quietest — prevents simultaneous Fireball crate explosions from stacking!)
    conc_impact = _get_or_create_asset(MIX_PKG, "SConc_CombatImpact", unreal.SoundConcurrency, unreal.SoundConcurrencyFactory())
    im_cfg = conc_impact.get_editor_property("concurrency")
    im_cfg.set_editor_property("max_count", 2)
    im_cfg.set_editor_property("limit_to_owner", False)
    im_cfg.set_editor_property("resolution_rule", unreal.MaxConcurrentResolutionRule.STOP_QUIETEST)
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


def _build_layered_flesh_cue(name: str, cut_pitch: tuple[float, float], cut_vol: tuple[float, float], thump_pitch: tuple[float, float], thump_vol: tuple[float, float], cut_wavs: list[str], thump_wavs: list[str], sound_class, atten):
    """Build a meaty two-layer SoundCue (wet slash/cut + deep low-end body thump via SoundNodeMixer)."""
    cue = _get_or_create_asset(FAB_CUE_PKG, name, unreal.SoundCue, unreal.SoundCueFactoryNew())
    cue.set_editor_property("sound_class_object", sound_class)
    cue.set_editor_property("attenuation_settings", atten)

    def make_branch(pmin, pmax, vmin, vmax, paths):
        mod = unreal.new_object(unreal.SoundNodeModulator, cue)
        mod.set_editor_property("pitch_min", pmin)
        mod.set_editor_property("pitch_max", pmax)
        mod.set_editor_property("volume_min", vmin)
        mod.set_editor_property("volume_max", vmax)
        rnd = unreal.new_object(unreal.SoundNodeRandom, cue)
        wns = []
        for wp in paths:
            w = unreal.load_asset(wp)
            if not isinstance(w, unreal.SoundWave):
                raise RuntimeError(f"Missing SoundWave for {name}: {wp}")
            wn = unreal.new_object(unreal.SoundNodeWavePlayer, cue)
            wn.set_editor_property("sound_wave_asset_ptr", w)
            wn.set_editor_property("looping", False)
            wns.append(wn)
        rnd.set_editor_property("child_nodes", wns)
        rnd.set_editor_property("weights", [1.0] * len(wns))
        mod.set_editor_property("child_nodes", [rnd])
        return mod

    mixer = unreal.new_object(unreal.SoundNodeMixer, cue)
    b_cut = make_branch(cut_pitch[0], cut_pitch[1], cut_vol[0], cut_vol[1], cut_wavs)
    b_thump = make_branch(thump_pitch[0], thump_pitch[1], thump_vol[0], thump_vol[1], thump_wavs)
    mixer.set_editor_property("child_nodes", [b_cut, b_thump])
    mixer.set_editor_property("input_volume", [1.0, 1.0])
    cue.set_editor_property("first_node", mixer)
    eal.save_loaded_asset(cue, only_if_is_dirty=False)
    return cue


CUE_SPECS = {
    # Crisp, short high-velocity swings for Lights (83-110 KB WAVs)
    "SC_Ashen_Fab_SwingLight": (
        0.98, 1.10, 0.88, 1.00,
        [
            "/Game/cplomedia_UltimateMedievalWeapons/WAV/WAV_SwingingBlade009",
            "/Game/cplomedia_UltimateMedievalWeapons/WAV/WAV_SwingingBlade014",
            "/Game/cplomedia_UltimateMedievalWeapons/WAV/WAV_SwingingBlade004",
            "/Game/cplomedia_UltimateMedievalWeapons/WAV/WAV_SwingingBlade005",
        ],
    ),
    # Deep, resonant, slower heavy air-rending swings for Heavies (356-368 KB WAVs)
    "SC_Ashen_Fab_SwingHeavy": (
        0.84, 0.94, 1.00, 1.12,
        [
            "/Game/cplomedia_UltimateMedievalWeapons/WAV/WAV_SwingingBlade060",
            "/Game/cplomedia_UltimateMedievalWeapons/WAV/WAV_SwingingBlade053",
            "/Game/cplomedia_UltimateMedievalWeapons/WAV/WAV_SwingingBlade062",
            "/Game/cplomedia_UltimateMedievalWeapons/WAV/WAV_SwingingBlade061",
        ],
    ),
    # Punchy meaty flesh hits (replaces old procedural MS_Ashen_HitFlesh!)
    "SC_Ashen_Fab_HitFlesh": (
        0.80, 0.94, 0.92, 1.04,
        [
            "/Game/cplomedia_UltimateMedievalWeapons/WAV/WAV_ArrowImpact014",
            "/Game/cplomedia_UltimateMedievalWeapons/WAV/WAV_ArrowImpact016",
            "/Game/cplomedia_UltimateMedievalWeapons/WAV/WAV_ArrowImpact015",
            "/Game/cplomedia_UltimateMedievalWeapons/WAV/WAV_ArrowImpact011",
        ],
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
    # Sharp steel-on-steel parry rings & clashes
    "SC_Ashen_Fab_ParryClash": (
        0.94, 1.08, 0.96, 1.06,
        [
            "/Game/cplomedia_UltimateMedievalWeapons/WAV/WAV_SwordBladesClash001",
            "/Game/cplomedia_UltimateMedievalWeapons/WAV/WAV_SwordBladesClash002",
            "/Game/cplomedia_UltimateMedievalWeapons/WAV/WAV_SwordBladesClash003",
            "/Game/cplomedia_UltimateMedievalWeapons/WAV/WAV_SwordBladesClash005",
        ],
    ),
    # Solid block impact thuds
    "SC_Ashen_Fab_BlockThud": (
        0.92, 1.05, 0.92, 1.04,
        [
            "/Game/cplomedia_UltimateMedievalWeapons/WAV/WAV_HittingAShield001",
            "/Game/cplomedia_UltimateMedievalWeapons/WAV/WAV_HittingAShield005",
            "/Game/cplomedia_UltimateMedievalWeapons/WAV/WAV_HittingAShield006",
        ],
    ),
    # Forceful blade-brace shove impact / rush (replaces old MS_Ashen_ShieldBash!)
    "SC_Ashen_Fab_GuardPush": (
        0.84, 0.96, 0.96, 1.08,
        [
            "/Game/cplomedia_UltimateMedievalWeapons/WAV/WAV_HittingAShield004",
            "/Game/cplomedia_UltimateMedievalWeapons/WAV/WAV_HittingAShield017",
            "/Game/cplomedia_UltimateMedievalWeapons/WAV/WAV_HittingAShield111",
        ],
    ),
    # Heavy guard/posture break crack (replaces old MS_Ashen_PostureBreak!)
    "SC_Ashen_Fab_PostureBreak": (
        0.88, 0.98, 0.98, 1.08,
        [
            "/Game/cplomedia_UltimateMedievalWeapons/WAV/WAV_Catapult08",
            "/Game/cplomedia_UltimateMedievalWeapons/WAV/WAV_Catapult34",
            "/Game/cplomedia_UltimateMedievalWeapons/WAV/WAV_Catapult39",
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
    # Low heavy boot-drive air rush for Kick
    "SC_Ashen_Fab_KickWhoosh": (
        0.72, 0.84, 0.92, 1.04,
        [
            "/Game/cplomedia_UltimateMedievalWeapons/WAV/WAV_FlyingArrow011",
            "/Game/cplomedia_UltimateMedievalWeapons/WAV/WAV_FlyingArrow039",
            "/Game/cplomedia_UltimateMedievalWeapons/WAV/WAV_FlyingArrow043",
        ],
    ),
    # Fast crisp air whip for Dodge / Jump
    "SC_Ashen_Fab_DodgeWhoosh": (
        0.92, 1.06, 0.85, 0.98,
        [
            "/Game/cplomedia_UltimateMedievalWeapons/WAV/WAV_FlyingArrow026",
            "/Game/cplomedia_UltimateMedievalWeapons/WAV/WAV_FlyingArrow020",
            "/Game/cplomedia_UltimateMedievalWeapons/WAV/WAV_FlyingArrow003",
        ],
    ),
}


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
    mul_alpha_boost.set_editor_property("const_b", 1.35)
    clamp_alpha = mel.create_material_expression(mat, unreal.MaterialExpressionClamp, 460, 120)
    clamp_alpha.set_editor_property("min_default", 0.0)
    clamp_alpha.set_editor_property("max_default", 0.92)

    # Dual-band emissive boost: dark charcoal wake inner body (0.35x) -> bright gleaming steel outer cutting edge (3.0x)!
    pow_edge = mel.create_material_expression(mat, unreal.MaterialExpressionPower, -320, -40)
    pow_edge.set_editor_property("const_exponent", 3.2)
    lerp_em = mel.create_material_expression(mat, unreal.MaterialExpressionLinearInterpolate, -100, -60)
    lerp_em.set_editor_property("const_a", 0.35)
    lerp_em.set_editor_property("const_b", 3.00)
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
    mix = _build_audio_mix_assets()
    cues = {}
    for name, (pmin, pmax, vmin, vmax, wavs) in CUE_SPECS.items():
        if name == "SC_Ashen_Fab_HitFlesh":
            continue
        cues[name] = _build_sound_cue(name, pmin, pmax, vmin, vmax, wavs, mix["combat"], mix["atten"])
    # Meaty two-layer flesh impacts (wet cut + deep low-end body thump, distinct Light vs Heavy/L3 cleave!)
    flesh_cuts = [
        "/Game/cplomedia_UltimateMedievalWeapons/WAV/WAV_ArrowImpact014",
        "/Game/cplomedia_UltimateMedievalWeapons/WAV/WAV_ArrowImpact016",
        "/Game/cplomedia_UltimateMedievalWeapons/WAV/WAV_ArrowImpact015",
        "/Game/cplomedia_UltimateMedievalWeapons/WAV/WAV_ArrowImpact011",
    ]
    flesh_thumps = [
        "/Game/cplomedia_UltimateMedievalWeapons/WAV/WAV_HittingAShield001",
        "/Game/cplomedia_UltimateMedievalWeapons/WAV/WAV_HittingAShield005",
        "/Game/cplomedia_UltimateMedievalWeapons/WAV/WAV_HittingAShield006",
    ]
    cues["SC_Ashen_Fab_HitFlesh"] = _build_layered_flesh_cue(
        "SC_Ashen_Fab_HitFlesh",
        cut_pitch=(0.76, 0.90), cut_vol=(0.92, 1.04),
        thump_pitch=(0.56, 0.68), thump_vol=(0.45, 0.58),
        cut_wavs=flesh_cuts, thump_wavs=flesh_thumps,
        sound_class=mix["combat"], atten=mix["atten"],
    )
    cues["SC_Ashen_Fab_HitFleshHeavy"] = _build_layered_flesh_cue(
        "SC_Ashen_Fab_HitFleshHeavy",
        cut_pitch=(0.58, 0.72), cut_vol=(1.00, 1.12),
        thump_pitch=(0.44, 0.56), thump_vol=(0.75, 0.90),
        cut_wavs=flesh_cuts, thump_wavs=flesh_thumps,
        sound_class=mix["combat"], atten=mix["atten"],
    )
    da = _build_combat_audio_config(mix, cues)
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
