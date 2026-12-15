"""Shared headless UE 5.9 FBX AnimSequence importer for Ashen Spire Python tools.

Used by tools/ue5_import_1p_anims.py and tools/ue5_import_goblin_skitter_loco.py (and future Wave 2
monster anim importers) so FBX import options, skeleton validation, retarget_source_asset, root-lock,
and fail-closed asset saving live in one place.
"""
from __future__ import annotations

from pathlib import Path

import unreal


def import_fbx_anim_sequence(
    fbx_path: str | Path,
    dest_dir: str,
    asset_name: str,
    skeleton,
    *,
    retarget_source_mesh=None,
    sample_rate: int | None = None,
    frame_range: tuple[int, int] | None = None,
    enable_root_motion: bool | None = None,
    force_root_lock: bool | None = None,
    convert_scene: bool | None = None,
    do_not_import_curve_with_zero: bool | None = None,
    save: bool = True,
):
    """Import one animation-only FBX onto `skeleton` at `<dest_dir>/<asset_name>` and fail closed on error."""
    src = Path(fbx_path)
    if not src.is_file():
        raise RuntimeError(f"Missing animation FBX: {src}")

    eal = unreal.EditorAssetLibrary
    eal.make_directory(dest_dir)

    ui = unreal.FbxImportUI()
    ui.set_editor_property("import_mesh", False)
    ui.set_editor_property("import_as_skeletal", True)
    ui.set_editor_property("import_animations", True)
    ui.set_editor_property("import_materials", False)
    ui.set_editor_property("import_textures", False)
    ui.set_editor_property("skeleton", skeleton)
    ui.set_editor_property("mesh_type_to_import", unreal.FBXImportType.FBXIT_ANIMATION)

    anim_data = ui.anim_sequence_import_data
    anim_data.set_editor_property("import_bone_tracks", True)
    anim_data.set_editor_property("remove_redundant_keys", False)
    if frame_range is not None:
        anim_data.set_editor_property(
            "animation_length", unreal.FBXAnimationLengthImportType.FBXALIT_SET_RANGE
        )
        anim_data.set_editor_property(
            "frame_import_range", unreal.Int32Interval(min=int(frame_range[0]), max=int(frame_range[1]))
        )
    if sample_rate is not None:
        anim_data.set_editor_property("use_default_sample_rate", False)
        anim_data.set_editor_property("custom_sample_rate", int(sample_rate))
    if convert_scene is not None:
        anim_data.set_editor_property("convert_scene", bool(convert_scene))
    if do_not_import_curve_with_zero is not None:
        anim_data.set_editor_property("do_not_import_curve_with_zero", bool(do_not_import_curve_with_zero))

    task = unreal.AssetImportTask()
    task.set_editor_property("filename", str(src))
    task.set_editor_property("destination_path", dest_dir)
    task.set_editor_property("destination_name", asset_name)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("automated", True)
    task.set_editor_property("save", bool(save))
    task.set_editor_property("options", ui)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])

    pkg = f"{dest_dir}/{asset_name}"
    seq = eal.load_asset(pkg)
    if not isinstance(seq, unreal.AnimSequence):
        raise RuntimeError(
            f"FBX import produced no AnimSequence for {pkg}: {task.get_editor_property('imported_object_paths')}"
        )
    if seq.get_skeleton() != skeleton:
        raise RuntimeError(f"Skeleton mismatch on {pkg}: {seq.get_skeleton()} != {skeleton}")

    if retarget_source_mesh is not None:
        seq.set_editor_property("retarget_source_asset", retarget_source_mesh)
        if seq.get_editor_property("retarget_source_asset") != retarget_source_mesh:
            raise RuntimeError(f"{pkg}: failed setting retarget_source_asset to {retarget_source_mesh}")
    if enable_root_motion is not None:
        seq.set_editor_property("enable_root_motion", bool(enable_root_motion))
    if force_root_lock is not None:
        seq.set_editor_property("force_root_lock", bool(force_root_lock))

    if save and not eal.save_loaded_asset(seq, only_if_is_dirty=False):
        raise RuntimeError(f"Failed saving AnimSequence: {pkg}")
    return seq
