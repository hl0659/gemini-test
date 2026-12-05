"""
Sets lossless Nanite fallback (fallback_target=PERCENT_TRIANGLES, fallback_percent_triangles=1.0)
on all static meshes under /Game/Art/Meshes/Architecture and /Game/Art/Meshes/Props so thin
Gothic tracery, iron portcullis bars, and archivolts never decimate into sawtooth fallback
geometry in SceneCapture2D, Lumen ray-traced reflections, or shadows.
"""
import unreal

EAL = unreal.EditorAssetLibrary
SM_SUB = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)

FOLDERS = [
    "/Game/Art/Meshes/Architecture",
    "/Game/Art/Meshes/Props",
]

fixed = 0
for folder in FOLDERS:
    for path in EAL.list_assets(folder, recursive=True, include_folder=False):
        sm = EAL.load_asset(path)
        if not isinstance(sm, unreal.StaticMesh):
            continue
        ns = sm.get_editor_property("nanite_settings")
        ns.set_editor_property("enabled", True)
        ns.set_editor_property("fallback_target", unreal.NaniteFallbackTarget.PERCENT_TRIANGLES)
        ns.set_editor_property("fallback_percent_triangles", 1.0)
        ns.set_editor_property("fallback_relative_error", 0.0)
        SM_SUB.set_nanite_settings(sm, ns, apply_changes=True)
        EAL.save_loaded_asset(sm, only_if_is_dirty=False)
        fixed += 1
        print(f"[NANITE_FIX] {path} -> enabled=True fallback=100% tris")

print(f"NANITE_FALLBACK_FIX_PASS count={fixed}")
