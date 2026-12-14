"""Data-driven UE 5.9 multi-skeleton IKRig + IKRetargeter batch retargeter.

Works for any skeleton topology (biped, quadruped, boss/creature) defined in
Config/Animation/RigProfiles/<name>.json and driven by a manifest in
Config/Animation/RetargetManifests/<name>.json.

Usage (inside UnrealEditor-Cmd.exe via tools/run_retarget_rig.ps1):
  $env:ASHEN_RETARGET_MANIFEST = "Config/Animation/RetargetManifests/<name>.json"
  UnrealEditor-Cmd.exe AshenSpire.uproject -ExecutePythonScript=tools/ue5_retarget_rig.py -Unattended -NoSplash -NoSound -NullRHI

Pure-Python validation (no UE needed):
  python tools/test_retarget_rig_profiles.py
"""
from __future__ import annotations

import json
import math
import os
import sys
from pathlib import Path

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from ashen_paths import REPO_ROOT, repo_path

PROFILES_DIR = repo_path("Config", "Animation", "RigProfiles")
MANIFESTS_DIR = repo_path("Config", "Animation", "RetargetManifests")


def load_json(path: Path) -> dict:
    with open(path, "r", encoding="utf-8") as f:
        return json.load(f)


def resolve_profile_mesh_path(profile: dict) -> str:
    if profile.get("mesh_path"):
        return str(profile["mesh_path"])
    subdir = str(profile.get("vault_content_subdir", "")).strip("/")
    rel = str(profile.get("mesh_rel_path", "")).lstrip("/")
    if not subdir or not rel:
        raise ValueError(f"Profile '{profile.get('profile_name')}' needs mesh_path or (vault_content_subdir + mesh_rel_path)")
    return f"/Game/{subdir}/{rel}"


def resolve_clip_source_path(clip: dict, src_profile: dict) -> str:
    if clip.get("source_clip_path"):
        return str(clip["source_clip_path"])
    subdir = str(src_profile.get("vault_content_subdir", "")).strip("/")
    rel = str(clip.get("source_clip_rel", "")).lstrip("/")
    if not subdir or not rel:
        raise ValueError(f"Clip '{clip.get('out_name')}' needs source_clip_path or (source_profile.vault_content_subdir + source_clip_rel)")
    return f"/Game/{subdir}/{rel}"


def validate_rig_profile(profile: dict) -> list[str]:
    errs: list[str] = []
    for req in ("profile_name", "topology", "retarget_root", "root_motion_bone", "chains"):
        if not profile.get(req):
            errs.append(f"missing required field '{req}'")
    try:
        resolve_profile_mesh_path(profile)
    except ValueError as e:
        errs.append(str(e))
    chains = profile.get("chains", [])
    if not isinstance(chains, list) or len(chains) == 0:
        errs.append("chains must be a non-empty list")
    else:
        seen = set()
        for idx, ch in enumerate(chains):
            cname = ch.get("name", "")
            if not cname or not ch.get("start") or not ch.get("end"):
                errs.append(f"chain[{idx}] missing name/start/end")
            elif cname in seen:
                errs.append(f"duplicate chain name '{cname}'")
            seen.add(cname)
    return errs


def validate_manifest(manifest: dict, profiles: dict[str, dict]) -> list[str]:
    errs: list[str] = []
    for req in ("manifest_name", "target_profile", "out_package_dir", "report_path", "clips"):
        if not manifest.get(req):
            errs.append(f"missing required field '{req}'")
    tname = manifest.get("target_profile", "")
    if tname not in profiles:
        errs.append(f"unknown target_profile '{tname}'")
        return errs
    tprof = profiles[tname]
    tchains = {c["name"] for c in tprof.get("chains", [])}

    clips = manifest.get("clips", [])
    if not isinstance(clips, list) or len(clips) == 0:
        errs.append("clips must be a non-empty list")
        return errs
    seen_out = set()
    seen_mont = set()
    for idx, clip in enumerate(clips):
        sp_name = clip.get("source_profile", "")
        out_name = clip.get("out_name", "")
        if not out_name:
            errs.append(f"clip[{idx}] missing out_name")
        elif out_name in seen_out:
            errs.append(f"duplicate clip out_name '{out_name}'")
        seen_out.add(out_name)

        if sp_name not in profiles:
            errs.append(f"clip[{idx}] '{out_name}' unknown source_profile '{sp_name}'")
            continue
        sprof = profiles[sp_name]
        if sprof.get("topology") != tprof.get("topology"):
            errs.append(f"clip[{idx}] topology mismatch: {sprof.get('topology')} != {tprof.get('topology')}")
        schains = {c["name"] for c in sprof.get("chains", [])}
        overlap = tchains & schains
        if len(overlap) < 3:
            errs.append(f"clip[{idx}] '{sp_name}' -> '{tname}' shares too few chains ({sorted(overlap)})")
        try:
            resolve_clip_source_path(clip, sprof)
        except ValueError as e:
            errs.append(str(e))
        mont = clip.get("montage")
        if mont is not None:
            mname = mont.get("name", "")
            if not mname:
                errs.append(f"clip[{idx}] '{out_name}' montage missing name")
            elif mname in seen_mont:
                errs.append(f"duplicate montage name '{mname}'")
            seen_mont.add(mname)
    return errs


def _run_ue5_retarget(manifest_path: Path) -> None:
    import unreal

    eal = unreal.EditorAssetLibrary
    at = unreal.AssetToolsHelpers.get_asset_tools()

    profiles = {p.stem: load_json(p) for p in PROFILES_DIR.glob("*.json")}
    for pname, prof in profiles.items():
        perrs = validate_rig_profile(prof)
        if perrs:
            raise RuntimeError(f"[RETARGET_RIG] Invalid rig profile '{pname}': {perrs}")

    manifest = load_json(manifest_path)
    merrs = validate_manifest(manifest, profiles)
    if merrs:
        raise RuntimeError(f"[RETARGET_RIG] Invalid manifest '{manifest_path.name}': {merrs}")

    # Fail before any asset is written if a clip needs C++ that is not in this build.
    coil_clips = [c["out_name"] for c in manifest["clips"] if c.get("coil_windup")]
    anim_builder = getattr(unreal, "AshenEnemyAnimBuilder", None)
    if coil_clips and (anim_builder is None or not hasattr(anim_builder, "prepend_quadruped_coil_windup")):
        raise RuntimeError(
            f"[RETARGET_RIG] Clips {coil_clips} ask for coil_windup, but "
            "UAshenEnemyAnimBuilder::PrependQuadrupedCoilWindup is not in this build "
            "(parked with the Ash Hound on branch a4/ash-hound)."
        )

    tprof = profiles[manifest["target_profile"]]
    out_pkg = manifest["out_package_dir"].rstrip("/")
    temp_rig_pkg = f"{out_pkg}/_TempRigs"
    target_mesh_path = resolve_profile_mesh_path(tprof)
    target_skm = unreal.load_asset(target_mesh_path)
    if not isinstance(target_skm, unreal.SkeletalMesh) or not target_skm.skeleton:
        raise RuntimeError(f"[RETARGET_RIG] Missing target SkeletalMesh/Skeleton: {target_mesh_path}")
    target_skel = target_skm.skeleton

    def build_ikrig(rig_name: str, skm, prof: dict, is_target: bool):
        pkg = f"{temp_rig_pkg}/{rig_name}"
        if eal.does_asset_exist(pkg):
            eal.delete_asset(pkg)
        eal.make_directory(temp_rig_pkg)
        rig = at.create_asset(rig_name, temp_rig_pkg, unreal.IKRigDefinition, unreal.IKRigDefinitionFactory())
        ctrl = unreal.IKRigController.get_controller(rig)
        ctrl.set_skeletal_mesh(skm)

        rroot = prof["retarget_root"]
        if not ctrl.set_retarget_root(rroot):
            raise RuntimeError(f"[{rig_name}] Failed set_retarget_root('{rroot}')")
        rm_bone = prof["root_motion_bone"]
        if hasattr(ctrl, "set_root_motion_bone"):
            ctrl.set_root_motion_bone(rm_bone)

        solver_idx = -1
        want_fbik = is_target and any(ch.get("ik_goal") for ch in prof["chains"])
        if want_fbik:
            stypes = ctrl.get_solver_types() if hasattr(ctrl, "get_solver_types") else []
            fbik_type = next((s for s in stypes if "FullBodyIK" in str(s) or "FBIK" in str(s)), None)
            if fbik_type is None:
                raise RuntimeError(f"[{rig_name}] FullBodyIK solver unavailable: {stypes}")
            solver_idx = ctrl.add_solver(fbik_type)
            ctrl.set_root_bone(prof.get("fbik_root_bone", rroot), solver_idx)

        for ch in prof["chains"]:
            goal_str = ""
            if want_fbik and ch.get("ik_goal"):
                g_created = ctrl.add_new_goal(ch["ik_goal"], ch["end"])
                ctrl.connect_goal_to_solver(g_created, solver_idx)
                goal_str = str(g_created)
            if not ctrl.add_retarget_chain(ch["name"], ch["start"], ch["end"], goal_str):
                raise RuntimeError(f"[{rig_name}] Failed add_retarget_chain({ch})")

        if want_fbik and solver_idx >= 0:
            for sb in prof.get("fbik_stiff_bones", []):
                ctrl.add_bone_setting(sb, solver_idx)
                bs = ctrl.get_bone_settings(sb, solver_idx)
                if bs and hasattr(bs, "rotation_stiffness"):
                    bs.set_editor_property("rotation_stiffness", 0.95)
                    bs.set_editor_property("position_stiffness", 0.95)

        eal.save_loaded_asset(rig, only_if_is_dirty=False)
        unreal.log(f"[RETARGET_RIG] Built {rig_name}: root={rroot} rm={rm_bone} chains={len(prof['chains'])} fbik={want_fbik}")
        return rig

    def build_retargeter(rtg_name: str, src_rig, dst_rig, sprof: dict, dprof: dict):
        pkg = f"{temp_rig_pkg}/{rtg_name}"
        if eal.does_asset_exist(pkg):
            eal.delete_asset(pkg)
        eal.make_directory(temp_rig_pkg)
        rtg = at.create_asset(rtg_name, temp_rig_pkg, unreal.IKRetargeter, unreal.IKRetargetFactory())
        ctrl = unreal.IKRetargeterController.get_controller(rtg)
        if hasattr(ctrl, "remove_all_ops"):
            ctrl.remove_all_ops()
        ctrl.set_ik_rig(unreal.RetargetSourceOrTarget.SOURCE, src_rig)
        ctrl.set_ik_rig(unreal.RetargetSourceOrTarget.TARGET, dst_rig)
        ctrl.add_default_ops()
        ctrl.assign_ik_rig_to_all_ops(unreal.RetargetSourceOrTarget.SOURCE, src_rig)
        ctrl.assign_ik_rig_to_all_ops(unreal.RetargetSourceOrTarget.TARGET, dst_rig)
        ctrl.auto_map_chains(unreal.AutoMapChainType.EXACT, True)
        for i in range(ctrl.get_num_retarget_ops()):
            try:
                ctrl.run_op_initial_setup(i)
            except Exception:
                pass
        ctrl.auto_align_all_bones(unreal.RetargetSourceOrTarget.TARGET)

        ident_q = unreal.Quat(0.0, 0.0, 0.0, 1.0)
        for b_reset in dprof.get("reset_pose_bones_after_align", []):
            try:
                ctrl.set_rotation_offset_for_retarget_pose_bone(b_reset, ident_q, unreal.RetargetSourceOrTarget.TARGET)
            except Exception:
                pass

        # Match open-mouth source bind pose onto closed-mouth target jaw hinge automatically
        s_jaw = sprof.get("jaw_hinge") or {}
        d_jaw = dprof.get("jaw_hinge") or {}
        delta_open = float(s_jaw.get("bind_open_deg", 0.0)) - float(d_jaw.get("bind_open_deg", 0.0))
        if abs(delta_open) > 1.0 and d_jaw.get("bone") and d_jaw.get("tip_local_vec"):
            vx, vy, vz = [float(v) for v in d_jaw["tip_local_vec"]]
            v_tip = unreal.Vector(vx, vy, vz)
            q_pos = unreal.Rotator(+abs(delta_open), 0.0, 0.0).quaternion()
            q_neg = unreal.Rotator(-abs(delta_open), 0.0, 0.0).quaternion()
            axis = str(d_jaw.get("down_axis", "y")).lower()
            v_pos = unreal.MathLibrary.quat_rotate_vector(q_pos, v_tip)
            v_neg = unreal.MathLibrary.quat_rotate_vector(q_neg, v_tip)
            c_pos = getattr(v_pos, axis)
            c_neg = getattr(v_neg, axis)
            want_open = delta_open > 0.0
            q_jaw = (q_pos if c_pos > c_neg else q_neg) if want_open else (q_neg if c_pos > c_neg else q_pos)
            ctrl.set_rotation_offset_for_retarget_pose_bone(d_jaw["bone"], q_jaw, unreal.RetargetSourceOrTarget.TARGET)
            unreal.log(f"[RETARGET_RIG] Aligned jaw '{d_jaw['bone']}' delta_open={delta_open:+.1f}deg")

        eal.save_loaded_asset(rtg, only_if_is_dirty=False)
        return rtg

    # Build target rig + one source rig/retargeter per source_profile used in manifest
    retarget_cache = {}
    retargeted_seqs = {}
    report = {}
    try:
        target_rig = build_ikrig(f"IK_{tprof['profile_name']}_Target", target_skm, tprof, is_target=True)
        eal.make_directory(out_pkg)
        force_lock_inplace = bool(tprof.get("force_root_lock_for_inplace", True))

        for clip in manifest["clips"]:
            sp_name = clip["source_profile"]
            sprof = profiles[sp_name]
            if sp_name not in retarget_cache:
                src_mesh_path = resolve_profile_mesh_path(sprof)
                src_skm = unreal.load_asset(src_mesh_path)
                if not isinstance(src_skm, unreal.SkeletalMesh):
                    raise RuntimeError(f"[RETARGET_RIG] Missing staged source SkeletalMesh: {src_mesh_path}")
                src_rig = build_ikrig(f"IK_{sp_name}_Source", src_skm, sprof, is_target=False)
                rtg = build_retargeter(f"RTG_{sp_name}_To_{tprof['profile_name']}", src_rig, target_rig, sprof, tprof)
                retarget_cache[sp_name] = (src_skm, rtg)

            src_skm, rtg = retarget_cache[sp_name]
            src_clip_pkg = resolve_clip_source_path(clip, sprof)
            ad = eal.find_asset_data(src_clip_pkg)
            if not ad or not ad.is_valid():
                raise RuntimeError(f"[RETARGET_RIG] Missing source clip: {src_clip_pkg}")

            out_name = clip["out_name"]
            out_asset_pkg = f"{out_pkg}/{out_name}"
            if eal.does_asset_exist(out_asset_pkg):
                eal.delete_asset(out_asset_pkg)
            stage_dir = f"{out_pkg}/_RetargetTmp"
            if eal.does_directory_exist(stage_dir):
                eal.delete_directory(stage_dir)
            eal.make_directory(stage_dir)

            res = unreal.IKRetargetBatchOperation.duplicate_and_retarget(
                assets_to_retarget=[ad],
                source_mesh=src_skm,
                target_mesh=target_skm,
                ik_retarget_asset=rtg,
                search="",
                replace="",
                prefix="",
                suffix="",
                target_path=stage_dir,
                use_source_path=False,
                include_referenced_assets=False,
                overwrite_existing_files=True,
            )
            if not res:
                raise RuntimeError(f"[RETARGET_RIG] Batch retarget returned empty for {src_clip_pkg}")
            gen_pkg = str(res[0].package_name)
            if not eal.rename_asset(gen_pkg, out_asset_pkg):
                raise RuntimeError(f"[RETARGET_RIG] Failed renaming {gen_pkg} -> {out_asset_pkg}")
            eal.delete_directory(stage_dir)

            seq = unreal.load_asset(out_asset_pkg)
            if not isinstance(seq, unreal.AnimSequence) or seq.get_skeleton() != target_skel:
                raise RuntimeError(f"[RETARGET_RIG] Retargeted AnimSequence invalid or wrong skeleton: {out_asset_pkg}")
            want_rm = bool(clip.get("enable_root_motion", False))
            seq.set_editor_property("retarget_source_asset", target_skm)
            seq.set_editor_property("enable_root_motion", want_rm)
            seq.set_editor_property("force_root_lock", (not want_rm) and force_lock_inplace)
            seq.set_editor_property("root_motion_root_lock", unreal.RootMotionRootLock.ANIM_FIRST_FRAME)
            eal.save_loaded_asset(seq, only_if_is_dirty=False)

            coil = clip.get("coil_windup")
            if coil:
                jaw_bone = (tprof.get("jaw_hinge") or {}).get("bone", "")
                ok_coil = anim_builder.prepend_quadruped_coil_windup(
                    seq,
                    tprof["root_motion_bone"],
                    tprof["retarget_root"],
                    jaw_bone,
                    float(coil.get("coil_sec", 0.42)),
                    float(coil.get("pelvis_drop_cm", 16.0)),
                    float(coil.get("pelvis_pull_back_cm", 12.0)),
                    float(coil.get("root_motion_scale", 1.0)),
                    float(coil.get("min_forward_lunge_cm", 0.0)),
                )
                if not ok_coil:
                    raise RuntimeError(f"[RETARGET_RIG] prepend_quadruped_coil_windup failed on {out_name}")

            retargeted_seqs[out_name] = (seq, clip)

        # Audit all retargeted clips & compute data-driven montage phase timings
        audit = tprof.get("audit") or {}
        pelvis_b = audit.get("pelvis_bone", tprof["retarget_root"])
        head_b = audit.get("head_bone", "head")
        strike_b = audit.get("strike_bone", head_b)
        paw_bones = list(audit.get("front_paws", [])) + list(audit.get("rear_paws", []))
        min_pz_gate = float(audit.get("min_pelvis_z_cm", 20.0))
        min_hz_gate = float(audit.get("min_head_z_cm", 15.0))
        min_paw_gate = float(audit.get("min_paw_z_cm", -15.0))

        actor_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
        actor = actor_sub.spawn_actor_from_class(unreal.SkeletalMeshActor, unreal.Vector(0, 0, 0), unreal.Rotator(0, 0, 0))
        builder = unreal.AshenPillar2AssetBuilder
        montage_specs = []
        try:
            comp = actor.skeletal_mesh_component
            comp.set_skeletal_mesh_asset(target_skm)
            for out_name, (seq, clip) in retargeted_seqs.items():
                dur = float(seq.get_play_length())
                rm = bool(seq.get_editor_property("enable_root_motion"))
                t0 = unreal.AnimationLibrary.extract_root_track_transform(seq, 0.0).translation
                t1 = unreal.AnimationLibrary.extract_root_track_transform(seq, dur).translation
                dx, dy, dz = float(t1.x - t0.x), float(t1.y - t0.y), float(t1.z - t0.z)
                root_disp_cm = round(math.sqrt(dx * dx + dy * dy + dz * dz), 2)

                min_pz, min_hz, min_paw = 9999.0, 9999.0, 9999.0
                for sf in (0.05, 0.25, 0.50, 0.75, 0.95):
                    builder.pose_skeletal_mesh_at_time(comp, seq, dur * sf)
                    min_pz = min(min_pz, float(comp.get_socket_transform(pelvis_b, unreal.RelativeTransformSpace.RTS_COMPONENT).translation.z))
                    min_hz = min(min_hz, float(comp.get_socket_transform(head_b, unreal.RelativeTransformSpace.RTS_COMPONENT).translation.z))
                    for pb in paw_bones:
                        min_paw = min(min_paw, float(comp.get_socket_transform(pb, unreal.RelativeTransformSpace.RTS_COMPONENT).translation.z))

                if not clip.get("skip_standing_ground_gate", False):
                    if min_pz < min_pz_gate or min_hz < min_hz_gate or (paw_bones and min_paw < min_paw_gate):
                        raise RuntimeError(
                            f"[RETARGET_RIG] GROUNDED_GATE_FAIL {out_name}: pelvis={min_pz:.1f} (<{min_pz_gate}) "
                            f"head={min_hz:.1f} (<{min_hz_gate}) paw={min_paw:.1f} (<{min_paw_gate})"
                        )

                entry = {
                    "source_profile": clip["source_profile"],
                    "duration_s": round(dur, 4),
                    "enable_root_motion": rm,
                    "root_disp_cm": root_disp_cm,
                    "root_vec_cm": [round(dx, 2), round(dy, 2), round(dz, 2)],
                    "min_z_cm": {"pelvis": round(min_pz, 1), "head": round(min_hz, 1), "min_paw": round(min_paw, 1) if paw_bones else 0.0},
                }

                mont = clip.get("montage")
                if mont:
                    is_atk = bool(mont.get("is_attack", False))
                    if is_atk:
                        steps = max(20, int(round(dur / 0.025)))
                        dt = dur / float(steps)
                        pts, times = [], []
                        for i in range(steps + 1):
                            tk = min(dur, i * dt)
                            builder.pose_skeletal_mesh_at_time(comp, seq, tk)
                            pt = comp.get_socket_transform(strike_b, unreal.RelativeTransformSpace.RTS_COMPONENT).translation
                            pts.append((float(pt.x), float(pt.y), float(pt.z)))
                            times.append(tk)
                        speeds = []
                        for i in range(len(pts) - 1):
                            spd = math.dist(pts[i], pts[i + 1]) / max(1e-4, dt)
                            speeds.append((0.5 * (times[i] + times[i + 1]), spd))
                        cands = [s for s in speeds if 0.12 * dur <= s[0] <= 0.78 * dur] or speeds
                        peak_t, peak_spd = max(cands, key=lambda x: x[1])
                        thresh = peak_spd * 0.45
                        pidx = next(idx for idx, s in enumerate(speeds) if s[0] == peak_t)
                        a0, a1 = pidx, pidx
                        while a0 > 0 and speeds[a0 - 1][1] >= thresh:
                            a0 -= 1
                        while a1 + 1 < len(speeds) and speeds[a1 + 1][1] >= thresh:
                            a1 += 1
                        active_start = float(mont["windup_end_s"]) if "windup_end_s" in mont else max(0.14, min(dur * 0.55, round(speeds[a0][0], 3)))
                        active_end = float(mont["active_end_s"]) if "active_end_s" in mont else min(dur - 0.08, round(max(active_start + 0.12, speeds[a1][0] + dt), 3))
                        rec_end = min(dur, round(max(active_end + 0.12, dur), 3))
                        entry.update({
                            "peak_strike_speed_cms": round(peak_spd, 1),
                            "peak_strike_time_s": round(peak_t, 3),
                            "active_window_s": [active_start, active_end],
                        })
                        montage_specs.append({
                            "name": mont["name"],
                            "clip": f"{out_pkg}/{out_name}",
                            "is_attack": True,
                            "motion_warp_windup": bool(mont.get("motion_warp_windup", False)),
                            "windup_end_s": active_start,
                            "active_end_s": active_end,
                            "recovery_end_s": rec_end,
                            "blend_in_s": float(mont.get("blend_in_s", 0.10)),
                            "blend_out_s": float(mont.get("blend_out_s", 0.22)),
                        })
                    else:
                        montage_specs.append({
                            "name": mont["name"],
                            "clip": f"{out_pkg}/{out_name}",
                            "is_attack": False,
                            "motion_warp_windup": False,
                            "windup_end_s": 0.0,
                            "active_end_s": 0.0,
                            "recovery_end_s": 0.0,
                            "blend_in_s": float(mont.get("blend_in_s", 0.08)),
                            "blend_out_s": float(mont.get("blend_out_s", 0.18)),
                        })
                report[out_name] = entry
                unreal.log(f"[RETARGET_RIG] {out_name:30s} dur={dur:.3f}s rm={str(rm):5s} root={root_disp_cm:5.1f}cm minZ={entry['min_z_cm']}")
        finally:
            actor_sub.destroy_actor(actor)

        report_out = repo_path(*Path(manifest["report_path"]).parts)
        report_out.parent.mkdir(parents=True, exist_ok=True)
        report_out.write_text(json.dumps(report, indent=2), encoding="utf-8")

        if manifest.get("timings_config_path") and montage_specs:
            timings_out = repo_path(*Path(manifest["timings_config_path"]).parts)
            timings_out.parent.mkdir(parents=True, exist_ok=True)
            timings_out.write_text(
                json.dumps(
                    {
                        "$schema_note": f"Machine-generated by tools/ue5_retarget_rig.py from {manifest['manifest_name']}.",
                        "montages": montage_specs,
                    },
                    indent=2,
                ),
                encoding="utf-8",
            )
            unreal.log(f"[RETARGET_RIG] Wrote {len(montage_specs)} montage specs -> {timings_out}")
    finally:
        if eal.does_directory_exist(temp_rig_pkg):
            eal.delete_directory(temp_rig_pkg)

    unreal.log(f"RETARGET_RIG_ALL_OK manifest={manifest['manifest_name']} clips={len(retargeted_seqs)}")


def main() -> None:
    manifest_env = os.environ.get("ASHEN_RETARGET_MANIFEST", "").strip()
    if not manifest_env:
        raise RuntimeError("Set ASHEN_RETARGET_MANIFEST to a RetargetManifest JSON path (repo-relative or absolute).")
    mp = Path(manifest_env)
    if not mp.is_absolute():
        mp = REPO_ROOT / mp
    if not mp.is_file():
        raise RuntimeError(f"Manifest not found: {mp}")
    _run_ue5_retarget(mp)


if __name__ == "__main__":
    main()
