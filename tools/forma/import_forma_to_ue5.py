"""
Ashen Spire — Reusable Forma (.glb) -> UE 5.8 Interchange Importer
------------------------------------------------------------------
Usage (headless):
  UnrealEditor-Cmd.exe e:\AshenSpire\AshenSpire.uproject \
    -ExecutePythonScript="e:\AshenSpire\tools\forma\import_forma_to_ue5.py --glb e:\AshenSpire\ArtSource\Exports\SM_Foo.glb --dest /Game/Art/Meshes/Props --name SM_Foo --nanite" \
    -NullRHI -NoSplash -Unattended -NoSound -stdout

Env var fallback (also supported if UE strips script args):
  ASHEN_FORMA_GLB, ASHEN_FORMA_DEST, ASHEN_FORMA_NAME, ASHEN_FORMA_NANITE (1/0)
"""

import argparse
import os
import sys
import unreal

CANONICAL_MI_PATHS = {
    "MI_Ashen_StoneAshlar":     "/Game/Art/Materials/MI_Ashen_StoneAshlar",
    "MI_Ashen_StoneTrim":       "/Game/Art/Materials/MI_Ashen_StoneTrim",
    "MI_Ashen_CathedralFloor":  "/Game/Art/Materials/MI_Ashen_CathedralFloor",
    "MI_Ashen_AgedOak":         "/Game/Art/Materials/MI_Ashen_AgedOak",
    "MI_Ashen_WroughtIron":     "/Game/Art/Materials/MI_Ashen_WroughtIron",
    "MI_Ashen_ForgedSteel":     "/Game/Art/Materials/MI_Ashen_ForgedSteel",
    "MI_Ashen_AgedBronze":      "/Game/Art/Materials/MI_Ashen_AgedBronze",
    "MI_Ashen_WornLeather":     "/Game/Art/Materials/MI_Ashen_WornLeather",
    "MI_Ashen_ShieldFace":      "/Game/Art/Materials/MI_Ashen_ShieldFace",
    "MI_Ashen_SpireObsidian":   "/Game/Art/Materials/MI_Ashen_SpireObsidian",
    "MI_Ashen_Ember_Warm":      "/Game/Art/Materials/MI_Ashen_Ember_Warm",
    "MI_Ashen_Ember_Crimson":   "/Game/Art/Materials/MI_Ashen_Ember_Crimson",
    "MI_Ashen_Crystal_Active":  "/Game/Art/Materials/MI_Ashen_Crystal_Active",
    "MI_Ashen_Crystal_Dormant": "/Game/Art/Materials/MI_Ashen_Crystal_Dormant",
    "MI_Ashen_SoulWisp":        "/Game/Art/Materials/MI_Ashen_SoulWisp",
    "MI_Ashen_RivalPyroArmor":  "/Game/Art/Materials/MI_Ashen_RivalPyroArmor",
    "M_Ashen_EmberGlow":        "/Game/Art/Materials/M_Ashen_EmberGlow",
}


def parse_args():
    parser = argparse.ArgumentParser(add_help=False)
    parser.add_argument("--glb", default=os.environ.get("ASHEN_FORMA_GLB", ""))
    parser.add_argument("--dest", default=os.environ.get("ASHEN_FORMA_DEST", "/Game/Art/Meshes/Props"))
    parser.add_argument("--name", default=os.environ.get("ASHEN_FORMA_NAME", ""))
    parser.add_argument("--nanite", action="store_true", default=os.environ.get("ASHEN_FORMA_NANITE", "0") == "1")
    args, _ = parser.parse_known_args(sys.argv[1:])
    if not args.glb or not os.path.exists(args.glb):
        raise RuntimeError(f"Missing or invalid --glb path: '{args.glb}'")
    if not args.name:
        args.name = os.path.splitext(os.path.basename(args.glb))[0]
    return args


def import_forma_glb(glb_path: str, dest_dir: str, asset_name: str, enable_nanite: bool) -> str:
    dest_dir = dest_dir.rstrip("/")
    final_path = f"{dest_dir}/{asset_name}"

    if unreal.EditorAssetLibrary.does_asset_exist(final_path):
        unreal.EditorAssetLibrary.delete_asset(final_path)

    im = unreal.InterchangeManager.get_interchange_manager_scripted()
    src = im.create_source_data(glb_path)

    pipeline = unreal.new_object(unreal.InterchangeGenericAssetsPipeline)
    mesh_pipe = pipeline.mesh_pipeline
    mat_pipe = pipeline.material_pipeline

    # Combine all Forma scene nodes into 1 StaticMesh while preserving Forma's Weighted Normals
    enum_cls = type(mesh_pipe.get_editor_property("combine_static_meshes_behavior"))
    mesh_pipe.set_editor_property("combine_static_meshes_behavior", enum_cls.ALL)
    mesh_pipe.import_static_meshes = True
    mesh_pipe.build_nanite = bool(enable_nanite)
    try:
        pipeline.common_meshes_properties.recompute_normals = False
        pipeline.common_meshes_properties.recompute_tangents = True
    except Exception:
        pass
    mat_pipe.import_materials = False

    params = unreal.ImportAssetParameters()
    params.is_automated = True
    params.replace_existing = True
    params.override_pipelines = [unreal.SoftObjectPath(pipeline.get_path_name())]

    imported = im.import_asset(dest_dir, src, params)
    static_meshes = [a for a in imported if isinstance(a, unreal.StaticMesh)]
    if len(static_meshes) != 1:
        raise RuntimeError(f"Expected 1 combined StaticMesh, got {len(static_meshes)}: {static_meshes}")

    mesh = static_meshes[0]
    cur_pkg = mesh.get_path_name().split(".")[0]
    if cur_pkg != final_path:
        unreal.EditorAssetLibrary.rename_asset(cur_pkg, final_path)
        mesh = unreal.EditorAssetLibrary.load_asset(final_path)

    # Bind canonical /Game/Art/Materials/MI_Ashen_* instances by slot name
    bindings = []
    for idx, sm_mat in enumerate(mesh.get_editor_property("static_materials")):
        slot = str(sm_mat.material_slot_name)
        bound = None
        for key, mi_path in CANONICAL_MI_PATHS.items():
            if key in slot:
                bound = unreal.EditorAssetLibrary.load_asset(mi_path)
                break
        if bound:
            mesh.set_material(idx, bound)
            bindings.append(f"[{idx}] {slot}->{bound.get_name()}")
        else:
            bindings.append(f"[{idx}] {slot}->UNMATCHED")

    bb = mesh.get_bounding_box()
    size = (bb.max.x - bb.min.x, bb.max.y - bb.min.y, bb.max.z - bb.min.z)
    saved = unreal.EditorAssetLibrary.save_loaded_asset(mesh, only_if_is_dirty=False)
    unreal.log(f"FORMA_IMPORT_PASS: {final_path} saved={saved} nanite={enable_nanite} size_cm=({size[0]:.2f},{size[1]:.2f},{size[2]:.2f}) min=({bb.min.x:.2f},{bb.min.y:.2f},{bb.min.z:.2f}) mats={bindings}")
    return final_path


if __name__ == "__main__":
    cfg = parse_args()
    import_forma_glb(cfg.glb, cfg.dest, cfg.name, cfg.nanite)
