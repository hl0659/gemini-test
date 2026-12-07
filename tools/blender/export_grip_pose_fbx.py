"""Export a saved hand pose (grip_reference_poses.json) as a 2-key, 1-pose FBX animation for SK_Ashen_MetaHuman.

Run inside Blender with John_Preview.blend open (armature "John_Body_root", imported from
ArtSource/Characters/JohnAshenSpire/MHC_JohnAshenSpire_Body.fbx):
    exec(open(r"<repo>/tools/blender/export_grip_pose_fbx.py").read())
    result = export_grip_pose("step6_four_fingers_pressed", "A_John_Grip_ArmingSword")

Works on a temporary copy of the armature: the posing scene is not changed. Every bone except the saved
hand bones stays at rest pose, so in UE any non-hand bone that differs from the ref pose means the
round trip mangled the skeleton (checked by tools/ue5_import_hand_poses.py).
"""
import bpy, json, os

_REPO = os.path.normpath(os.path.join(os.path.dirname(bpy.data.filepath), *[".."] * 4))
POSES_JSON = os.path.join(_REPO, "tools", "blender", "grip_reference_poses.json")
OUT_DIR = os.path.join(_REPO, "ArtSource", "Exports", "Anims")


def export_grip_pose(pose_name, anim_name, arm_name="John_Body_root"):
    from mathutils import Quaternion
    poses = json.load(open(POSES_JSON))
    if pose_name not in poses:
        raise KeyError(f"pose {pose_name!r} not in {POSES_JSON}")
    quats = poses[pose_name]["bone_local_quat_wxyz"]
    src = bpy.data.objects[arm_name]
    missing = [b for b in quats if b not in src.pose.bones]
    if missing:
        raise KeyError(f"bones missing on {arm_name}: {missing[:5]}")

    # "Armature" is the name Blender's FBX exporter folds away, so UE sees "root" as the top bone.
    arm = src.copy(); arm.data = src.data.copy(); arm.animation_data_clear(); arm.name = "Armature"
    bpy.context.scene.collection.objects.link(arm)
    try:
        for pb in arm.pose.bones:
            pb.rotation_mode = 'QUATERNION'
            pb.location = (0, 0, 0); pb.scale = (1, 1, 1)
            pb.rotation_quaternion = Quaternion(quats[pb.name]) if pb.name in quats else Quaternion()
        act = bpy.data.actions.new(anim_name)
        arm.animation_data_create().action = act
        for f in (0, 1):
            for pb in arm.pose.bones:
                pb.keyframe_insert("rotation_quaternion", frame=f)
                pb.keyframe_insert("location", frame=f)
        scn = bpy.context.scene
        old_range = (scn.frame_start, scn.frame_end)
        scn.frame_start, scn.frame_end = 0, 1

        for o in bpy.context.view_layer.objects:
            o.select_set(False)
        arm.select_set(True); bpy.context.view_layer.objects.active = arm
        os.makedirs(OUT_DIR, exist_ok=True)
        out = os.path.join(OUT_DIR, anim_name + ".fbx")
        if os.path.exists(out):
            os.remove(out)
        bpy.ops.export_scene.fbx(filepath=out, use_selection=True, object_types={'ARMATURE'},
                                 add_leaf_bones=False, primary_bone_axis='Y', secondary_bone_axis='X',
                                 bake_anim=True, bake_anim_use_all_actions=False, bake_anim_use_nla_strips=False,
                                 bake_anim_force_startend_keying=True, bake_anim_simplify_factor=0.0,
                                 apply_scale_options='FBX_SCALE_NONE', use_armature_deform_only=False)
        scn.frame_start, scn.frame_end = old_range
        if not os.path.exists(out) or os.path.getsize(out) == 0:
            raise RuntimeError(f"FBX export produced no file: {out}")
        return {"fbx": out, "bytes": os.path.getsize(out), "posed_bones": len(quats)}
    finally:
        act = arm.animation_data.action if arm.animation_data else None
        data = arm.data
        bpy.data.objects.remove(arm)
        bpy.data.armatures.remove(data)
        if act:
            bpy.data.actions.remove(act)
