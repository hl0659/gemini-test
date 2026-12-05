#!/usr/bin/env python3
"""
Ashen Spire — Stage 2 Pillar 3 Rival Climber Animation Polish & CastEmber
-------------------------------------------------------------------------
Loads `ArtSource/Blends/SKM_Enemy_Swordsman.blend` directly (0 mesh rebuild),
authors smoother, deliberately telegraphed 60 FPS attack animations (10-12 frame
peak windup anticipation holds for unmistakable timed parries) + brand-new
`A_Enemy_CastEmber` for the Rival Pyromancer, and exports each clip at its EXACT
frame range (no 120f padding!) to `ArtSource/Exports/RivalAnims/` in 1:1 cm.
"""

from __future__ import annotations

import os
import sys
from pathlib import Path

import bpy
from mathutils import Matrix, Vector

REPO_ROOT = Path(r"e:\AshenSpire")
sys.path.insert(0, str(REPO_ROOT / "tools" / "blender"))

import build_enemy_swordsman as bes
import ashen_normalize_qa as qa


def main():
    blend_path = REPO_ROOT / "ArtSource" / "Blends" / "SKM_Enemy_Swordsman.blend"
    bpy.ops.wm.open_mainfile(filepath=str(blend_path))
    arm_obj = [o for o in bpy.data.objects if o.type == "ARMATURE"][0]

    # Match exact GUARD & pose helper from build_enemy_swordsman.py
    GUARD = {
        "pelvis_off":   Vector((0.00, 0.00, -0.04)),
        "torso_yaw":    -12.0,
        "torso_pitch":   6.0,
        "torso_roll":    0.0,
        "head_yaw":      0.0,
        "head_pitch":   -4.0,
        "head_roll":     0.0,
        "hand_r":       Vector((0.32, 0.26, 1.18)),
        "blade_dir":    Vector((-0.18, 0.62, 0.76)).normalized(),
        "blade_edge":   Vector((-0.30, 0.78, -0.55)).normalized(),
        "elbow_r_pole": Vector((0.52, -0.04, 1.02)),
        "hand_l":       Vector((-0.22, 0.38, 1.24)),
        "shield_up":    Vector((0.12, -0.08, 0.99)).normalized(),
        "shield_fwd":   Vector((-0.34, 0.93, 0.10)).normalized(),
        "elbow_l_pole": Vector((-0.48, 0.14, 1.06)),
        "foot_r":       Vector(( 0.18, -0.14, 0.09)),
        "foot_l":       Vector((-0.16,  0.14, 0.09)),
    }

    def pose(**kw):
        p = {k: (v.copy() if hasattr(v, "copy") else v) for k, v in GUARD.items()}
        for k, v in kw.items():
            if k in ("blade_dir", "blade_edge", "shield_up", "shield_fwd"):
                p[k] = Vector(v).normalized()
            elif isinstance(v, (int, float)):
                p[k] = float(v)
            else:
                p[k] = Vector(v)
        return p

    es = bes.ease_smooth
    eio = bes.ease_inout_cubic
    eo = bes.ease_out_cubic

    specs = {}

    # 1. SlashRight (72f = 1.20s): 26f windup -> 10f clear parry hold -> 10f explosive horizontal slash -> 26f smooth follow-through
    wind_r = pose(
        pelvis_off=(0.05, -0.10, -0.06), torso_yaw=-50.0, torso_pitch=3.0,
        hand_r=(0.60, -0.14, 1.42),
        blade_dir=(0.88, -0.34, 0.34),
        blade_edge=(-0.38, 0.68, 0.63),
        elbow_r_pole=(0.64, -0.28, 1.28),
        hand_l=(-0.18, 0.42, 1.24),
        foot_r=(0.23, -0.24, 0.09), foot_l=(-0.16, 0.16, 0.09),
    )
    mid_r = pose(
        pelvis_off=(-0.02, 0.14, -0.08), torso_yaw=24.0, torso_pitch=12.0,
        hand_r=(0.02, 0.56, 1.26),
        blade_dir=(-0.48, 0.86, 0.14),
        blade_edge=(-0.86, -0.48, 0.08),
        elbow_r_pole=(0.36, 0.24, 1.12),
        hand_l=(-0.30, 0.24, 1.18),
        foot_r=(0.18, -0.08, 0.09), foot_l=(-0.18, 0.24, 0.09),
    )
    end_r = pose(
        pelvis_off=(-0.04, 0.18, -0.09), torso_yaw=42.0, torso_pitch=14.0,
        hand_r=(-0.34, 0.40, 1.14),
        blade_dir=(-0.86, 0.42, -0.28),
        blade_edge=(-0.44, -0.84, -0.30),
        elbow_r_pole=(0.08, 0.30, 1.06),
        hand_l=(-0.36, 0.16, 1.16),
        foot_r=(0.18, -0.06, 0.09), foot_l=(-0.18, 0.24, 0.09),
    )
    specs["A_Enemy_SlashRight"] = (1, 72, [
        (1,  GUARD, None),
        (26, wind_r, eio),
        (36, wind_r, es),   # 10-frame clear anticipation hold!
        (42, mid_r,  eo),
        (48, end_r,  es),
        (56, end_r,  es),
        (72, GUARD,  eio),
    ])

    # 2. SlashLeft (72f = 1.20s): Wide left coil + 10f hold + snappy L->R cut
    wind_l = pose(
        pelvis_off=(-0.04, -0.08, -0.07), torso_yaw=42.0, torso_pitch=8.0,
        hand_r=(-0.22, 0.34, 1.40),
        blade_dir=(-0.84, -0.26, 0.48),
        blade_edge=(0.40, 0.64, 0.65),
        elbow_r_pole=(0.12, 0.18, 1.24),
        hand_l=(-0.34, 0.22, 1.12),
        foot_r=(0.18, -0.18, 0.09), foot_l=(-0.18, 0.16, 0.09),
    )
    mid_l = pose(
        pelvis_off=(0.02, 0.14, -0.08), torso_yaw=-26.0, torso_pitch=10.0,
        hand_r=(0.24, 0.56, 1.24),
        blade_dir=(0.48, 0.86, 0.14),
        blade_edge=(0.86, -0.48, 0.08),
        elbow_r_pole=(0.46, 0.16, 1.12),
        hand_l=(-0.20, 0.36, 1.24),
        foot_r=(0.22, 0.08, 0.09), foot_l=(-0.16, 0.14, 0.09),
    )
    end_l = pose(
        pelvis_off=(0.05, 0.16, -0.09), torso_yaw=-44.0, torso_pitch=12.0,
        hand_r=(0.54, 0.26, 1.12),
        blade_dir=(0.88, 0.34, -0.32),
        blade_edge=(0.36, -0.88, -0.28),
        elbow_r_pole=(0.56, -0.06, 1.06),
        hand_l=(-0.16, 0.42, 1.24),
        foot_r=(0.22, 0.10, 0.09), foot_l=(-0.16, 0.14, 0.09),
    )
    specs["A_Enemy_SlashLeft"] = (1, 72, [
        (1,  GUARD, None),
        (26, wind_l, eio),
        (36, wind_l, es),
        (42, mid_l,  eo),
        (48, end_l,  es),
        (56, end_l,  es),
        (72, GUARD,  eio),
    ])

    # 3. Overhead (84f = 1.40s): Towering crown raise + 12f unmistakable parry hold + crushing downward cleave
    wind_oh = pose(
        pelvis_off=(0.00, -0.10, -0.02), torso_yaw=-14.0, torso_pitch=-14.0,
        head_pitch=8.0,
        hand_r=(0.24, 0.02, 1.72),
        blade_dir=(0.10, -0.58, 0.81),
        blade_edge=(-0.08, 0.81, 0.58),
        elbow_r_pole=(0.48, 0.10, 1.48),
        hand_l=(-0.28, 0.28, 1.20),
        foot_r=(0.20, -0.22, 0.09), foot_l=(-0.16, 0.16, 0.09),
    )
    chop_oh = pose(
        pelvis_off=(0.00, 0.22, -0.14), torso_yaw=16.0, torso_pitch=24.0,
        hand_r=(0.06, 0.52, 0.88),
        blade_dir=(-0.08, 0.82, -0.56),
        blade_edge=(0.04, 0.56, 0.82),
        elbow_r_pole=(0.30, 0.28, 1.12),
        hand_l=(-0.34, 0.22, 1.12),
        foot_r=(0.20, -0.02, 0.09), foot_l=(-0.18, 0.26, 0.09),
    )
    specs["A_Enemy_Overhead"] = (1, 84, [
        (1,  GUARD,   None),
        (32, wind_oh, eio),
        (44, wind_oh, es),   # 12-frame dramatic overhead parry/dodge hold!
        (54, chop_oh, eo),
        (64, chop_oh, es),
        (84, GUARD,   eio),
    ])

    # 4. Thrust (66f = 1.10s): Drawn-back hip chamber + 9f hold + crisp straight lunge
    wind_t = pose(
        pelvis_off=(0.04, -0.12, -0.08), torso_yaw=-36.0, torso_pitch=8.0,
        hand_r=(0.36, -0.06, 1.12),
        blade_dir=(-0.06, 0.99, 0.08),
        blade_edge=(0.00, -0.08, 0.99),
        elbow_r_pole=(0.44, -0.30, 1.04),
        hand_l=(-0.18, 0.44, 1.24),
        foot_r=(0.22, -0.24, 0.09), foot_l=(-0.16, 0.18, 0.09),
    )
    lunge_t = pose(
        pelvis_off=(-0.02, 0.24, -0.12), torso_yaw=22.0, torso_pitch=16.0,
        hand_r=(0.06, 0.66, 1.22),
        blade_dir=(-0.02, 0.99, 0.02),
        blade_edge=(0.00, -0.02, 0.99),
        elbow_r_pole=(0.34, 0.26, 1.16),
        hand_l=(-0.32, 0.20, 1.18),
        foot_r=(0.18, -0.10, 0.09), foot_l=(-0.18, 0.28, 0.09),
    )
    specs["A_Enemy_Thrust"] = (1, 66, [
        (1,  GUARD,   None),
        (24, wind_t,  eio),
        (33, wind_t,  es),
        (41, lunge_t, eo),
        (48, lunge_t, es),
        (66, GUARD,   eio),
    ])

    # 5. NEW: A_Enemy_CastEmber (72f = 1.20s — Rival Pyromancer arcane flame gather & hurl!)
    gather = pose(
        pelvis_off=(0.02, -0.08, -0.06), torso_yaw=-26.0, torso_pitch=-6.0,
        hand_r=(0.46, 0.08, 1.38),
        blade_dir=(0.42, 0.34, 0.84),
        blade_edge=(-0.20, 0.92, -0.32),
        elbow_r_pole=(0.56, -0.14, 1.18),
        hand_l=(-0.14, 0.48, 1.46),
        shield_up=(0.0, -0.2, 0.98),
        shield_fwd=(0.0, 0.98, 0.2),
        elbow_l_pole=(-0.44, 0.18, 1.26),
        foot_r=(0.20, -0.20, 0.09), foot_l=(-0.16, 0.16, 0.09),
    )
    cast_release = pose(
        pelvis_off=(-0.02, 0.14, -0.08), torso_yaw=20.0, torso_pitch=10.0,
        hand_r=(0.18, 0.64, 1.32),
        blade_dir=(-0.06, 0.98, 0.16),
        blade_edge=(0.0, -0.16, 0.98),
        elbow_r_pole=(0.38, 0.28, 1.22),
        hand_l=(-0.12, 0.62, 1.34),
        elbow_l_pole=(-0.38, 0.26, 1.22),
        foot_r=(0.18, -0.10, 0.09), foot_l=(-0.18, 0.24, 0.09),
    )
    specs["A_Enemy_CastEmber"] = (1, 72, [
        (1,  GUARD,        None),
        (30, gather,       eio),
        (38, gather,       es),   # Clear glowing ember cast telegraph hold!
        (46, cast_release, eo),
        (54, cast_release, es),
        (72, GUARD,        eio),
    ])

    created = {}
    for aname, (f0, f1, kfs) in specs.items():
        if aname in bpy.data.actions:
            bpy.data.actions.remove(bpy.data.actions[aname])
        act = bpy.data.actions.new(name=aname)
        act.use_fake_user = True
        if not arm_obj.animation_data:
            arm_obj.animation_data_create()
        arm_obj.animation_data.action = act
        for f in range(f0, f1 + 1):
            bes.apply_enemy_pose_frame(arm_obj, f, bes.eval_track(f, kfs))
        created[aname] = (act, f0, f1)

    # Convert to 1:1 cm & export EACH animation cleanly at its exact frame range!
    scene = bpy.context.scene
    scene.unit_settings.system = "METRIC"
    scene.unit_settings.scale_length = 0.01
    scene.unit_settings.length_unit = "CENTIMETERS"

    bpy.ops.object.select_all(action="DESELECT")
    arm_obj.select_set(True)
    bpy.context.view_layer.objects.active = arm_obj
    bpy.ops.object.mode_set(mode="EDIT")
    for eb in arm_obj.data.edit_bones:
        eb.head *= 100.0
        eb.tail *= 100.0
    bpy.ops.object.mode_set(mode="OBJECT")

    qa.scale_action_location_curves([a for a, _, _ in created.values()], 100.0)

    out_dir = REPO_ROOT / "ArtSource" / "Exports" / "RivalAnims"
    out_dir.mkdir(parents=True, exist_ok=True)
    for aname, (act, f0, f1) in created.items():
        arm_obj.animation_data.action = act
        scene.frame_start = f0
        scene.frame_end = f1
        scene.render.fps = 60
        scene.render.fps_base = 1.0
        out_fbx = out_dir / f"{aname}.fbx"
        bpy.ops.object.select_all(action="DESELECT")
        arm_obj.select_set(True)
        bpy.context.view_layer.objects.active = arm_obj
        bpy.ops.export_scene.fbx(
            filepath=str(out_fbx),
            use_selection=True,
            object_types={"ARMATURE"},
            global_scale=1.0,
            apply_unit_scale=True,
            apply_scale_options="FBX_SCALE_NONE",
            axis_forward="-Y",
            axis_up="Z",
            add_leaf_bones=False,
            bake_anim=True,
            bake_anim_use_all_bones=True,
            bake_anim_use_nla_strips=False,
            bake_anim_use_all_actions=False,
            bake_anim_force_startend_keying=True,
            bake_anim_step=1.0,
            bake_anim_simplify_factor=0.0,
            armature_nodetype="NULL",
        )
        print(f"[RivalAnims] Exported exact-length {aname} ({f1}f = {(f1-1)/60.0:.2f}s) -> {out_fbx}")
    print("RIVAL_ANIMS_PILLAR3_PASS")


if __name__ == "__main__":
    main()
