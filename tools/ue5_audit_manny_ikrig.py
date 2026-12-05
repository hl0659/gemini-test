import json
import unreal

report = {}

# 1. Inspect Manny mesh & skeleton
manny_path = "/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple.SKM_Manny_Simple"
manny = unreal.load_asset(manny_path)
report["manny_loaded"] = manny is not None
if manny:
    skel = manny.get_editor_property("skeleton")
    report["skeleton_path"] = skel.get_path_name() if skel else None
    bounds = manny.get_bounds()
    report["manny_bounds"] = {
        "origin": [bounds.origin.x, bounds.origin.y, bounds.origin.z],
        "extent": [bounds.box_extent.x, bounds.box_extent.y, bounds.box_extent.z],
    }
    # Check existing sockets
    num_sock = manny.num_sockets() if hasattr(manny, "num_sockets") else 0
    socks = []
    if skel and hasattr(skel, "num_sockets"):
        for i in range(skel.num_sockets()):
            s = skel.get_socket_by_index(i)
            if s:
                socks.append(str(s.socket_name))
    report["skeleton_sockets"] = socks
    # Check bone count via AnimData or SkeletalMesh
    if hasattr(unreal, "AnimationLibrary"):
        pass

# 2. Inspect Sword & Shield static mesh bounds (exact pivot & orientation)
for key, path in [
    ("sword", "/Game/Art/Meshes/Weapons/SM_Weapon_KnightLongsword_01.SM_Weapon_KnightLongsword_01"),
    ("shield", "/Game/Art/Meshes/Weapons/SM_Shield_KnightHeater_01.SM_Shield_KnightHeater_01"),
]:
    sm = unreal.load_asset(path)
    if sm:
        bb = sm.get_bounding_box()
        report[key] = {
            "min": [round(bb.min.x, 2), round(bb.min.y, 2), round(bb.min.z, 2)],
            "max": [round(bb.max.x, 2), round(bb.max.y, 2), round(bb.max.z, 2)],
            "size": [round(bb.max.x - bb.min.x, 2), round(bb.max.y - bb.min.y, 2), round(bb.max.z - bb.min.z, 2)],
        }
    else:
        report[key] = None

# 3. Inspect IKRig / IKRetargeter classes & methods available in UE 5.9 Python
ik_classes = [
    "IKRigDefinition",
    "IKRigController",
    "IKRetargeter",
    "IKRetargeterController",
    "IKRetargetBatchOperation",
    "IKRigDefinitionFactory",
    "IKRetargetFactory",
]
report["ikrig_api"] = {}
for cname in ik_classes:
    cls = getattr(unreal, cname, None)
    if cls:
        methods = [m for m in dir(cls) if not m.startswith("_") and any(k in m.lower() for k in [
            "auto", "create", "retarg", "chain", "bone", "root", "mesh", "ik_rig", "op", "pose", "dup", "run", "add", "set"
        ])]
        report["ikrig_api"][cname] = methods[:60]
    else:
        report["ikrig_api"][cname] = None

# 4. Also check if UE 5.9 Kimodo SOMA skeleton loads
soma_skm = unreal.load_asset("/Kimodo/Characters/Soma/soma_neutral.soma_neutral")
report["soma_neutral_loaded"] = soma_skm is not None

out_path = r"e:\AshenSpire\Saved\QA\Phase2C\ue59_manny_ikrig_audit.json"
import os
os.makedirs(os.path.dirname(out_path), exist_ok=True)
with open(out_path, "w", encoding="utf-8") as f:
    json.dump(report, f, indent=2)
print("AUDIT_WRITTEN:", out_path)
