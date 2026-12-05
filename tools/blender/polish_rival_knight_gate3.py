#!/usr/bin/env python3
"""
Ashen Spire — Gate 3 Rival Knight Mesh Fix & Cinematic 60 FPS Animation Polish
==============================================================================
1. Fixes the inside-out (inverted winding) left greave armor on BOTH
   `SKM_Rival_Greaves` and monolithic `SKM_Enemy_Swordsman` so both legs render
   full Gothic fluted plate in UE 5.8 (zero backface-culled BaseBody tube).
2. Re-authors ALL core Rival Knight combat & locomotion animations at 60 FPS
   with authentic medieval weight, lowered/angled shield guard (keeping visor &
   cuirass readable), asymmetrical living IdleGuard (4.00s), heavy armored
   WalkCombat (1.07s), and hip-led Overhead / Slash / Thrust / Block animations
   with anticipation pre-dips, readable parry holds, blade-tip inertia lag, and
   grounded recovery.
3. Exports fixed meshes + exact-length 60 FPS FBXs (1:1 cm) to
   `ArtSource/Exports/RivalGate3/`.
"""

from __future__ import annotations

import math
import sys
from pathlib import Path

import bmesh
import bpy
from mathutils import Vector

REPO_ROOT = Path(r"e:\AshenSpire")
sys.path.insert(0, str(REPO_ROOT / "tools" / "blender"))

import build_enemy_swordsman as bes
import ashen_normalize_qa as qa


def fix_left_greave_normals(obj: bpy.types.Object) -> tuple[float, float]:
    """Flips inverted face winding on the mirrored left greave (x < -0.02, z < 0.85, mat 0)."""
    me = obj.data
    bm = bmesh.new()
    bm.from_mesh(me)
    bm.faces.ensure_lookup_table()

    # Check before
    l_front = [f for f in bm.faces if f.calc_center_median().x < -0.04 and f.calc_center_median().y > 0.06 and f.calc_center_median().z < 0.85 and f.material_index == 0]
    before_ny = sum(f.normal.y for f in l_front) / max(1, len(l_front))

    if before_ny < 0.0:
        to_flip = [
            f for f in bm.faces
            if f.calc_center_median().x < -0.02
            and f.calc_center_median().z < 0.85
            and f.material_index == 0
        ]
        bmesh.ops.reverse_faces(bm, faces=to_flip)
        bm.normal_update()

    l_front_after = [f for f in bm.faces if f.calc_center_median().x < -0.04 and f.calc_center_median().y > 0.06 and f.calc_center_median().z < 0.85 and f.material_index == 0]
    after_ny = sum(f.normal.y for f in l_front_after) / max(1, len(l_front_after))

    bm.to_mesh(me)
    bm.free()
    me.update()
    print(f"[RIVAL_FIX] {obj.name}: left greave front mean_ny {before_ny:+.3f} -> {after_ny:+.3f}")
    return before_ny, after_ny


def main():
    blend_path = REPO_ROOT / "ArtSource" / "Blends" / "SKM_Enemy_Swordsman.blend"
    bpy.ops.wm.open_mainfile(filepath=str(blend_path))

    arm_obj = [o for o in bpy.data.objects if o.type == "ARMATURE"][0]
    mono_obj = bpy.data.objects["SKM_Enemy_Swordsman"]
    greaves_obj = bpy.data.objects["SKM_Rival_Greaves"]

    # 1. Fix inside-out left greave normals on BOTH modular greaves & monolithic mesh
    fix_left_greave_normals(greaves_obj)
    fix_left_greave_normals(mono_obj)

    # Save the fixed source blend so future scripts inherit clean outward normals!
    bpy.ops.wm.save_as_mainfile(filepath=str(blend_path))
    print(f"[RIVAL_FIX] Saved fixed normals back to {blend_path}")

    # ==========================================================================
    # 2. CINEMATIC ATHLETIC MEDIEVAL GUARD & WEIGHTED 60 FPS ANIMATIONS
    #    - Coiled athletic knee bend (pelvis -8.8cm, wide 44cm combat stance)
    #    - Shield lowered (Z=0.98) & angled forward-left to catch rim/key light
    #      and protect flank without covering visor or cuirass!
    # ==========================================================================
    GUARD = {
        "pelvis_off":   Vector((0.00, 0.01, -0.088)),
        "torso_yaw":    -15.0,
        "torso_pitch":   7.5,
        "torso_roll":   -1.5,
        "head_yaw":      5.0,
        "head_pitch":   -4.5,
        "head_roll":     0.0,
        "hand_r":       Vector((0.35, 0.28, 1.11)),
        "blade_dir":    Vector((-0.12, 0.54, 0.83)).normalized(),
        "blade_edge":   Vector((-0.34, 0.78, -0.52)).normalized(),
        "elbow_r_pole": Vector((0.57, -0.06, 0.95)),
        "hand_l":       Vector((-0.28, 0.34, 0.98)),
        "shield_up":    Vector((0.12, -0.10, 0.988)).normalized(),
        "shield_fwd":   Vector((-0.30, 0.942, 0.15)).normalized(),
        "elbow_l_pole": Vector((-0.55, 0.06, 0.88)),
        "foot_r":       Vector((0.22, -0.22, 0.09)),
        "foot_l":       Vector((-0.19,  0.22, 0.09)),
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
    ei = bes.ease_in_quad

    specs = {}

    # --------------------------------------------------------------------------
    # A. A_Enemy_IdleGuard (240f = 4.00s seamless living combat idle)
    #    Two organic breath cycles + subtle mid-cycle weight-shift onto lead foot
    #    + predatory visor scan + delayed sword/shield inertia!
    # --------------------------------------------------------------------------
    idle_inhale_1 = pose(
        pelvis_off=(0.018, 0.005, -0.064),
        torso_yaw=-10.0, torso_pitch=4.5, torso_roll=1.0,
        head_yaw=-2.0, head_pitch=-2.0,
        hand_r=(0.37, 0.31, 1.155),
        blade_dir=(-0.08, 0.48, 0.87),
        hand_l=(-0.295, 0.36, 1.02),
        shield_fwd=(-0.26, 0.952, 0.17),
    )
    idle_exhale_settle = pose(
        pelvis_off=(-0.032, 0.038, -0.112),
        torso_yaw=-20.0, torso_pitch=10.5, torso_roll=-3.5,
        head_yaw=10.0, head_pitch=-6.5,
        hand_r=(0.33, 0.25, 1.075),
        blade_dir=(-0.18, 0.62, 0.76),
        hand_l=(-0.265, 0.32, 0.945),
        shield_fwd=(-0.34, 0.930, 0.12),
    )
    idle_shift_alert = pose(
        pelvis_off=(-0.042, 0.052, -0.096),
        torso_yaw=-7.5, torso_pitch=7.0, torso_roll=2.5,
        head_yaw=-7.0, head_pitch=-3.5,
        hand_r=(0.38, 0.34, 1.135),
        blade_dir=(-0.06, 0.58, 0.81),
        hand_l=(-0.29, 0.38, 1.015),
        shield_fwd=(-0.22, 0.962, 0.16),
    )
    idle_inhale_2 = pose(
        pelvis_off=(0.014, 0.008, -0.068),
        torso_yaw=-12.5, torso_pitch=5.5, torso_roll=-0.5,
        head_yaw=3.5, head_pitch=-3.0,
        hand_r=(0.36, 0.295, 1.142),
        blade_dir=(-0.10, 0.52, 0.845),
        hand_l=(-0.288, 0.352, 1.008),
    )
    specs["A_Enemy_IdleGuard"] = (1, 240, [
        (1,   GUARD,              None),
        (54,  idle_inhale_1,      eio),
        (114, idle_exhale_settle, eio),
        (158, idle_shift_alert,   eio),
        (202, idle_inhale_2,      eio),
        (240, GUARD,              eio),
    ])

    # --------------------------------------------------------------------------
    # B. A_Enemy_WalkCombat (72f = 1.20s heavy plate-armored stalking march)
    #    True 58cm combat stride, 6.5cm double-support drop, +/-4.5cm lateral hip
    #    weight transfer over stance foot, +/-14 deg opposite thoracic twist,
    #    12cm boot clearance & heavy sword/shield momentum swing!
    # --------------------------------------------------------------------------
    w_contact_l = pose(
        pelvis_off=(-0.042, 0.015, -0.112),
        torso_yaw=-2.0, torso_pitch=12.0, torso_roll=-4.5,
        head_yaw=1.0, head_pitch=-7.5,
        hand_r=(0.30, 0.38, 1.06),
        blade_dir=(-0.20, 0.64, 0.74),
        elbow_r_pole=(0.52, 0.06, 0.92),
        hand_l=(-0.32, 0.24, 0.94),
        shield_fwd=(-0.36, 0.92, 0.14),
        foot_l=(-0.18,  0.30, 0.09),
        foot_r=( 0.20, -0.28, 0.09),
    )
    w_pass_r = pose(
        pelvis_off=(-0.048, 0.025, -0.044),
        torso_yaw=-20.0, torso_pitch=7.0, torso_roll=4.0,
        head_yaw=9.0, head_pitch=-3.5,
        hand_r=(0.40, 0.16, 1.155),
        blade_dir=(-0.06, 0.44, 0.895),
        elbow_r_pole=(0.60, -0.14, 0.98),
        hand_l=(-0.25, 0.39, 1.02),
        shield_fwd=(-0.24, 0.958, 0.16),
        foot_l=(-0.18,  0.00, 0.09),
        foot_r=( 0.20,  0.04, 0.215),
    )
    w_contact_r = pose(
        pelvis_off=(0.044, 0.015, -0.112),
        torso_yaw=-26.0, torso_pitch=12.0, torso_roll=4.5,
        head_yaw=12.0, head_pitch=-7.5,
        hand_r=(0.42, 0.20, 1.065),
        blade_dir=(-0.04, 0.50, 0.865),
        elbow_r_pole=(0.62, -0.12, 0.92),
        hand_l=(-0.23, 0.41, 0.945),
        shield_fwd=(-0.22, 0.962, 0.14),
        foot_l=(-0.18, -0.28, 0.09),
        foot_r=( 0.20,  0.30, 0.09),
    )
    w_pass_l = pose(
        pelvis_off=(0.048, 0.025, -0.044),
        torso_yaw=-6.0, torso_pitch=7.0, torso_roll=-4.0,
        head_yaw=3.0, head_pitch=-3.5,
        hand_r=(0.29, 0.36, 1.155),
        blade_dir=(-0.20, 0.58, 0.79),
        elbow_r_pole=(0.52, 0.05, 0.98),
        hand_l=(-0.31, 0.28, 1.018),
        shield_fwd=(-0.34, 0.928, 0.16),
        foot_l=(-0.18,  0.04, 0.215),
        foot_r=( 0.20,  0.00, 0.09),
    )
    specs["A_Enemy_WalkCombat"] = (1, 72, [
        (1,  w_contact_l, None),
        (18, w_pass_r,    es),
        (36, w_contact_r, es),
        (54, w_pass_l,    es),
        (72, w_contact_l, es),
    ])

    # --------------------------------------------------------------------------
    # C. A_Enemy_Overhead (96f = 1.60s — True Martial Oberhau Executioner Cleave)
    #    Deep crouch gather -> towering Vom Tag hoist CLEAR outside right helm ->
    #    12f tense coiled apex -> bold forward step lunge + diagonal Oberhau
    #    cleave outside left knee (never tucked into belly!) -> recovery.
    # --------------------------------------------------------------------------
    oh_gather = pose(
        pelvis_off=(0.025, -0.05, -0.125),
        torso_yaw=-24.0, torso_pitch=12.5, torso_roll=-3.0,
        head_yaw=8.0, head_pitch=-7.0,
        hand_r=(0.40, 0.18, 1.02),
        blade_dir=(0.04, 0.36, 0.93),
        elbow_r_pole=(0.60, -0.10, 0.92),
        hand_l=(-0.28, 0.36, 0.93),
        shield_fwd=(-0.26, 0.955, 0.14),
        foot_r=(0.24, -0.25, 0.09), foot_l=(-0.19, 0.20, 0.09),
    )
    oh_hoist_mid = pose(
        pelvis_off=(0.02, -0.10, -0.065),
        torso_yaw=-26.0, torso_pitch=-5.0, torso_roll=-4.0,
        head_yaw=10.0, head_pitch=1.0,
        hand_r=(0.44, 0.04, 1.54),
        blade_dir=(0.22, -0.18, 0.958),
        blade_edge=(-0.10, 0.97, 0.20),
        elbow_r_pole=(0.66, 0.02, 1.32),
        hand_l=(-0.30, 0.33, 1.00),
        shield_fwd=(-0.34, 0.93, 0.14),
        foot_r=(0.24, -0.28, 0.09), foot_l=(-0.19, 0.20, 0.09),
    )
    oh_apex = pose(
        pelvis_off=(0.02, -0.14, -0.035),
        torso_yaw=-24.0, torso_pitch=-14.0, torso_roll=-3.5,
        head_yaw=8.0, head_pitch=6.0,
        hand_r=(0.40, -0.06, 1.76),
        blade_dir=(0.18, -0.58, 0.794),
        blade_edge=(-0.08, 0.80, 0.59),
        elbow_r_pole=(0.64, -0.02, 1.50),
        hand_l=(-0.31, 0.30, 0.99),
        shield_fwd=(-0.38, 0.915, 0.14),
        foot_r=(0.25, -0.30, 0.09), foot_l=(-0.19, 0.18, 0.09),
    )
    oh_apex_coil = pose(
        pelvis_off=(0.025, -0.155, -0.045),
        torso_yaw=-26.0, torso_pitch=-15.5, torso_roll=-4.0,
        head_yaw=9.0, head_pitch=7.0,
        hand_r=(0.42, -0.08, 1.79),
        blade_dir=(0.20, -0.64, 0.742),
        blade_edge=(-0.08, 0.75, 0.65),
        elbow_r_pole=(0.66, -0.04, 1.52),
        hand_l=(-0.32, 0.29, 0.98),
        shield_fwd=(-0.40, 0.905, 0.14),
        foot_r=(0.25, -0.30, 0.09), foot_l=(-0.19, 0.18, 0.09),
    )
    oh_plunge = pose(
        pelvis_off=(-0.01, 0.14, -0.125),
        torso_yaw=10.0, torso_pitch=15.0, torso_roll=2.5,
        head_yaw=-4.0, head_pitch=-6.0,
        hand_r=(0.14, 0.60, 1.34),
        blade_dir=(-0.14, 0.90, 0.41),
        blade_edge=(-0.08, 0.41, -0.905),
        elbow_r_pole=(0.44, 0.28, 1.24),
        hand_l=(-0.39, 0.16, 0.95),
        shield_fwd=(-0.62, 0.775, 0.12),
        foot_r=(0.22, -0.10, 0.09), foot_l=(-0.20, 0.34, 0.09),
    )
    oh_slam = pose(
        pelvis_off=(-0.03, 0.27, -0.180),
        torso_yaw=28.0, torso_pitch=25.0, torso_roll=4.5,
        head_yaw=-10.0, head_pitch=-12.0,
        hand_r=(-0.18, 0.56, 0.86),
        blade_dir=(-0.38, 0.72, -0.58),
        blade_edge=(0.16, 0.62, 0.77),
        elbow_r_pole=(0.16, 0.34, 1.08),
        hand_l=(-0.44, 0.06, 0.92),
        shield_fwd=(-0.74, 0.665, 0.10),
        foot_r=(0.22, -0.02, 0.09), foot_l=(-0.20, 0.38, 0.09),
    )
    oh_rebound = pose(
        pelvis_off=(-0.02, 0.23, -0.155),
        torso_yaw=22.0, torso_pitch=20.0, torso_roll=3.0,
        head_yaw=-7.0, head_pitch=-9.0,
        hand_r=(-0.12, 0.54, 0.94),
        blade_dir=(-0.34, 0.76, -0.55),
        blade_edge=(0.14, 0.58, 0.80),
        elbow_r_pole=(0.22, 0.30, 1.10),
        hand_l=(-0.40, 0.14, 0.95),
        shield_fwd=(-0.64, 0.76, 0.12),
        foot_r=(0.22, -0.05, 0.09), foot_l=(-0.20, 0.35, 0.09),
    )
    specs["A_Enemy_Overhead"] = (1, 96, [
        (1,  GUARD,        None),
        (12, oh_gather,    eio),
        (26, oh_hoist_mid, es),
        (40, oh_apex,      eo),
        (52, oh_apex_coil, es),   # 12f unmistakable high-right parry poise hold!
        (57, oh_plunge,    ei),
        (63, oh_slam,      eo),
        (72, oh_rebound,   es),
        (96, GUARD,        eio),
    ])

    # --------------------------------------------------------------------------
    # D. A_Enemy_SlashRight (84f = 1.40s — Heavy Right-to-Left Armored Cleave)
    # --------------------------------------------------------------------------
    sr_coil = pose(
        pelvis_off=(0.05, -0.11, -0.075),
        torso_yaw=-52.0, torso_pitch=3.0, torso_roll=-4.0,
        head_yaw=18.0, head_pitch=-2.0,
        hand_r=(0.60, -0.15, 1.40),
        blade_dir=(0.88, -0.34, 0.33),
        blade_edge=(-0.38, 0.68, 0.63),
        elbow_r_pole=(0.64, -0.28, 1.24),
        hand_l=(-0.22, 0.39, 1.10),
        shield_fwd=(-0.28, 0.95, 0.12),
        foot_r=(0.24, -0.25, 0.09), foot_l=(-0.16, 0.16, 0.09),
    )
    sr_coil_hold = pose(
        pelvis_off=(0.06, -0.12, -0.080),
        torso_yaw=-55.0, torso_pitch=2.0, torso_roll=-4.5,
        head_yaw=20.0, head_pitch=-2.0,
        hand_r=(0.62, -0.17, 1.42),
        blade_dir=(0.90, -0.36, 0.25),
        blade_edge=(-0.36, 0.70, 0.62),
        elbow_r_pole=(0.66, -0.30, 1.26),
        hand_l=(-0.21, 0.40, 1.10),
        shield_fwd=(-0.25, 0.96, 0.12),
        foot_r=(0.24, -0.25, 0.09), foot_l=(-0.16, 0.16, 0.09),
    )
    sr_mid = pose(
        pelvis_off=(-0.02, 0.15, -0.095),
        torso_yaw=24.0, torso_pitch=13.0, torso_roll=3.0,
        head_yaw=-8.0, head_pitch=-5.0,
        hand_r=(0.02, 0.56, 1.24),
        blade_dir=(-0.48, 0.86, 0.14),
        blade_edge=(-0.86, -0.48, 0.08),
        elbow_r_pole=(0.36, 0.24, 1.12),
        hand_l=(-0.34, 0.20, 1.04),
        shield_fwd=(-0.68, 0.72, 0.10),
        foot_r=(0.19, -0.08, 0.09), foot_l=(-0.18, 0.26, 0.09),
    )
    sr_end = pose(
        pelvis_off=(-0.05, 0.19, -0.105),
        torso_yaw=44.0, torso_pitch=15.0, torso_roll=4.0,
        head_yaw=-14.0, head_pitch=-6.0,
        hand_r=(-0.34, 0.39, 1.12),
        blade_dir=(-0.88, 0.38, -0.28),
        blade_edge=(-0.40, -0.86, -0.30),
        elbow_r_pole=(0.08, 0.28, 1.04),
        hand_l=(-0.38, 0.14, 1.02),
        shield_fwd=(-0.74, 0.66, 0.08),
        foot_r=(0.19, -0.06, 0.09), foot_l=(-0.18, 0.27, 0.09),
    )
    specs["A_Enemy_SlashRight"] = (1, 84, [
        (1,  GUARD,        None),
        (28, sr_coil,      eio),
        (38, sr_coil_hold, es),   # 10f readable parry coil!
        (45, sr_mid,       ei),
        (52, sr_end,       eo),
        (60, sr_end,       es),
        (84, GUARD,        eio),
    ])

    # --------------------------------------------------------------------------
    # E. A_Enemy_SlashLeft (84f = 1.40s — Heavy Cross-Body L->R Sweep)
    # --------------------------------------------------------------------------
    sl_coil = pose(
        pelvis_off=(-0.04, -0.09, -0.075),
        torso_yaw=44.0, torso_pitch=8.0, torso_roll=3.5,
        head_yaw=-14.0, head_pitch=-3.0,
        hand_r=(-0.22, 0.33, 1.38),
        blade_dir=(-0.84, -0.26, 0.48),
        blade_edge=(0.40, 0.64, 0.65),
        elbow_r_pole=(0.12, 0.18, 1.22),
        hand_l=(-0.38, 0.16, 1.00),
        shield_fwd=(-0.72, 0.68, 0.10),
        foot_r=(0.19, -0.18, 0.09), foot_l=(-0.18, 0.17, 0.09),
    )
    sl_mid = pose(
        pelvis_off=(0.02, 0.15, -0.095),
        torso_yaw=-26.0, torso_pitch=11.0, torso_roll=-3.0,
        head_yaw=10.0, head_pitch=-4.0,
        hand_r=(0.24, 0.56, 1.22),
        blade_dir=(0.48, 0.86, 0.14),
        blade_edge=(0.86, -0.48, 0.08),
        elbow_r_pole=(0.46, 0.16, 1.12),
        hand_l=(-0.26, 0.34, 1.07),
        foot_r=(0.22, 0.08, 0.09), foot_l=(-0.16, 0.15, 0.09),
    )
    sl_end = pose(
        pelvis_off=(0.05, 0.17, -0.105),
        torso_yaw=-46.0, torso_pitch=13.0, torso_roll=-4.0,
        head_yaw=16.0, head_pitch=-5.0,
        hand_r=(0.54, 0.25, 1.10),
        blade_dir=(0.88, 0.34, -0.32),
        blade_edge=(0.36, -0.88, -0.28),
        elbow_r_pole=(0.58, -0.06, 1.04),
        hand_l=(-0.22, 0.38, 1.09),
        foot_r=(0.22, 0.10, 0.09), foot_l=(-0.16, 0.15, 0.09),
    )
    specs["A_Enemy_SlashLeft"] = (1, 84, [
        (1,  GUARD,   None),
        (28, sl_coil, eio),
        (38, sl_coil, es),
        (45, sl_mid,  ei),
        (52, sl_end,  eo),
        (60, sl_end,  es),
        (84, GUARD,   eio),
    ])

    # --------------------------------------------------------------------------
    # F. A_Enemy_Thrust (78f = 1.30s — Coiled Hip Chamber + Driving Lunge)
    # --------------------------------------------------------------------------
    th_coil = pose(
        pelvis_off=(0.04, -0.14, -0.09),
        torso_yaw=-38.0, torso_pitch=9.0, torso_roll=-2.0,
        head_yaw=14.0, head_pitch=-4.0,
        hand_r=(0.38, -0.08, 1.10),
        blade_dir=(-0.05, 0.99, 0.08),
        blade_edge=(0.00, -0.08, 0.99),
        elbow_r_pole=(0.46, -0.32, 1.02),
        hand_l=(-0.22, 0.40, 1.10),
        shield_fwd=(-0.28, 0.95, 0.12),
        foot_r=(0.23, -0.26, 0.09), foot_l=(-0.16, 0.18, 0.09),
    )
    th_lunge = pose(
        pelvis_off=(-0.02, 0.25, -0.13),
        torso_yaw=22.0, torso_pitch=17.0, torso_roll=2.5,
        head_yaw=-8.0, head_pitch=-8.0,
        hand_r=(0.06, 0.67, 1.20),
        blade_dir=(-0.02, 0.99, 0.02),
        blade_edge=(0.00, -0.02, 0.99),
        elbow_r_pole=(0.34, 0.26, 1.14),
        hand_l=(-0.34, 0.18, 1.04),
        shield_fwd=(-0.66, 0.74, 0.10),
        foot_r=(0.19, -0.10, 0.09), foot_l=(-0.18, 0.29, 0.09),
    )
    specs["A_Enemy_Thrust"] = (1, 78, [
        (1,  GUARD,    None),
        (26, th_coil,  eio),
        (36, th_coil,  es),
        (44, th_lunge, eo),
        (53, th_lunge, es),
        (78, GUARD,    eio),
    ])

    # --------------------------------------------------------------------------
    # G. A_Enemy_Block (48f = 0.80s — Braced Heater Shield Fortress Guard)
    # --------------------------------------------------------------------------
    blk_brace = pose(
        pelvis_off=(-0.02, -0.06, -0.09),
        torso_yaw=-6.0, torso_pitch=11.0, torso_roll=-3.0,
        head_yaw=2.0, head_pitch=-6.0,
        hand_r=(0.38, 0.18, 1.16),
        blade_dir=(0.08, 0.42, 0.90),
        hand_l=(-0.12, 0.45, 1.20),
        shield_up=(0.06, -0.08, 0.995),
        shield_fwd=(-0.12, 0.985, 0.12),
        elbow_l_pole=(-0.44, 0.18, 1.04),
        foot_r=(0.22, -0.22, 0.09), foot_l=(-0.17, 0.18, 0.09),
    )
    blk_brace_mid = {k: (v.copy() if hasattr(v, "copy") else v) for k, v in blk_brace.items()}
    blk_brace_mid["pelvis_off"] = Vector((-0.02, -0.055, -0.082))
    specs["A_Enemy_Block"] = (1, 48, [
        (1,  blk_brace,     None),
        (24, blk_brace_mid, es),
        (48, blk_brace,     es),
    ])

    # --------------------------------------------------------------------------
    # H. A_Enemy_CastEmber (78f = 1.30s — Preserved for Rival Pyromancer)
    # --------------------------------------------------------------------------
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
    specs["A_Enemy_CastEmber"] = (1, 78, [
        (1,  GUARD,        None),
        (30, gather,       eio),
        (40, gather,       es),
        (48, cast_release, eo),
        (58, cast_release, es),
        (78, GUARD,        eio),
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

    # ==========================================================================
    # 3. CONVERT RIG + FIXED MESHES + ACTIONS TO 1:1 UE 5.8 CENTIMETERS
    # ==========================================================================
    scene = bpy.context.scene
    scene.unit_settings.system = "METRIC"
    scene.unit_settings.scale_length = 0.01
    scene.unit_settings.length_unit = "CENTIMETERS"

    # Scale mesh objects 100x
    for m_obj in [mono_obj, greaves_obj]:
        bpy.ops.object.select_all(action="DESELECT")
        m_obj.select_set(True)
        bpy.context.view_layer.objects.active = m_obj
        m_obj.scale = (100.0, 100.0, 100.0)
        bpy.ops.object.transform_apply(location=False, rotation=False, scale=True)

    # Scale armature bones 100x safely (snapshot head/tail/roll with use_connect=False!)
    bpy.ops.object.select_all(action="DESELECT")
    arm_obj.select_set(True)
    bpy.context.view_layer.objects.active = arm_obj
    bpy.ops.object.mode_set(mode="EDIT")
    snap = {eb.name: (eb.head.copy(), eb.tail.copy(), eb.roll) for eb in arm_obj.data.edit_bones}
    for eb in arm_obj.data.edit_bones:
        eb.use_connect = False
    for eb in arm_obj.data.edit_bones:
        h, t, r = snap[eb.name]
        eb.head = h * 100.0
        eb.tail = t * 100.0
        eb.roll = r
    bpy.ops.object.mode_set(mode="OBJECT")

    qa.scale_action_location_curves([a for a, _, _ in created.values()], 100.0)

    out_dir = REPO_ROOT / "ArtSource" / "Exports" / "RivalGate3"
    out_dir.mkdir(parents=True, exist_ok=True)

    # Export fixed skeletal meshes (in rest pose!)
    arm_obj.animation_data.action = None
    for pb in arm_obj.pose.bones:
        pb.location = (0.0, 0.0, 0.0)
        pb.rotation_quaternion = (1.0, 0.0, 0.0, 0.0)
        pb.scale = (1.0, 1.0, 1.0)

    for m_obj, fname in [(mono_obj, "SKM_Enemy_Swordsman.fbx"), (greaves_obj, "SKM_Rival_Greaves.fbx")]:
        scene.render.fps = 60
        scene.render.fps_base = 1.0
        bpy.ops.object.select_all(action="DESELECT")
        arm_obj.select_set(True)
        m_obj.select_set(True)
        bpy.context.view_layer.objects.active = arm_obj
        out_fbx = out_dir / fname
        bpy.ops.export_scene.fbx(
            filepath=str(out_fbx),
            use_selection=True,
            object_types={"ARMATURE", "MESH"},
            global_scale=1.0,
            apply_unit_scale=True,
            apply_scale_options="FBX_SCALE_NONE",
            axis_forward="-Y",
            axis_up="Z",
            add_leaf_bones=False,
            mesh_smooth_type="FACE",
            bake_anim=False,
            armature_nodetype="NULL",
        )
        print(f"[RIVAL_GATE3] Exported fixed mesh -> {out_fbx}")

    # Export each exact-length 60 FPS animation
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
        print(f"[RIVAL_GATE3] Exported 60 FPS {aname} ({f1}f = {(f1-1)/60.0:.2f}s) -> {out_fbx}")

    print("RIVAL_GATE3_BLENDER_PASS")


if __name__ == "__main__":
    main()
