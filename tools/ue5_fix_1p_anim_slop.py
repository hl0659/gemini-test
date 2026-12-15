"""Fix the 5 Player 1P animation slop-gate FAILs cleanly in UE AnimSequence bone curves.

Targets (all 30 fps SK_Ashen_MetaHuman 1P clips; preserves Hayden-approved combo timing & feel):
  1. A_John_1P_Kruber_L3_Overhead (arming_sword_1p/L3 + john_1p_other):
     Removes the Gram-Schmidt wrist singularity flip on hand_r + lowerarm_twist_01/02_r during
     Recovery (keys 13..18, t=0.433..0.600s) via shortest-arc SLERP. Windup/Active untouched.
  2. A_John_1P_Exouch_Push (arming_sword_1p/Push):
     Unwraps +/-115 deg forearm twist branch-cut flips on lowerarm_twist_01/02_l (keys 8..13)
     and lowerarm_twist_01/02_r (keys 0..5, 12..18), and redistributes hand_r / hand_l windup
     and recovery arcs smoothly through their original front-swing midpoints. Flat-blade shove
     hold (keys 5..12) stays intact.
  3. A_John_1P_Exouch_L3_SweepRL (arming_sword_1p/H1):
     Smooths isolated rotation spikes on hand_r (keys 5..13), lowerarm_r (keys 10..16), and
     upperarm_r (keys 21..27), and rolls hand_r around the weapon_r_socket blade axis (+Z)
     earlier across windup-apex into active entry (keys 2..16) so active frame 22 enters with
     leading edge aligned instead of edge-up (idempotent: measures current roll at key 11).
  4. A_John_1P_Exouch_H3_HeavySweepLR (arming_sword_1p/H2):
     Smooths the isolated Recovery-entry kink on lowerarm_r (keys 21..28), plus light margin
     smoothing on hand_r (keys 22..28) and upperarm_r (keys 6..9).

Usage (headless):
  UnrealEditor-Cmd.exe AshenSpire.uproject -ExecutePythonScript=tools/ue5_fix_1p_anim_slop.py ^
    -Unattended -NoSplash -NoSound -NullRHI
"""
from __future__ import annotations

import json
import math
import os
import sys
import traceback
from typing import Sequence

import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from ashen_paths import repo_path  # noqa: E402

MESH_PATH = "/Game/MetaHumans/JohnAshenSpire/MHC_JohnAshenSpire_Body"
L3_PKG = "/Game/Art/Animations/JohnAshenSpire/FirstPerson/A_John_1P_Kruber_L3_Overhead"
PUSH_PKG = "/Game/Art/Animations/JohnAshenSpire/FirstPerson/A_John_1P_Exouch_Push"
H1_PKG = "/Game/Art/Animations/JohnAshenSpire/FirstPerson/A_John_1P_Exouch_L3_SweepRL"
H2_PKG = "/Game/Art/Animations/JohnAshenSpire/FirstPerson/A_John_1P_Exouch_H3_HeavySweepLR"
REPORT_PATH = repo_path("Saved", "QA", "AnimSlop", "fix_1p_anim_slop_report.json")

Quat = tuple[float, float, float, float]
Vec3 = tuple[float, float, float]


def _qdot(a: Quat, b: Quat) -> float:
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2] + a[3] * b[3]


def _qneg(q: Quat) -> Quat:
    return (-q[0], -q[1], -q[2], -q[3])


def _qnorm(q: Quat) -> Quat:
    n = math.sqrt(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3])
    if n < 1e-12:
        return (0.0, 0.0, 0.0, 1.0)
    return (q[0] / n, q[1] / n, q[2] / n, q[3] / n)


def _qmul(a: Quat, b: Quat) -> Quat:
    x1, y1, z1, w1 = a
    x2, y2, z2, w2 = b
    return _qnorm((
        w1 * x2 + x1 * w2 + y1 * z2 - z1 * y2,
        w1 * y2 - x1 * z2 + y1 * w2 + z1 * x2,
        w1 * z2 + x1 * y2 - y1 * x2 + z1 * w2,
        w1 * w2 - x1 * x2 - y1 * y2 - z1 * z2,
    ))


def _vdot(a: Vec3, b: Vec3) -> float:
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]


def _vcross(a: Vec3, b: Vec3) -> Vec3:
    return (
        a[1] * b[2] - a[2] * b[1],
        a[2] * b[0] - a[0] * b[2],
        a[0] * b[1] - a[1] * b[0],
    )


def _vnorm(v: Vec3) -> Vec3:
    n = math.sqrt(_vdot(v, v))
    if n < 1e-12:
        return (0.0, 0.0, 1.0)
    return (v[0] / n, v[1] / n, v[2] / n)


def _qrot(q: Quat, v: Vec3) -> Vec3:
    u = (q[0], q[1], q[2])
    w = q[3]
    uv = _vcross(u, v)
    t = (uv[0] + w * v[0], uv[1] + w * v[1], uv[2] + w * v[2])
    u2 = _vcross(u, t)
    return (v[0] + 2.0 * u2[0], v[1] + 2.0 * u2[1], v[2] + 2.0 * u2[2])


def _qangle_deg(a: Quat, b: Quat) -> float:
    d = abs(_qdot(_qnorm(a), _qnorm(b)))
    return math.degrees(2.0 * math.acos(min(1.0, max(-1.0, d))))


def _qunwrap(qs: Sequence[Quat]) -> list[Quat]:
    out = [_qnorm(q) for q in qs]
    for i in range(1, len(out)):
        if _qdot(out[i - 1], out[i]) < 0.0:
            out[i] = _qneg(out[i])
    return out


def _qslerp(q0: Quat, q1: Quat, t: float) -> Quat:
    q0, q1 = _qnorm(q0), _qnorm(q1)
    d = _qdot(q0, q1)
    if d < 0.0:
        q1 = _qneg(q1)
        d = -d
    d = min(1.0, max(-1.0, d))
    if d > 0.99995:
        return _qnorm(tuple((1.0 - t) * a + t * b for a, b in zip(q0, q1)))  # type: ignore[return-value]
    theta = math.acos(d)
    s = math.sin(theta)
    w0 = math.sin((1.0 - t) * theta) / s
    w1 = math.sin(t * theta) / s
    return _qnorm(tuple(w0 * a + w1 * b for a, b in zip(q0, q1)))  # type: ignore[return-value]


def _q_axis_angle(axis: Vec3, angle_rad: float) -> Quat:
    a = _vnorm(axis)
    h = 0.5 * angle_rad
    s = math.sin(h)
    return (a[0] * s, a[1] * s, a[2] * s, math.cos(h))


def _slerp_span(qs: Sequence[Quat], k0: int, k1: int, ease: str = "linear") -> list[Quat]:
    out = _qunwrap(qs)
    qa, qb = out[k0], out[k1]
    if _qdot(qa, qb) < 0.0:
        qb = _qneg(qb)
    span = k1 - k0
    for k in range(k0 + 1, k1):
        u = (k - k0) / span
        if ease == "smoothstep":
            u = u * u * (3.0 - 2.0 * u)
        elif ease == "soft":
            ss = u * u * (3.0 - 2.0 * u)
            u = 0.7 * u + 0.3 * ss
        out[k] = _qslerp(qa, qb, u)
    return _qunwrap(out)


def _slerp_through_mid(qs: Sequence[Quat], k0: int, km: int, k1: int) -> list[Quat]:
    """Constant-angular-speed SLERP from k0 -> km -> k1 preserving the exact hemisphere of km."""
    out = _qunwrap(qs)
    qa, qm, qb = out[k0], out[km], out[k1]
    if _qdot(qa, qm) < 0.0:
        qm = _qneg(qm)
    if _qdot(qm, qb) < 0.0:
        qb = _qneg(qb)
    d1 = _qangle_deg(qa, qm)
    d2 = _qangle_deg(qm, qb)
    tot = max(d1 + d2, 1e-6)
    frac_m = d1 / tot
    span = k1 - k0
    for k in range(k0 + 1, k1):
        u = (k - k0) / span
        if u <= frac_m:
            out[k] = _qslerp(qa, qm, u / max(frac_m, 1e-6))
        else:
            out[k] = _qslerp(qm, qb, (u - frac_m) / max(1.0 - frac_m, 1e-6))
    return _qunwrap(out)


def _smooth_window_geodesic(qs: Sequence[Quat], k0: int, k1: int, passes: int = 2, alpha: float = 0.5) -> list[Quat]:
    out = _qunwrap(qs)
    n = len(out)
    lo = max(1, k0)
    hi = min(n - 2, k1)
    for _ in range(passes):
        nxt = list(out)
        for k in range(lo, hi + 1):
            mid = _qslerp(out[k - 1], out[k + 1], 0.5)
            nxt[k] = _qslerp(out[k], mid, alpha)
        out = _qunwrap(nxt)
    return out


def _max_step_deg(qs: Sequence[Quat]) -> float:
    return max(_qangle_deg(qs[i], qs[i + 1]) for i in range(len(qs) - 1))


def _read_track(seq: unreal.AnimSequence, dm, bone_name: str):
    n_keys = int(dm.get_number_of_keys())
    fr = dm.get_frame_rate()
    fps_val = float(fr.numerator) / float(fr.denominator)
    play_len = float(seq.get_play_length())
    opts = unreal.AnimPoseEvaluationOptions()
    opts.set_editor_property("extract_root_motion", False)
    opts.set_editor_property("incorporate_root_motion_into_pose", False)
    bn = unreal.Name(bone_name)
    pos_keys = []
    rot_tuples: list[Quat] = []
    scale_keys = []
    for k in range(n_keys):
        t = min(k / fps_val, play_len)
        pose = unreal.AnimPoseExtensions.get_anim_pose_at_time(seq, t, opts)
        tf = unreal.AnimPoseExtensions.get_bone_pose(pose, bn, unreal.AnimPoseSpaces.LOCAL)
        pos_keys.append(tf.translation)
        q = tf.rotation
        rot_tuples.append((float(q.x), float(q.y), float(q.z), float(q.w)))
        scale_keys.append(tf.scale3d)
    return pos_keys, _qunwrap(rot_tuples), scale_keys


def _apply_tracks(seq: unreal.AnimSequence, edits: dict[str, list[Quat]], label: str) -> dict:
    ctrl = seq.controller
    dm = ctrl.get_model_interface()
    n_keys = int(dm.get_number_of_keys())
    stats = {"pkg": seq.get_path_name(), "num_keys": n_keys, "bones": {}}

    # Read unmodified tracks BEFORE opening bracket
    orig_tracks = {bname: _read_track(seq, dm, bname) for bname in edits}

    seq.modify()
    ctrl.open_bracket(f"Fix 1P anim slop ({label})", False)
    try:
        for bname, new_rot in edits.items():
            pos_keys, old_rot, scale_keys = orig_tracks[bname]
            if len(new_rot) != len(old_rot):
                raise RuntimeError(f"{label}/{bname}: key count mismatch {len(new_rot)} != {len(old_rot)}")
            new_rot = _qunwrap(new_rot)
            old_max = _max_step_deg(old_rot)
            new_max = _max_step_deg(new_rot)
            ue_rots = [unreal.Quat(float(q[0]), float(q[1]), float(q[2]), float(q[3])) for q in new_rot]
            ok = ctrl.set_bone_track_keys(unreal.Name(bname), pos_keys, ue_rots, scale_keys, False)
            if not ok:
                raise RuntimeError(f"{label}/{bname}: set_bone_track_keys returned False")
            stats["bones"][bname] = {"native_max_step_before_deg": round(old_max, 2), "native_max_step_after_deg": round(new_max, 2)}
    finally:
        ctrl.close_bracket(False)

    if not unreal.EditorAssetLibrary.save_loaded_asset(seq, only_if_is_dirty=False):
        raise RuntimeError(f"Failed saving {seq.get_path_name()}")
    unreal.log(f"[FIX_1P_SLOP] saved {label}: {json.dumps(stats['bones'])}")
    return stats


def _load_seq(pkg: str) -> unreal.AnimSequence:
    seq = unreal.EditorAssetLibrary.load_asset(pkg)
    if not isinstance(seq, unreal.AnimSequence):
        raise RuntimeError(f"Missing AnimSequence: {pkg}")
    return seq


def _measure_h1_edge_angle_at_f22(mesh: unreal.SkeletalMesh, seq: unreal.AnimSequence) -> float:
    """Measure H1 blade_edge angle vs tip velocity at t=0.3820s (active frame 22) for idempotency."""
    actor_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    actor = actor_sub.spawn_actor_from_class(
        unreal.SkeletalMeshActor, unreal.Vector(-9.0, 0.0, -163.0), unreal.Rotator(0.0, 0.0, 0.0)
    )
    try:
        comp = actor.skeletal_mesh_component
        comp.set_skeletal_mesh_asset(mesh)
        comp.set_world_location_and_rotation(
            unreal.Vector(-9.0, 0.0, -163.0), unreal.Rotator(0.0, 0.0, -90.0), False, True
        )
        builder = unreal.AshenPillar2AssetBuilder
        blade_len = 82.0

        def sample(t: float):
            builder.pose_skeletal_mesh_at_time(comp, seq, t)
            st = comp.get_socket_transform("weapon_r_socket", unreal.RelativeTransformSpace.RTS_WORLD)
            u = st.rotation.get_axis_z()
            e = st.rotation.get_axis_x()
            f = st.rotation.get_axis_y()
            tip = (
                float(st.translation.x) + float(u.x) * blade_len,
                float(st.translation.y) + float(u.y) * blade_len,
                float(st.translation.z) + float(u.z) * blade_len,
            )
            return tip, (float(e.x), float(e.y), float(e.z)), (float(f.x), float(f.y), float(f.z))

        tip_prev, _, _ = sample(0.3175)
        _, ed, fl = sample(0.3820)
        tip_next, _, _ = sample(0.4466)
        vel = (
            (tip_next[0] - tip_prev[0]) * 30.0,
            (tip_next[1] - tip_prev[1]) * 30.0,
            (tip_next[2] - tip_prev[2]) * 30.0,
        )
        return math.degrees(math.atan2(abs(_vdot(vel, fl)), abs(_vdot(vel, ed))))
    finally:
        actor_sub.destroy_actor(actor)


def main() -> None:
    mesh = unreal.EditorAssetLibrary.load_asset(MESH_PATH)
    if not isinstance(mesh, unreal.SkeletalMesh):
        raise RuntimeError(f"Missing SkeletalMesh: {MESH_PATH}")
    sock = mesh.find_socket("weapon_r_socket")
    if sock is None:
        raise RuntimeError("Missing weapon_r_socket on MHC_JohnAshenSpire_Body")
    sq = sock.relative_rotation.quaternion()
    sock_q = (float(sq.x), float(sq.y), float(sq.z), float(sq.w))
    blade_axis_in_hand = _vnorm(_qrot(sock_q, (0.0, 0.0, 1.0)))

    report = {}

    # 1. L3 (A_John_1P_Kruber_L3_Overhead, 22 keys @ 30fps)
    seq_l3 = _load_seq(L3_PKG)
    dm_l3 = seq_l3.controller.get_model_interface()
    if int(dm_l3.get_number_of_keys()) != 22:
        raise RuntimeError(f"Unexpected L3 key count: {dm_l3.get_number_of_keys()}")
    _, l3_hr, _ = _read_track(seq_l3, dm_l3, "hand_r")
    _, l3_t1r, _ = _read_track(seq_l3, dm_l3, "lowerarm_twist_01_r")
    _, l3_t2r, _ = _read_track(seq_l3, dm_l3, "lowerarm_twist_02_r")
    report["L3"] = _apply_tracks(seq_l3, {
        "hand_r": _slerp_span(l3_hr, 13, 18, ease="soft"),
        "lowerarm_twist_01_r": _slerp_span(l3_t1r, 13, 18, ease="soft"),
        "lowerarm_twist_02_r": _slerp_span(l3_t2r, 13, 18, ease="soft"),
    }, "L3")

    # 2. Push (A_John_1P_Exouch_Push, 19 keys @ 30fps)
    seq_push = _load_seq(PUSH_PKG)
    dm_push = seq_push.controller.get_model_interface()
    if int(dm_push.get_number_of_keys()) != 19:
        raise RuntimeError(f"Unexpected Push key count: {dm_push.get_number_of_keys()}")
    _, p_hr, _ = _read_track(seq_push, dm_push, "hand_r")
    _, p_t1r, _ = _read_track(seq_push, dm_push, "lowerarm_twist_01_r")
    _, p_t2r, _ = _read_track(seq_push, dm_push, "lowerarm_twist_02_r")
    _, p_hl, _ = _read_track(seq_push, dm_push, "hand_l")
    _, p_t1l, _ = _read_track(seq_push, dm_push, "lowerarm_twist_01_l")
    _, p_t2l, _ = _read_track(seq_push, dm_push, "lowerarm_twist_02_l")

    hr_fix = _slerp_through_mid(p_hr, 0, 2, 5)
    hr_fix = _slerp_through_mid(hr_fix, 12, 15, 18)
    hr_fix = _smooth_window_geodesic(hr_fix, 1, 5, passes=2, alpha=0.4)
    hr_fix = _smooth_window_geodesic(hr_fix, 12, 17, passes=2, alpha=0.4)

    hl_fix = _slerp_through_mid(p_hl, 0, 2, 4)
    hl_fix = _slerp_through_mid(hl_fix, 12, 15, 18)
    hl_fix = _smooth_window_geodesic(hl_fix, 1, 4, passes=2, alpha=0.4)
    hl_fix = _smooth_window_geodesic(hl_fix, 12, 17, passes=2, alpha=0.4)

    report["Push"] = _apply_tracks(seq_push, {
        "hand_r": hr_fix,
        "lowerarm_twist_01_r": _slerp_span(_slerp_span(p_t1r, 0, 5), 12, 18),
        "lowerarm_twist_02_r": _slerp_span(_slerp_span(p_t2r, 0, 5), 12, 18),
        "hand_l": hl_fix,
        "lowerarm_twist_01_l": _slerp_span(p_t1l, 8, 13),
        "lowerarm_twist_02_l": _slerp_span(p_t2l, 8, 13),
    }, "Push")

    # 3. H1 (A_John_1P_Exouch_L3_SweepRL, 40 keys @ 30fps)
    seq_h1 = _load_seq(H1_PKG)
    dm_h1 = seq_h1.controller.get_model_interface()
    if int(dm_h1.get_number_of_keys()) != 40:
        raise RuntimeError(f"Unexpected H1 key count: {dm_h1.get_number_of_keys()}")
    h1_edge_before = _measure_h1_edge_angle_at_f22(mesh, seq_h1)
    _, h1_ua, _ = _read_track(seq_h1, dm_h1, "upperarm_r")
    _, h1_la, _ = _read_track(seq_h1, dm_h1, "lowerarm_r")
    _, h1_hr, _ = _read_track(seq_h1, dm_h1, "hand_r")

    ua_h1 = _smooth_window_geodesic(h1_ua, 21, 27, passes=3, alpha=0.5)
    la_h1 = _smooth_window_geodesic(h1_la, 10, 16, passes=3, alpha=0.5)
    hr_h1 = _smooth_window_geodesic(h1_hr, 5, 13, passes=4, alpha=0.55)

    # Idempotent edge-lead roll: only roll when frame 22 edge angle is still misaligned (> 20 deg)
    roll_applied = False
    if h1_edge_before > 20.0:
        apex_deg, peak_deg = 30.0, 50.0
        for k in range(2, 17):
            if k <= 7:
                u = (k - 2) / 5.0
                deg = apex_deg * (u * u * (3.0 - 2.0 * u))
            elif k <= 11:
                u = (k - 7) / 4.0
                deg = apex_deg + (peak_deg - apex_deg) * (u * u * (3.0 - 2.0 * u))
            else:
                u = (16 - k) / 5.0
                deg = peak_deg * (u * u * (3.0 - 2.0 * u))
            hr_h1[k] = _qmul(hr_h1[k], _q_axis_angle(blade_axis_in_hand, math.radians(deg)))
        hr_h1 = _smooth_window_geodesic(hr_h1, 5, 16, passes=2, alpha=0.45)
        roll_applied = True

    report["H1"] = _apply_tracks(seq_h1, {
        "upperarm_r": ua_h1,
        "lowerarm_r": la_h1,
        "hand_r": hr_h1,
    }, "H1")
    h1_edge_after = _measure_h1_edge_angle_at_f22(mesh, seq_h1)
    report["H1"]["f22_edge_angle_before_deg"] = round(h1_edge_before, 2)
    report["H1"]["f22_edge_angle_after_deg"] = round(h1_edge_after, 2)
    report["H1"]["roll_applied"] = roll_applied

    # 4. H2 (A_John_1P_Exouch_H3_HeavySweepLR, 40 keys @ 30fps)
    seq_h2 = _load_seq(H2_PKG)
    dm_h2 = seq_h2.controller.get_model_interface()
    if int(dm_h2.get_number_of_keys()) != 40:
        raise RuntimeError(f"Unexpected H2 key count: {dm_h2.get_number_of_keys()}")
    _, h2_ua, _ = _read_track(seq_h2, dm_h2, "upperarm_r")
    _, h2_la, _ = _read_track(seq_h2, dm_h2, "lowerarm_r")
    _, h2_hr, _ = _read_track(seq_h2, dm_h2, "hand_r")
    report["H2"] = _apply_tracks(seq_h2, {
        "upperarm_r": _smooth_window_geodesic(h2_ua, 6, 9, passes=1, alpha=0.25),
        "lowerarm_r": _smooth_window_geodesic(h2_la, 21, 28, passes=4, alpha=0.55),
        "hand_r": _smooth_window_geodesic(h2_hr, 22, 28, passes=2, alpha=0.45),
    }, "H2")

    REPORT_PATH.parent.mkdir(parents=True, exist_ok=True)
    REPORT_PATH.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    unreal.log(f"FIX_1P_SLOP_OK h1_f22_edge={h1_edge_before:.2f}->{h1_edge_after:.2f}deg report={REPORT_PATH}")


if __name__ == "__main__":
    try:
        main()
    except Exception:
        unreal.log_error("FIX_1P_SLOP_FATAL " + traceback.format_exc().replace("\n", " | "))
        raise
