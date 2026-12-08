"""Avenue B1 (Claude) — mocap-driven hybrid 1P animator for the A1.5 bake-off.

Real mocap (TC_Sword Ready Idle, Mixamo sword&shield slash/kick) is imported, facing-normalized to -Y, and
its organic pelvis bob, spine yaw/pitch/roll, hand and foot paths are retimed onto the A1.5 phase windows and
lifted into the UE 92 deg 1P viewport (similarity fit + residual-corrected anchors). Hand_r orientation still
comes from weapon_matrix_in_hand_space via Avenue A's solver; lower body stays squared to -Y.

Usage: blender --background --python tools/blender/author_1p_avenue_b.py
"""
from __future__ import annotations

import json
import math
import sys
from pathlib import Path

import bpy
import numpy as np
from mathutils import Matrix, Vector

sys.path.insert(0, str(Path(__file__).resolve().parent))
import author_1p_avenue_a as A  # noqa: E402
from author_1p_avenue_a import (  # noqa: E402
    build_rest_cache, cam_dir_to_world, cam_to_world, guard_idle_params, hermite_scalar, hermite_vec,
    key_all_bones, load_finger_poses, reset_armature, smoothstep, solve_frame_pose,
)

A.OUT_DIR = A.REPO_ROOT / "ArtSource" / "Exports" / "Anims" / "A15_AvenueB"  # read by A.export_action_fbx at call time
FPS = A.FPS
MOTION = A.REPO_ROOT / "ArtSource" / "Motion"
IDLE_FBX = MOTION / "exp3_mocap_online/TC_Sword_Free_Pack/UE4_Pack/TC_Sword/Source/FBX/Root_Motion/KBS_Ready_Idle_001.fbx"
SLASH_FBX = MOTION / "mixamo_sword_shield" / "sword and shield slash.fbx"
KICK_FBX = MOTION / "mixamo_sword_shield" / "sword and shield kick.fbx"

RIGS = {
    "ue4": dict(hips="pelvis", sh_l="upperarm_l", sh_r="upperarm_r", th_l="thigh_l", th_r="thigh_r",
                hand_r="hand_r", hand_l="hand_l", foot_r="foot_r", calf_r="calf_r", foot_l="foot_l"),
    "mixamo": {k: "mixamorig:" + v for k, v in dict(
        hips="Hips", sh_l="LeftArm", sh_r="RightArm", th_l="LeftUpLeg", th_r="RightUpLeg", hand_r="RightHand",
        hand_l="LeftHand", foot_r="RightFoot", calf_r="RightLeg", foot_l="LeftFoot").items()},
}
REPORT: dict = {}


def clampv(v: Vector, m: float) -> Vector:
    return v * (m / v.length) if v.length > m else v


def clampf(x: float, m: float) -> float:
    return max(-m, min(m, x))


def import_mocap(path: Path, rig: str) -> dict:
    """Import FBX, sample world bone heads per frame, rotate actor to face -Y, return per-frame features."""
    if not path.exists():
        raise FileNotFoundError(path)
    obj0, act0 = {o.name for o in bpy.data.objects}, {a.name for a in bpy.data.actions}
    bpy.ops.import_scene.fbx(filepath=str(path), use_anim=True, ignore_leaf_bones=True)
    new = [o for o in bpy.data.objects if o.name not in obj0]
    src = next((o for o in new if o.type == "ARMATURE"), None)
    if src is None or not src.animation_data or not src.animation_data.action:
        raise RuntimeError(f"{path.name}: no animated armature imported")
    bones = RIGS[rig]
    missing = [b for b in bones.values() if b not in src.pose.bones]
    if missing:
        raise RuntimeError(f"{path.name}: missing bones {missing}")
    scn = bpy.context.scene
    fps = scn.render.fps / scn.render.fps_base
    f0, f1 = (int(round(x)) for x in src.animation_data.action.frame_range)
    raw = []
    for f in range(f0, f1 + 1):
        scn.frame_set(f)
        raw.append({k: src.matrix_world @ src.pose.bones[b].head for k, b in bones.items()})

    fwd = Vector((0.0, 0.0, 0.0))  # facing = (left hip - right hip) x up, averaged over the clip
    for r in raw:
        side = r["th_l"] - r["th_r"]
        side.z = 0.0
        fwd += side.cross(Vector((0.0, 0.0, 1.0)))
    phi = math.atan2(fwd.y, fwd.x)
    rot = Matrix.Rotation(-math.pi / 2 - phi, 3, "Z")  # actor forward -> -Y (John's forward)
    origin = raw[0]["hips"].copy()
    origin.z = 0.0
    frames = []
    for r in raw:
        c = {k: rot @ (v - origin) for k, v in r.items()}
        chest = (c["sh_l"] + c["sh_r"]) * 0.5
        left, up = c["sh_l"] - c["sh_r"], (chest - c["hips"]).normalized()
        frames.append({
            "hips": c["hips"], "foot_r": c["foot_r"], "foot_l": c["foot_l"], "calf_r": c["calf_r"],
            "hand_r": c["hand_r"] - chest, "hand_l": c["hand_l"] - chest,  # chest-relative ~ camera-relative
            "yaw": math.degrees(math.atan2(left.y, left.x)),                # +Z rot (matches A's spine_yaw)
            "pitch": math.degrees(math.atan2(-up.y, up.z)),                 # +X rot (tilts toward -Y)
            "roll": math.degrees(math.atan2(-left.z, math.hypot(left.x, left.y))),  # +Y rot
        })
    for o in new:
        bpy.data.objects.remove(o, do_unlink=True)
    for a in [a for a in bpy.data.actions if a.name not in act0]:
        bpy.data.actions.remove(a)
    return {"fps": fps, "yaw_deg": math.degrees(phi + math.pi / 2), "frames": frames}


def sample(clip: dict, s: float) -> dict:
    fr = clip["frames"]
    s = max(0.0, min(len(fr) - 1.0, s))
    i = min(int(s), len(fr) - 2)
    u = s - i
    return {k: fr[i][k] + (fr[i + 1][k] - fr[i][k]) * u for k in fr[i]}


def warp(t: float, pairs: list) -> float:
    """Piecewise-linear target time (s) -> source frame, aligned on detected mocap events."""
    for (ta, sa), (tb, sb) in zip(pairs, pairs[1:]):
        if t <= tb:
            return sa + (sb - sa) * max(0.0, min(1.0, (t - ta) / max(1e-6, tb - ta)))
    return pairs[-1][1]


def deltas(clip: dict, pairs: list, dur: float) -> dict:
    """Mocap signal minus its start->end chord, so every delta is exactly 0 at t=0 and t=dur."""
    def mk(k):
        a, b = sample(clip, warp(0.0, pairs))[k], sample(clip, warp(dur, pairs))[k]
        return lambda t: sample(clip, warp(t, pairs))[k] - a - (b - a) * (t / dur)
    return {k: mk(k) for k in ("hips", "hand_r", "hand_l", "yaw", "pitch", "roll")}


def fit_similarity(src: list, dst: list):
    """Umeyama scale+rotation+translation (no reflection) mapping mocap event points onto 1P anchors."""
    S, D = np.array([list(v) for v in src]), np.array([list(v) for v in dst])
    ms, md = S.mean(0), D.mean(0)
    Sc, Dc = S - ms, D - md
    U, sig, Vt = np.linalg.svd(Dc.T @ Sc / len(S))
    d = np.eye(3)
    d[2, 2] = np.sign(np.linalg.det(U @ Vt)) or 1.0
    R = U @ d @ Vt
    s = float(np.clip(np.trace(np.diag(sig) @ d) / max((Sc ** 2).sum() / len(S), 1e-9), 0.4, 2.5))
    t = md - s * R @ ms
    return (lambda v: Vector((s * R @ np.array(list(v)) + t).tolist())), s


def lift_path(clip: dict, key: str, pairs: list, events: list):
    """Organic mocap path -> 1P: similarity fit on events, then smooth residual so anchors are hit exactly."""
    src = [sample(clip, warp(t, pairs))[key] for t, _ in events]
    fmap, scale = fit_similarity(src, [p for _, p in events])
    resid = [(t, p - fmap(q)) for (t, p), q in zip(events, src)]
    info = {"scale": round(scale, 3), "max_residual_m": round(max(r.length for _, r in resid), 3)}
    return (lambda t: fmap(sample(clip, warp(t, pairs))[key]) + hermite_vec(resid, t)), fmap, info


def add_body(p: dict, D: dict, t: float, g: dict) -> dict:
    h = D["hips"](t)
    hx, hz, hmax = g["hip"]
    p["pelvis_offset_w"] = p["pelvis_offset_w"] + clampv(Vector((h.x * hx, h.y * hx, h.z * hz)), hmax)
    for k in ("yaw", "pitch", "roll"):
        p[f"spine_{k}_deg"] += clampf(D[k](t) * g[k][0], g[k][1])
    for k, pk in (("hand_r", "sword_grip_w"), ("hand_l", "l_hand_w")):
        if k in g:
            p[pk] = p[pk] + clampv(D[k](t) * g[k][0], g[k][1])
    return p


def bake(arm, ctx: tuple, name: str, n: int, params_at) -> Path:
    arm.animation_data_create().action = bpy.data.actions.new(name)
    for f in range(n + 1):
        solve_frame_pose(arm, *ctx, **params_at(f / FPS))
        key_all_bones(arm, f)
    return A.export_action_fbx(arm, name, 0, n)


def author_idle(arm, ctx, clip) -> Path:
    n = 60
    dur = n / FPS
    L = dur * clip["fps"]
    last = len(clip["frames"]) - 1
    if last < L + 2:
        raise RuntimeError(f"idle mocap too short: {last + 1} frames < {L + 2:.0f}")

    def cost(s):  # best-looping 2.00 s window: position + velocity mismatch at the seam
        a, b, a2, b2 = (sample(clip, x) for x in (s, s + L, s + 1, s + L + 1))
        return sum((a[k] - b[k]).length + 4.0 * ((a2[k] - a[k]) - (b2[k] - b[k])).length
                   for k in ("hand_r", "hand_l", "hips"))

    s0 = min(range(0, int(last - L - 1) + 1), key=cost)
    D = deltas(clip, [(0.0, s0), (dur, s0 + L)], dur)
    g = {"hip": (0.5, 1.0, 0.03), "yaw": (0.8, 6.0), "pitch": (0.8, 5.0), "roll": (0.6, 4.0),
         "hand_r": (1.0, 0.035), "hand_l": (1.0, 0.035)}
    base = guard_idle_params(0.0)
    REPORT["idle"].update(loop_window_src_frames=[s0, round(s0 + L, 1)], seam_cost=round(cost(s0), 4))
    return bake(arm, ctx, "A_John_1P_GuardIdle", n, lambda t: add_body(dict(base), D, t, g))


def author_slash(arm, ctx, clip) -> Path:
    n, dur, ta, tb = 18, 18 / FPS, 6 / FPS, 11 / FPS
    fr = clip["frames"]
    last = len(fr) - 1
    spd = [0.0] + [(fr[i + 1]["hand_r"] - fr[i - 1]["hand_r"]).length for i in range(1, last)] + [0.0]
    pk = max(range(len(spd)), key=spd.__getitem__)
    apex = max(range(0, pk + 1), key=lambda i: fr[i]["hand_r"].z)
    ft = next((i for i in range(pk + 1, last) if spd[i] < 0.3 * spd[pk]), last - 1)
    if not 0 < apex < pk < ft < last:
        raise RuntimeError(f"slash events degenerate: apex={apex} peak={pk} follow={ft} last={last}")
    pairs = [(0.0, 0), (ta, apex), (tb, ft), (dur, last)]
    t_pk = ta + (tb - ta) * (pk - apex) / (ft - apex)
    base = guard_idle_params(0.0)
    grip, _, info = lift_path(clip, "hand_r", pairs, [
        (0.0, base["sword_grip_w"]), (ta, cam_to_world(0.29, 0.43, 0.02)), (t_pk, cam_to_world(-0.04, 0.52, -0.11)),
        (tb, cam_to_world(-0.27, 0.45, -0.20)), (dur, base["sword_grip_w"])])
    D = deltas(clip, pairs, dur)
    g = {"hip": (0.6, 0.8, 0.06), "yaw": (0.7, 22.0), "pitch": (0.5, 10.0), "roll": (0.5, 8.0), "hand_l": (0.6, 0.10)}
    up_keys = [(0.0, base["blade_up_w"]), (ta, cam_dir_to_world(0.38, 0.08, 0.92)),
               ((ta + t_pk) / 2, cam_dir_to_world(0.16, 0.82, 0.54)), (t_pk, cam_dir_to_world(-0.56, 0.80, 0.20)),
               (tb, cam_dir_to_world(-0.84, 0.50, -0.18)), (0.51, cam_dir_to_world(-0.28, 0.58, 0.76)),
               (dur, base["blade_up_w"])]
    edge_keys = [(0.0, base["blade_edge_w"]), (ta, cam_dir_to_world(-0.78, 0.52, -0.35)),
                 (t_pk, cam_dir_to_world(-0.82, 0.25, -0.50)), (tb, cam_dir_to_world(-0.42, -0.45, -0.78)),
                 (0.50, cam_dir_to_world(-0.50, 0.75, -0.40)), (dur, base["blade_edge_w"])]
    elbow_keys = [(0.0, base["r_elbow_pole_w"]), (ta, cam_to_world(0.52, 0.08, -0.24)),
                  (t_pk, cam_to_world(0.26, 0.18, -0.44)), (tb + 0.03, cam_to_world(-0.10, 0.24, -0.54)),
                  (dur, base["r_elbow_pole_w"])]
    clav_keys = [(0.0, base["clavicle_r_lift_deg"]), (ta, 14.0), (t_pk + 0.02, 6.0), (dur, base["clavicle_r_lift_deg"])]
    vmax = max((grip((f + 1) / FPS) - grip((f - 1) / FPS)).length for f in range(1, n)) or 1.0

    def params(t):
        p = add_body(dict(base), D, t, g)
        p["sword_grip_w"] = grip(t)
        vel = grip(min(dur, t + 1 / FPS)) - grip(max(0.0, t - 1 / FPS))
        edge = hermite_vec(edge_keys, t).normalized()
        w = 0.7 * min(1.0, vel.length / vmax) * smoothstep(t / (2 / FPS)) * smoothstep((dur - t) / (4 / FPS))
        if vel.length > 1e-4:  # cutting edge leads the real mocap hand velocity
            edge = (edge * (1.0 - w) + vel.normalized() * w).normalized()
        p.update(blade_up_w=hermite_vec(up_keys, t).normalized(), blade_edge_w=edge,
                 r_elbow_pole_w=hermite_vec(elbow_keys, t), clavicle_r_lift_deg=hermite_scalar(clav_keys, t))
        return p

    REPORT["slash"].update(events_src={"apex": apex, "peak_speed": pk, "follow": ft, "last": last}, grip_fit=info)
    return bake(arm, ctx, "A_John_1P_LightSlash_L1", n, params)


def author_kick(arm, ctx, clip) -> Path:
    n, dur, ta, tb = 20, 20 / FPS, 4 / FPS, 8 / FPS
    fr = clip["frames"]
    last = len(fr) - 1
    e = [f["foot_r"].z - f["foot_l"].z for f in fr]  # right-foot lift over support foot
    pk = max(range(len(e)), key=e.__getitem__)
    hot = [i for i in range(len(e)) if e[i] >= 0.6 * e[pk]]
    a0, a1 = hot[0], hot[-1]
    if e[pk] < 0.15 or not 0 < a0 < a1 < last:
        raise RuntimeError(f"kick events degenerate: lift={e[pk]:.3f} m a0={a0} peak={pk} a1={a1} last={last}")
    pairs = [(0.0, 0), (ta, a0), (tb, a1), (dur, last)]
    base = guard_idle_params(0.0)
    ev = [(0.0, base["r_foot_w"]), (ta, Vector((-0.02, -0.86, 1.34)))]
    if a0 < pk < a1:  # boot sole square in lower-center at the real peak
        ev.append((ta + (tb - ta) * (pk - a0) / (a1 - a0), Vector((-0.01, -0.95, 1.44))))
    ev += [(tb, Vector((-0.02, -0.90, 1.38))), (dur, base["r_foot_w"])]
    foot, fmap, info = lift_path(clip, "foot_r", pairs, ev)
    D = deltas(clip, pairs, dur)
    g = {"hip": (0.6, 0.8, 0.09), "yaw": (0.6, 15.0), "pitch": (0.6, 15.0), "roll": (0.5, 8.0),
         "hand_r": (0.5, 0.06), "hand_l": (0.5, 0.06)}
    pitch_keys = [(0.0, 0.0), (2 / FPS, -22.0), (ta, -55.0), (tb, -55.0), (13 / FPS, -14.0), (dur, 0.0)]
    grip_keys = [(0.0, base["sword_grip_w"]), (0.16, cam_to_world(0.32, 0.34, -0.25)),
                 (0.30, cam_to_world(0.33, 0.33, -0.26)), (0.48, cam_to_world(0.27, 0.38, -0.22)),
                 (dur, base["sword_grip_w"])]
    lhand_keys = [(0.0, base["l_hand_w"]), (0.16, cam_to_world(-0.33, 0.32, -0.26)),
                  (0.30, cam_to_world(-0.34, 0.31, -0.27)), (dur, base["l_hand_w"])]

    def params(t):
        p = dict(base)
        p["sword_grip_w"], p["l_hand_w"] = hermite_vec(grip_keys, t), hermite_vec(lhand_keys, t)
        p = add_body(p, D, t, g)
        knee = fmap(sample(clip, warp(t, pairs))["calf_r"]) + Vector((0.0, -0.35, 0.15))
        ramp = smoothstep(t / ta) * smoothstep((dur - t) / (12 / FPS))
        p.update(r_foot_w=foot(t), r_knee_pole_w=base["r_knee_pole_w"].lerp(knee, ramp),
                 r_foot_pitch_deg=hermite_scalar(pitch_keys, t))
        return p

    REPORT["kick"].update(events_src={"active0": a0, "peak": pk, "active1": a1, "last": last},
                          lift_m=round(e[pk], 3), foot_fit=info)
    return bake(arm, ctx, "A_John_1P_Kick", n, params)


def main() -> int:
    bpy.ops.wm.open_mainfile(filepath=str(A.JOHN_BLEND))
    clips = {"idle": import_mocap(IDLE_FBX, "ue4"), "slash": import_mocap(SLASH_FBX, "mixamo"),
             "kick": import_mocap(KICK_FBX, "mixamo")}
    for k, c in clips.items():
        REPORT[k] = {"facing_yaw_deg": round(c["yaw_deg"], 1), "src_fps": c["fps"], "src_frames": len(c["frames"])}
    bpy.context.scene.frame_set(0)
    arm = bpy.data.objects["John_Body_root"]
    reset_armature(arm)
    poses = json.loads(A.POSES_JSON.read_text(encoding="utf-8"))
    w_in_hand = Matrix(poses["step6_four_fingers_pressed"]["weapon_matrix_in_hand_space"])
    ctx = (build_rest_cache(arm), w_in_hand.to_3x3().normalized().transposed(),
           w_in_hand.translation * 0.01, *load_finger_poses())
    outs = {"idle": str(author_idle(arm, ctx, clips["idle"])),
            "l1": str(author_slash(arm, ctx, clips["slash"])),
            "kick": str(author_kick(arm, ctx, clips["kick"]))}
    print(json.dumps({"avenue": "B1", "outputs": outs, "mocap": REPORT}, indent=2, default=float))
    return 0


if __name__ == "__main__":
    sys.exit(main())
