"""
Ashen Spire — Split-Screen 60 FPS H.264 MP4 Motion Review Reel Renderer
=======================================================================
Renders a real-time 60 FPS split-screen H.264 `.mp4` review reel for First-Person
Knight combat animations directly from Blender 5.2 + ffmpeg:
  - Left Panel  (640x360): Exact 92-deg horizontal FOV First-Person Camera
    matching `AshenCharacter.cpp`, with gold crosshair, real attached Longsword
    & Heater Shield, and a translucent combat-distance enemy target silhouette.
  - Right Panel (640x360): 3/4 Side-Right Elevated Camera with translucent
    body/head/eye ghost, 20cm ground/chest scale reference, and glowing sword-tip
    arc trail markers so arm extension, torso distance, and swing arcs are
    immediately measurable!
  - HUD Overlay (ffmpeg): Clip name, color-coded combat phase badge
    (IDLE / WINDUP / ACTIVE / RECOVERY / BLOCK / PARRY), frame readout, and
    camera panel labels.
"""

import math
import os
import subprocess
import tempfile

import bmesh
import bpy
from mathutils import Euler, Matrix, Quaternion, Vector


# Exact phase timing definitions matching WeaponDataAsset.cpp (60 FPS)
# Each entry: (action_name, display_label, play_frames, phases)
# phases = list of (start_f, end_f, phase_name, hex_color)
DEFAULT_REEL_SEQUENCE = [
    ("A_FP_Knight_Idle",       "IDLE GUARD",          60, [(1, 60, "IDLE",     "0x90B8D8")]),
    ("A_FP_Knight_SlashRight", "SLASH RIGHT (R->L)",  56, [(1, 21, "WINDUP",   "0xE8B84B"),
                                                           (22, 35, "ACTIVE",  "0xF05248"),
                                                           (36, 56, "RECOVERY","0x6BBF7A")]),
    ("A_FP_Knight_SlashLeft",  "SLASH LEFT (L->R)",   56, [(1, 21, "WINDUP",   "0xE8B84B"),
                                                           (22, 35, "ACTIVE",  "0xF05248"),
                                                           (36, 56, "RECOVERY","0x6BBF7A")]),
    ("A_FP_Knight_Thrust",     "THRUST (PIERCE)",     50, [(1, 14, "WINDUP",   "0xE8B84B"),
                                                           (15, 28, "ACTIVE",  "0xF05248"),
                                                           (29, 50, "RECOVERY","0x6BBF7A")]),
    ("A_FP_Knight_Overhead",   "OVERHEAD CHOP",       64, [(1, 27, "WINDUP",   "0xE8B84B"),
                                                           (28, 40, "ACTIVE",  "0xF05248"),
                                                           (41, 64, "RECOVERY","0x6BBF7A")]),
    ("A_FP_Knight_Block",      "SHIELD BLOCK",        45, [(1, 45, "BLOCK",    "0x60A8F0")]),
    ("A_FP_Knight_ParrySnap",  "TIMED PARRY SNAP",    36, [(1, 14, "PARRY",    "0xFFD452"),
                                                           (15, 36, "SETTLE",  "0x60A8F0")]),
]


def _make_simple_mat(name, color, roughness=0.6, metallic=0.0, emission=None, emission_strength=0.0, alpha=1.0):
    mat = bpy.data.materials.new(name)
    mat.use_nodes = True
    bsdf = mat.node_tree.nodes.get("Principled BSDF")
    bsdf.inputs["Base Color"].default_value = (color[0], color[1], color[2], 1.0)
    bsdf.inputs["Roughness"].default_value = roughness
    bsdf.inputs["Metallic"].default_value = metallic
    if emission is not None and "Emission Color" in bsdf.inputs:
        bsdf.inputs["Emission Color"].default_value = (emission[0], emission[1], emission[2], 1.0)
        bsdf.inputs["Emission Strength"].default_value = emission_strength
    if alpha < 0.999:
        bsdf.inputs["Alpha"].default_value = alpha
        if hasattr(mat, "blend_method"):
            mat.blend_method = "BLEND"
    return mat


def _build_body_reference_ghost(scene):
    """
    Creates a subtle semi-transparent torso/neck/head reference ghost in the
    3/4 Side view (hidden from FP camera via layer/object visibility toggle) so we
    can accurately judge how far forward and low the arms sit from the chest & eyes.
    Eye sits at (0.0, -0.104, 0.458), shoulders at (+/-0.24, -0.16, 0.28).
    """
    bm = bmesh.new()

    def add_cyl(loc, rx, ry, h):
        res = bmesh.ops.create_cone(
            bm, cap_ends=True, cap_tris=False, segments=18,
            radius1=1.0, radius2=1.0, depth=h
        )
        m = Matrix.Translation(Vector(loc)) @ Matrix.Diagonal((rx, ry, 1.0, 1.0))
        bmesh.ops.transform(bm, matrix=m, verts=res["verts"])

    def add_sph(loc, r):
        res = bmesh.ops.create_icosphere(bm, subdivisions=2, radius=r)
        bmesh.ops.transform(bm, matrix=Matrix.Translation(Vector(loc)), verts=res["verts"])

    # Torso chest/ribcage (centered behind shoulders at Y=-0.16, Z=-0.10..0.34)
    add_cyl((0.0, -0.16, 0.08), 0.21, 0.125, 0.52)
    # Neck
    add_cyl((0.0, -0.16, 0.37), 0.062, 0.062, 0.10)
    # Head (eye front sits near Y=-0.104, Z=0.458)
    add_sph((0.0, -0.155, 0.475), 0.105)

    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    mesh = bpy.data.meshes.new("__Reel_BodyGhost")
    bm.to_mesh(mesh)
    bm.free()
    mesh.polygons.foreach_set("use_smooth", [True] * len(mesh.polygons))

    obj = bpy.data.objects.new("__Reel_BodyGhost", mesh)
    scene.collection.objects.link(obj)
    obj.data.materials.append(_make_simple_mat("__Reel_GhostMat", (0.18, 0.22, 0.28), roughness=0.75, alpha=0.42))

    # Add glowing eye-forward sightline rod so eye height & forward axis are crystal clear in 3/4 view!
    bm_eye = bmesh.new()
    res = bmesh.ops.create_icosphere(bm_eye, subdivisions=2, radius=0.018)
    bmesh.ops.transform(bm_eye, matrix=Matrix.Translation(Vector((0.0, -0.104, 0.458))), verts=res["verts"])
    # Thin horizontal sightline ray from eye forward 1.2m
    res_ray = bmesh.ops.create_cone(
        bm_eye, cap_ends=True, cap_tris=False, segments=8,
        radius1=0.004, radius2=0.004, depth=1.20
    )
    m_ray = Matrix.Translation(Vector((0.0, -0.104 + 0.60, 0.458))) @ Euler((math.radians(90), 0, 0), "XYZ").to_matrix().to_4x4()
    bmesh.ops.transform(bm_eye, matrix=m_ray, verts=res_ray["verts"])
    mesh_eye = bpy.data.meshes.new("__Reel_EyeSight")
    bm_eye.to_mesh(mesh_eye)
    bm_eye.free()
    eye_obj = bpy.data.objects.new("__Reel_EyeSight", mesh_eye)
    scene.collection.objects.link(eye_obj)
    eye_obj.data.materials.append(
        _make_simple_mat("__Reel_EyeMat", (0.95, 0.78, 0.25), roughness=0.4, emission=(0.95, 0.78, 0.25), emission_strength=1.8)
    )

    # Subtle 20cm floor reference grid below the knight (Z = -0.20m)
    bm_grid = bmesh.new()
    for i in range(-4, 7):
        x = i * 0.20
        res = bmesh.ops.create_cube(bm_grid, size=1.0)
        m = Matrix.Translation(Vector((x, 0.40, -0.20))) @ Matrix.Diagonal((0.006, 2.0, 0.003, 1.0))
        bmesh.ops.transform(bm_grid, matrix=m, verts=res["verts"])
    for j in range(-3, 8):
        y = j * 0.20
        res = bmesh.ops.create_cube(bm_grid, size=1.0)
        m = Matrix.Translation(Vector((0.20, y, -0.20))) @ Matrix.Diagonal((2.0, 0.006, 0.003, 1.0))
        bmesh.ops.transform(bm_grid, matrix=m, verts=res["verts"])
    mesh_grid = bpy.data.meshes.new("__Reel_ScaleGrid")
    bm_grid.to_mesh(mesh_grid)
    bm_grid.free()
    grid_obj = bpy.data.objects.new("__Reel_ScaleGrid", mesh_grid)
    scene.collection.objects.link(grid_obj)
    grid_obj.data.materials.append(_make_simple_mat("__Reel_GridMat", (0.20, 0.23, 0.27), roughness=0.9))

    return [obj, eye_obj, grid_obj]


def _build_fp_target_silhouette(scene):
    """
    Creates a dark combat-distance enemy silhouette in front of the player
    (visible in FP view at ~1.55m equivalent combat reach) so swing height,
    thrust aim, and overhead skull-cleave alignment read immediately!
    In arms-local meters (UE scale 0.48), world 1.55m ~ 3.2m forward along +Y,
    eye level Z=0.458 -> chest Z=0.05..0.38, head Z=0.46.
    """
    bm = bmesh.new()
    y_dist = 3.10
    # Torso
    res = bmesh.ops.create_cone(bm, cap_ends=True, cap_tris=False, segments=16, radius1=0.34, radius2=0.40, depth=1.05)
    bmesh.ops.transform(bm, matrix=Matrix.Translation(Vector((0.0, y_dist, -0.25))), verts=res["verts"])
    # Shoulders bar
    res2 = bmesh.ops.create_cube(bm, size=1.0)
    bmesh.ops.transform(bm, matrix=Matrix.Translation(Vector((0.0, y_dist, 0.16))) @ Matrix.Diagonal((0.92, 0.34, 0.24, 1.0)), verts=res2["verts"])
    # Head
    res3 = bmesh.ops.create_icosphere(bm, subdivisions=2, radius=0.22)
    bmesh.ops.transform(bm, matrix=Matrix.Translation(Vector((0.0, y_dist, 0.50))), verts=res3["verts"])

    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    mesh = bpy.data.meshes.new("__Reel_EnemySilhouette")
    bm.to_mesh(mesh)
    bm.free()
    mesh.polygons.foreach_set("use_smooth", [True] * len(mesh.polygons))
    obj = bpy.data.objects.new("__Reel_EnemySilhouette", mesh)
    scene.collection.objects.link(obj)
    obj.data.materials.append(_make_simple_mat("__Reel_EnemyMat", (0.09, 0.10, 0.12), roughness=0.85))
    return obj


def _attach_preview_weapons(arm_obj, repo_root):
    """
    Attaches SM_Weapon_KnightLongsword_01 and SM_Shield_KnightHeater_01 to weapon_r
    and shield_l matching the exact UE 5.8 SKM_FP_KnightArms socket basis!
    Returns list of spawned mesh objects + weapon_tip_empty for arc trail tracking.
    """
    arm_obj.animation_data.action = None
    for pb in arm_obj.pose.bones:
        pb.rotation_quaternion = Quaternion((1.0, 0.0, 0.0, 0.0))
        pb.location = Vector((0.0, 0.0, 0.0))
    bpy.context.view_layer.update()

    spawned = []

    def attach_mesh_to_bone(fbx_path, bone_name, local_loc=(0, 0, 0), local_rot_deg=(0, 0, 0), local_scale=1.0):
        before = set(bpy.context.scene.objects)
        bpy.ops.import_scene.fbx(filepath=fbx_path)
        added = [o for o in bpy.context.scene.objects if o not in before and o.type == "MESH" and not o.name.startswith("UCX_")]
        for o in list(bpy.context.scene.objects):
            if o not in before and o.name.startswith("UCX_"):
                bpy.data.objects.remove(o, do_unlink=True)

        b_mat = arm_obj.matrix_world @ arm_obj.pose.bones[bone_name].matrix
        b_head = arm_obj.matrix_world @ arm_obj.data.bones[bone_name].head_local
        for o in added:
            o.location = b_head + Vector(local_loc)
            o.rotation_euler = Euler(tuple(math.radians(a) for a in local_rot_deg), "XYZ")
            o.scale = Vector((local_scale, local_scale, local_scale))
            bpy.context.view_layer.update()
            c = o.constraints.new("CHILD_OF")
            c.target = arm_obj
            c.subtarget = bone_name
            c.inverse_matrix = b_mat.inverted()
            spawned.append(o)
        return added

    # Exact match to UE 5.8 weapon_r_socket & shield_l_socket:
    attach_mesh_to_bone(
        os.path.join(repo_root, "ArtSource", "Exports", "SM_Weapon_KnightLongsword_01.fbx"),
        "weapon_r", local_loc=(0.0, 0.0, -0.02), local_rot_deg=(0, 0, 90), local_scale=1.0
    )
    attach_mesh_to_bone(
        os.path.join(repo_root, "ArtSource", "Exports", "SM_Shield_KnightHeater_01.fbx"),
        "shield_l", local_loc=(0.0, 0.0, 0.0), local_rot_deg=(0, 0, 0), local_scale=0.86
    )
    return spawned


def _bake_combined_reel_action(arm_obj, created_actions, reel_seq):
    """
    Stitches all selected actions into a single continuous 60 FPS Blender action
    `__Reel_Combined` so Blender can render the entire reel in ONE fast native
    animation render per camera!
    Returns (combined_action, total_frames, timeline_segments)
    where timeline_segments = list of dict(label, f_start, f_end, phases_global).
    """
    combined = bpy.data.actions.new(name="__Reel_Combined")
    bone_names = [pb.name for pb in arm_obj.pose.bones]

    # Sample every bone's local pose across each action, then write into combined action
    sampled_frames = []
    timeline_segments = []
    cursor = 1

    for aname, display_label, play_frames, local_phases in reel_seq:
        act, a_start, a_end = created_actions[aname]
        arm_obj.animation_data.action = act
        n_frames = min(play_frames, a_end - a_start + 1)

        seg_start = cursor
        for i in range(n_frames):
            src_f = a_start + i
            bpy.context.scene.frame_set(src_f)
            bpy.context.view_layer.update()
            frame_pose = {}
            for bn in bone_names:
                pb = arm_obj.pose.bones[bn]
                frame_pose[bn] = (pb.location.copy(), pb.rotation_quaternion.copy())
            sampled_frames.append((cursor, frame_pose))
            cursor += 1
        seg_end = cursor - 1

        # Map local phases to global timeline frames
        global_phases = []
        for pf0, pf1, pname, pcol in local_phases:
            gf0 = seg_start + max(0, pf0 - 1)
            gf1 = min(seg_end, seg_start + pf1 - 1)
            if gf0 <= gf1:
                global_phases.append((gf0, gf1, pname, pcol))

        timeline_segments.append({
            "action": aname,
            "label": display_label,
            "f_start": seg_start,
            "f_end": seg_end,
            "local_count": n_frames,
            "phases": global_phases,
        })

    # Write sampled keyframes into __Reel_Combined
    arm_obj.animation_data.action = combined
    for gf, frame_pose in sampled_frames:
        for bn, (loc, quat) in frame_pose.items():
            pb = arm_obj.pose.bones[bn]
            pb.location = loc
            pb.rotation_quaternion = quat
            pb.keyframe_insert(data_path="location", frame=gf)
            pb.keyframe_insert(data_path="rotation_quaternion", frame=gf)

    total_frames = cursor - 1
    return combined, total_frames, timeline_segments


def _build_blade_tip_trail(scene, arm_obj, total_frames):
    """
    Creates 10 glowing steel-gold trail beads that follow the sword tip's last 10
    frames of motion (visible ONLY in the 3/4 Side view so we can visually inspect
    the exact curvature, sweep width, and forward extension of every arc!).
    """
    # Sword tip sits ~0.92m along weapon_r +Y (bone length axis in local bone space)
    tip_positions = []
    for f in range(1, total_frames + 1):
        scene.frame_set(f)
        bpy.context.view_layer.update()
        pb = arm_obj.pose.bones["weapon_r"]
        wmat = arm_obj.matrix_world @ pb.matrix
        tip_world = wmat @ Vector((0.0, 0.92, 0.0))
        tip_positions.append(tip_world)

    trail_objs = []
    n_beads = 10
    for bi in range(n_beads):
        lag = bi  # 0 = current tip, 9 = 9 frames behind
        radius = 0.015 * (1.0 - 0.065 * bi)
        bm = bmesh.new()
        bmesh.ops.create_icosphere(bm, subdivisions=1, radius=radius)
        mesh = bpy.data.meshes.new(f"__Reel_Trail_{bi}")
        bm.to_mesh(mesh)
        bm.free()
        obj = bpy.data.objects.new(f"__Reel_Trail_{bi}", mesh)
        scene.collection.objects.link(obj)
        fade = 1.0 - bi / float(n_beads)
        mat = _make_simple_mat(
            f"__Reel_TrailMat_{bi}",
            (1.0, 0.78 * fade + 0.2, 0.25 * fade),
            roughness=0.3,
            emission=(1.0, 0.72 * fade + 0.15, 0.18 * fade),
            emission_strength=1.2 + 2.5 * fade,
        )
        obj.data.materials.append(mat)
        for fi in range(total_frames):
            f_num = fi + 1
            src_idx = max(0, fi - lag)
            obj.location = tip_positions[src_idx]
            obj.keyframe_insert(data_path="location", frame=f_num)
        trail_objs.append(obj)
    return trail_objs


def _escape_drawtext(text):
    return (
        text.replace("\\", "\\\\")
            .replace(":", "\\:")
            .replace("'", "\\'")
            .replace("%", "\\%")
    )


def _compose_split_screen_mp4(fp_mp4, side_mp4, out_mp4, timeline_segments, total_frames, pass_label):
    """
    Composes the two 640x360 @ 60 FPS videos into a single 1280x360 @ 60 FPS H.264 MP4
    with gold FP crosshair, divider line, camera labels, and frame-accurate clip/phase HUD.
    """
    font_path = "C\\:/Windows/Fonts/consolab.ttf"
    if not os.path.exists("C:/Windows/Fonts/consolab.ttf"):
        font_path = "C\\:/Windows/Fonts/arial.ttf"

    filters = [
        "[0:v][1:v]hstack=inputs=2[base]",
        # Center split divider (2px)
        "[base]drawbox=x=639:y=0:w=2:h=360:color=0x303640@1.0:t=fill[v1]",
        # Gold crosshair (+) centered on LEFT panel (x=320, y=180)
        "[v1]drawbox=x=309:y=179:w=22:h=2:color=0xF5CC50@0.95:t=fill,"
        "drawbox=x=319:y=169:w=2:h=22:color=0xF5CC50@0.95:t=fill[v2]",
        # Top dark translucent HUD bar across both panels
        "[v2]drawbox=x=0:y=0:w=1280:h=28:color=0x0B0E14@0.78:t=fill,"
        "drawbox=x=0:y=332:w=1280:h=28:color=0x0B0E14@0.78:t=fill[v3]",
    ]

    cur = "v3"
    idx = 4

    # Static camera panel headers
    left_hdr = _escape_drawtext(f"FP 92 DEG FOV ({pass_label})")
    right_hdr = _escape_drawtext("3/4 SIDE VIEW (BODY GHOST + TIP TRAIL)")
    filters.append(
        f"[{cur}]drawtext=fontfile='{font_path}':text='{left_hdr}':x=12:y=7:fontsize=15:fontcolor=0xDCE4F0,"
        f"drawtext=fontfile='{font_path}':text='{right_hdr}':x=652:y=7:fontsize=15:fontcolor=0xDCE4F0[v{idx}]"
    )
    cur = f"v{idx}"
    idx += 1

    # Per-clip label & phase overlays (frame-accurate using `between(n, start, end)` where n is 0-indexed!)
    for seg in timeline_segments:
        n0 = seg["f_start"] - 1
        n1 = seg["f_end"] - 1
        clip_txt = _escape_drawtext(f"{seg['label']}  ({seg['local_count']}f / {seg['local_count']/60.0:.2f}s @ 60fps)")
        filters.append(
            f"[{cur}]drawtext=fontfile='{font_path}':text='{clip_txt}':x=12:y=339:fontsize=16:fontcolor=0xFFFFFF:"
            f"enable='between(n,{n0},{n1})'[v{idx}]"
        )
        cur = f"v{idx}"
        idx += 1

        for gf0, gf1, pname, pcol in seg["phases"]:
            pn0 = gf0 - 1
            pn1 = gf1 - 1
            ptxt = _escape_drawtext(f"PHASE: {pname}")
            filters.append(
                f"[{cur}]drawbox=x=495:y=334:w=136:h=24:color={pcol}@0.28:t=fill:enable='between(n,{pn0},{pn1})',"
                f"drawtext=fontfile='{font_path}':text='{ptxt}':x=503:y=339:fontsize=15:fontcolor={pcol}:"
                f"enable='between(n,{pn0},{pn1})'[v{idx}]"
            )
            cur = f"v{idx}"
            idx += 1

    # Global frame counter on bottom right
    filters.append(
        f"[{cur}]drawtext=fontfile='{font_path}':text='FRAME %{{eif\\:n+1\\:d}} / {total_frames}  |  60 FPS':"
        f"x=1040:y=339:fontsize=15:fontcolor=0xB8C4D4[vout]"
    )

    filter_script = ";\n".join(filters)
    with tempfile.NamedTemporaryFile("w", suffix=".txt", delete=False, encoding="utf-8") as tf:
        tf.write(filter_script)
        filter_file = tf.name

    try:
        cmd = [
            "ffmpeg", "-y",
            "-i", fp_mp4,
            "-i", side_mp4,
            "-filter_complex_script", filter_file,
            "-map", "[vout]",
            "-r", "60",
            "-c:v", "libx264",
            "-preset", "fast",
            "-crf", "19",
            "-pix_fmt", "yuv420p",
            "-movflags", "+faststart",
            out_mp4,
        ]
        res = subprocess.run(cmd, capture_output=True, text=True)
        if res.returncode != 0:
            raise RuntimeError(f"ffmpeg split-screen compose failed:\n{res.stderr}")
    finally:
        if os.path.exists(filter_file):
            os.remove(filter_file)


def _extract_phase_grid_png(mp4_path, timeline_segments):
    """
    Extracts key defining split-screen frames directly from the rendered 60 FPS MP4
    into a companion PNG grid (`*_keyphases.png`) for frame-exact inspection alongside
    watching the real-time MP4 video!
    """
    # Pick 2 frames for Idle/Block, and 4 key frames (Windup Apex, Early Active, Mid Active, Follow-Through) for attacks
    pick_map = {
        "A_FP_Knight_Idle":       [15, 45],
        "A_FP_Knight_SlashRight": [20, 25, 29, 35],
        "A_FP_Knight_SlashLeft":  [20, 25, 29, 35],
        "A_FP_Knight_Thrust":     [14, 19, 24, 34],
        "A_FP_Knight_Overhead":   [26, 31, 35, 41],
        "A_FP_Knight_Block":      [20],
        "A_FP_Knight_ParrySnap":  [9, 15, 30],
    }
    selected_indices = []
    for seg in timeline_segments:
        local_picks = pick_map.get(seg["action"], [1])
        for lp in local_picks:
            idx0 = (seg["f_start"] - 1) + min(seg["local_count"] - 1, max(0, lp - 1))
            selected_indices.append(idx0)

    if not selected_indices:
        return

    expr = "+".join([f"eq(n\\,{idx})" for idx in selected_indices])
    cols = 2
    rows = int(math.ceil(len(selected_indices) / float(cols)))
    out_png = os.path.splitext(mp4_path)[0] + "_keyphases.png"
    vf = f"select='{expr}',scale=960:270,tile={cols}x{rows}"
    cmd = [
        "ffmpeg", "-y",
        "-i", mp4_path,
        "-vf", vf,
        "-vsync", "vfr",
        "-frames:v", "1",
        out_png,
    ]
    res = subprocess.run(cmd, capture_output=True, text=True)
    if res.returncode == 0:
        print(f"[AshenReel] Saved key-phase split-screen sheet -> {out_png}")
    else:
        print(f"[AshenReel] Warning: key-phase extract failed: {res.stderr[:240]}")


def render_split_screen_motion_reel(arm_obj, created_actions, repo_root, out_mp4, pass_label="PASS 1", reel_seq=None):
    """
    Renders the complete 60 FPS split-screen H.264 `.mp4` motion review reel and cleans
    up all temporary preview objects/actions so the scene remains pristine for FBX export.
    """
    if reel_seq is None:
        reel_seq = DEFAULT_REEL_SEQUENCE

    scene = bpy.context.scene
    os.makedirs(os.path.dirname(os.path.abspath(out_mp4)), exist_ok=True)
    qa_dir = os.path.dirname(os.path.abspath(out_mp4))
    tmp_fp = os.path.join(qa_dir, "__tmp_reel_fp.mp4")
    tmp_side = os.path.join(qa_dir, "__tmp_reel_side.mp4")

    # Remember original objects & world so we leave scene spotless
    keep_objs = set(scene.objects)
    orig_world = scene.world

    # 1. Attach preview weapons & build visual references
    weapon_objs = _attach_preview_weapons(arm_obj, repo_root)
    # CRITICAL: Restore 60 FPS immediately after FBX imports!
    scene.render.fps = 60
    scene.render.fps_base = 1.0

    ghost_objs = _build_body_reference_ghost(scene)
    enemy_obj = _build_fp_target_silhouette(scene)

    # 2. Stitch all actions into one continuous 60 FPS reel action
    combined_act, total_frames, timeline_segments = _bake_combined_reel_action(arm_obj, created_actions, reel_seq)
    trail_objs = _build_blade_tip_trail(scene, arm_obj, total_frames)

    arm_obj.animation_data.action = combined_act
    scene.frame_start = 1
    scene.frame_end = total_frames
    scene.frame_step = 1

    # 3. Configure fast, crisp EEVEE 60 FPS H.264 video rendering
    scene.render.engine = "BLENDER_EEVEE"
    if hasattr(scene.eevee, "taa_render_samples"):
        scene.eevee.taa_render_samples = 4
    scene.render.resolution_x = 640
    scene.render.resolution_y = 360
    scene.render.resolution_percentage = 100
    scene.render.fps = 60
    scene.render.fps_base = 1.0
    scene.view_settings.view_transform = "AgX"

    img_s = scene.render.image_settings
    if hasattr(img_s, "media_type"):
        img_s.media_type = "VIDEO"
    else:
        img_s.file_format = "FFMPEG"
    scene.render.ffmpeg.format = "MPEG4"
    scene.render.ffmpeg.codec = "H264"
    scene.render.ffmpeg.constant_rate_factor = "MEDIUM"
    scene.render.ffmpeg.ffmpeg_preset = "REALTIME"

    # Studio lighting (dark slate background so gleaming forged steel pops!)
    world = bpy.data.worlds.new("__Reel_World")
    scene.world = world
    world.use_nodes = True
    bg = world.node_tree.nodes.get("Background")
    if bg:
        bg.inputs["Color"].default_value = (0.04, 0.045, 0.055, 1.0)
        bg.inputs["Strength"].default_value = 0.90

    def add_light(name, loc, target, energy, color, size=1.6):
        ld = bpy.data.lights.new(name, "AREA")
        ld.energy = energy
        ld.color = color
        ld.size = size
        lo = bpy.data.objects.new(name, ld)
        scene.collection.objects.link(lo)
        lo.location = Vector(loc)
        lo.rotation_euler = (Vector(target) - Vector(loc)).to_track_quat("-Z", "Y").to_euler()
        return lo

    add_light("__Reel_Key",  (1.2, 1.4, 1.5), (0.0, 0.45, 0.25), 140.0, (1.0, 0.90, 0.76))
    add_light("__Reel_Fill", (-1.2, 1.0, 0.9), (0.0, 0.45, 0.25), 85.0, (0.72, 0.84, 1.0))
    add_light("__Reel_Back", (0.2, -1.2, 1.3), (0.0, 0.30, 0.25), 70.0, (0.88, 0.92, 1.0))

    # Camera A: Exact 92-deg Horizontal FOV First-Person Camera (1:1 with AshenCharacter.cpp)
    cam_fp_d = bpy.data.cameras.new("__Reel_Cam_FP")
    cam_fp_d.lens_unit = "FOV"
    cam_fp_d.angle = math.radians(92.0)
    cam_fp_d.clip_start = 0.01
    cam_fp_o = bpy.data.objects.new("__Reel_Cam_FP", cam_fp_d)
    scene.collection.objects.link(cam_fp_o)
    cam_fp_o.location = Vector((0.0, -0.104, 0.458))
    cam_fp_o.rotation_euler = (Vector((0.0, 1.0, 0.458)) - cam_fp_o.location).to_track_quat("-Z", "Y").to_euler()

    # Camera B: Elevated 3/4 Right-Side View showing body ghost, arm reach, and full swing arcs
    cam_side_d = bpy.data.cameras.new("__Reel_Cam_Side")
    cam_side_d.lens = 36.0
    cam_side_d.clip_start = 0.02
    cam_side_o = bpy.data.objects.new("__Reel_Cam_Side", cam_side_d)
    scene.collection.objects.link(cam_side_o)
    cam_side_o.location = Vector((1.85, 0.92, 0.86))
    cam_side_o.rotation_euler = (Vector((0.02, 0.34, 0.26)) - cam_side_o.location).to_track_quat("-Z", "Y").to_euler()

    # --- Render Pass A: FP 92° FOV (hide body ghost & trail beads, show enemy silhouette) ---
    for o in ghost_objs + trail_objs:
        o.hide_render = True
    enemy_obj.hide_render = False
    scene.camera = cam_fp_o
    scene.render.filepath = tmp_fp
    print(f"[AshenReel] Rendering FP 92-deg pass ({total_frames} frames @ 60 FPS)...")
    bpy.ops.render.render(animation=True)

    # --- Render Pass B: 3/4 Side View (show body ghost & trail beads, hide distant enemy) ---
    for o in ghost_objs + trail_objs:
        o.hide_render = False
    enemy_obj.hide_render = True
    scene.camera = cam_side_o
    scene.render.filepath = tmp_side
    print(f"[AshenReel] Rendering 3/4 Side pass ({total_frames} frames @ 60 FPS)...")
    bpy.ops.render.render(animation=True)

    # --- Compose split-screen H.264 MP4 with HUD overlays via ffmpeg ---
    print(f"[AshenReel] Compositing split-screen 60 FPS MP4 -> {out_mp4}")
    _compose_split_screen_mp4(tmp_fp, tmp_side, out_mp4, timeline_segments, total_frames, pass_label)

    # Also extract a compact split-screen phase breakdown grid from the exact MP4
    # so sub-second Windup/Active/Follow-Through frames can be inspected alongside watching the MP4!
    _extract_phase_grid_png(out_mp4, timeline_segments)

    # Cleanup temp videos & all temporary Blender scene objects/actions
    for p in (tmp_fp, tmp_side):
        if os.path.exists(p):
            os.remove(p)

    arm_obj.animation_data.action = None
    bpy.data.actions.remove(combined_act, do_unlink=True)
    for o in list(scene.objects):
        if o not in keep_objs:
            if o.animation_data and o.animation_data.action:
                act_tmp = o.animation_data.action
                o.animation_data.action = None
                if act_tmp.name not in created_actions:
                    bpy.data.actions.remove(act_tmp, do_unlink=True)
            bpy.data.objects.remove(o, do_unlink=True)
    # Remove any leftover temporary trail/reel actions before FBX export
    for act in list(bpy.data.actions):
        if act.name.startswith("__Reel_"):
            bpy.data.actions.remove(act, do_unlink=True)
    scene.world = orig_world
    bpy.data.worlds.remove(world, do_unlink=True)

    # Reset render settings to clean PNG + 60 FPS defaults
    if hasattr(img_s, "media_type"):
        img_s.media_type = "IMAGE"
    img_s.file_format = "PNG"
    scene.render.fps = 60
    scene.render.fps_base = 1.0
    print(f"[AshenReel] Saved 60 FPS Motion Review Reel -> {out_mp4}")
    return out_mp4
