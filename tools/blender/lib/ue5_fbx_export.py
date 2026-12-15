"""
Ashen Spire — Canonical UE 5.8 FBX Exporter (Blender 5.2)
---------------------------------------------------------
Eliminates recurring Blender -> UE 5.8 regressions:
  - Enforces 1 UU = 1 cm (metric scale_length = 0.01)
  - Explicitly restores scene.render.fps = 60 (fps_base = 1.0) right before
    export_scene.fbx (importing preview FBXs silently resets Blender to 24 FPS)
  - Disables leaf bones and preserves Weighted Normals / tangents
"""

from __future__ import annotations

from pathlib import Path
from typing import Iterable, Optional

import bpy


def enforce_ue5_scene_units_and_fps(fps: int = 60) -> None:
    scene = bpy.context.scene
    scene.unit_settings.system = "METRIC"
    scene.unit_settings.scale_length = 0.01
    scene.render.fps = int(fps)
    scene.render.fps_base = 1.0


def select_only(objects: Iterable[bpy.types.Object], active: Optional[bpy.types.Object] = None) -> None:
    bpy.ops.object.select_all(action="DESELECT")
    obj_list = [o for o in objects if o is not None]
    for obj in obj_list:
        obj.select_set(True)
    if active is not None:
        bpy.context.view_layer.objects.active = active
    elif obj_list:
        bpy.context.view_layer.objects.active = obj_list[0]


def export_static_mesh_fbx(
    filepath: str | Path,
    objects: Iterable[bpy.types.Object],
    use_tangent_space: bool = True,
) -> Path:
    """Export static meshes (plus optional UCX_* hulls) at 1:1 cm into UE 5.8."""
    out = Path(filepath)
    out.parent.mkdir(parents=True, exist_ok=True)
    enforce_ue5_scene_units_and_fps(60)
    select_only(objects)

    bpy.ops.export_scene.fbx(
        filepath=str(out),
        use_selection=True,
        global_scale=1.0,
        apply_unit_scale=True,
        apply_scale_options="FBX_SCALE_NONE",
        axis_forward="-Y",
        axis_up="Z",
        object_types={"MESH"},
        use_mesh_modifiers=True,
        mesh_smooth_type="FACE",
        use_tspace=use_tangent_space,
        bake_anim=False,
        path_mode="COPY",
        embed_textures=False,
    )
    return out


def export_skeletal_mesh_fbx(
    filepath: str | Path,
    armature_obj: bpy.types.Object,
    mesh_objects: Iterable[bpy.types.Object],
    fps: int = 60,
    bake_anim: bool = True,
    bake_all_actions: bool = True,
    bake_nla_strips: bool = False,
) -> Path:
    """Export skeletal mesh + 60 FPS animations to UE 5.8 without leaf bones."""
    out = Path(filepath)
    out.parent.mkdir(parents=True, exist_ok=True)
    # CRITICAL: restore 60 FPS immediately before FBX export!
    enforce_ue5_scene_units_and_fps(fps)
    select_only([armature_obj, *mesh_objects], active=armature_obj)

    bpy.ops.export_scene.fbx(
        filepath=str(out),
        use_selection=True,
        global_scale=1.0,
        apply_unit_scale=True,
        apply_scale_options="FBX_SCALE_NONE",
        axis_forward="-Y",
        axis_up="Z",
        object_types={"ARMATURE", "MESH"},
        use_mesh_modifiers=True,
        mesh_smooth_type="FACE",
        use_tspace=True,
        add_leaf_bones=False,
        primary_bone_axis="Y",
        secondary_bone_axis="X",
        armature_nodetype="NULL",
        bake_anim=bake_anim,
        bake_anim_use_all_bones=True,
        bake_anim_use_nla_strips=bake_nla_strips,
        bake_anim_use_all_actions=bake_all_actions,
        bake_anim_force_startend_keying=True,
        bake_anim_step=1.0,
        bake_anim_simplify_factor=0.0,
        path_mode="COPY",
        embed_textures=False,
    )
    return out


def export_armature_action_fbx(
    filepath: str | Path,
    armature_obj: bpy.types.Object,
    frame_start: int,
    frame_end: int,
    fps: int = 60,
) -> Path:
    """Export the active Action on an armature (no mesh) at exact 1:1 cm and 60 FPS for UE 5.9."""
    out = Path(filepath)
    out.parent.mkdir(parents=True, exist_ok=True)
    enforce_ue5_scene_units_and_fps(fps)
    scene = bpy.context.scene
    scene.frame_start = int(frame_start)
    scene.frame_end = int(frame_end)
    scene.frame_set(int(frame_start))
    select_only([armature_obj], active=armature_obj)

    bpy.ops.export_scene.fbx(
        filepath=str(out),
        use_selection=True,
        global_scale=1.0,
        apply_unit_scale=True,
        apply_scale_options="FBX_SCALE_NONE",
        axis_forward="-Y",
        axis_up="Z",
        object_types={"ARMATURE"},
        add_leaf_bones=False,
        primary_bone_axis="Y",
        secondary_bone_axis="X",
        armature_nodetype="NULL",
        bake_anim=True,
        bake_anim_use_all_bones=True,
        bake_anim_use_nla_strips=False,
        bake_anim_use_all_actions=False,
        bake_anim_force_startend_keying=True,
        bake_anim_step=1.0,
        bake_anim_simplify_factor=0.0,
        path_mode="AUTO",
        embed_textures=False,
    )
    if not out.is_file() or out.stat().st_size == 0:
        raise RuntimeError(f"Failed exporting armature action FBX: {out}")
    return out
