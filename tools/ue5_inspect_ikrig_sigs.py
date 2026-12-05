import json, os, unreal

out = {}

# 1. Inspect Manny hand_r / lowerarm_l reference pose bone transforms via IKRigController!
manny = unreal.load_asset("/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple.SKM_Manny_Simple")
asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
ik_factory = unreal.IKRigDefinitionFactory()
ik_pkg = "/Game/Art/Characters/Mannequins/Rigs"
ik_name = "IK_Manny_Auto"
ik_path = f"{ik_pkg}/{ik_name}.{ik_name}"
ik_rig = unreal.load_asset(ik_path)
if not ik_rig:
    ik_rig = asset_tools.create_asset(ik_name, ik_pkg, unreal.IKRigDefinition, ik_factory)

ctrl = unreal.IKRigController.get_controller(ik_rig)
ctrl.set_skeletal_mesh(manny)

# Print exact ref pose bone transforms in component space
bones = [
    "root", "pelvis", "spine_03", "head",
    "upperarm_r", "lowerarm_r", "hand_r", "index_01_r", "middle_01_r", "pinky_01_r", "thumb_01_r",
    "upperarm_l", "lowerarm_l", "hand_l", "middle_01_l",
]
bone_info = {}
for b in bones:
    try:
        t = ctrl.get_ref_pose_transform_of_bone(b)
        loc = t.translation
        rot = t.rotation.rotator()
        x_ax = t.rotation.get_axis_x()
        y_ax = t.rotation.get_axis_y()
        z_ax = t.rotation.get_axis_z()
        bone_info[b] = {
            "pos": [round(loc.x, 2), round(loc.y, 2), round(loc.z, 2)],
            "rot": [round(rot.pitch, 1), round(rot.yaw, 1), round(rot.roll, 1)],
            "x": [round(x_ax.x, 3), round(x_ax.y, 3), round(x_ax.z, 3)],
            "y": [round(y_ax.x, 3), round(y_ax.y, 3), round(y_ax.z, 3)],
            "z": [round(z_ax.x, 3), round(z_ax.y, 3), round(z_ax.z, 3)],
        }
    except Exception as e:
        bone_info[b] = str(e)
out["manny_bones"] = bone_info

# Test UE 5.9 Auto-Generated Retarget Definition on Manny!
try:
    auto_ok = ctrl.apply_auto_generated_retarget_definition()
    chains = ctrl.get_retarget_chains()
    out["manny_auto_retarget"] = {
        "ok": bool(auto_ok),
        "retarget_root": str(ctrl.get_retarget_root()),
        "chains": [
            {"name": str(c.chain_name), "start": str(c.start_bone), "end": str(c.end_bone)}
            for c in chains
        ],
    }
    unreal.EditorAssetLibrary.save_asset(ik_path, only_if_is_dirty=False)
except Exception as e:
    out["manny_auto_retarget"] = str(e)

# 2. Check docstrings of key IKRetargeterController & IKRetargetBatchOperation methods
docs = {}
for cls, names in [
    (unreal.IKRetargeterController, ["set_ik_rig", "add_default_ops", "auto_map_chains", "auto_align_all_bones", "get_retarget_op_types", "add_retarget_op", "assign_ik_rig_to_all_ops"]),
    (unreal.IKRetargetBatchOperation, ["duplicate_and_retarget", "run_batch_retarget"]),
    (unreal.Skeleton, ["add_socket", "find_socket"]),
    (unreal.SkeletalMesh, ["add_socket", "find_socket"]),
]:
    for n in names:
        fn = getattr(cls, n, None)
        docs[f"{cls.__name__}.{n}"] = (fn.__doc__[:500] if fn and fn.__doc__ else str(fn))
out["docs"] = docs

# 3. Also check if UE 5.9 Skeleton socket creation API works via SkeletalMeshEditorSubsystem or SkeletalMeshSocket
sock_cls = getattr(unreal, "SkeletalMeshSocket", None)
out["SkeletalMeshSocket_props"] = [m for m in dir(sock_cls) if not m.startswith("_") and any(k in m.lower() for k in ["name", "bone", "rel", "loc", "rot", "scale"])] if sock_cls else None
skm_sub = unreal.get_editor_subsystem(unreal.SkeletalMeshEditorSubsystem) if hasattr(unreal, "SkeletalMeshEditorSubsystem") else None
out["SkeletalMeshEditorSubsystem_sock"] = [m for m in dir(skm_sub) if "socket" in m.lower()] if skm_sub else None

p = r"e:\AshenSpire\Saved\QA\Phase2C\ue59_ikrig_signatures.json"
os.makedirs(os.path.dirname(p), exist_ok=True)
with open(p, "w", encoding="utf-8") as f:
    json.dump(out, f, indent=2)
print("SIGS_WRITTEN:", p)
