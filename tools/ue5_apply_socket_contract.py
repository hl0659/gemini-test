"""
Ashen Spire — Single-Source-of-Truth UE 5.9 Socket Contract Applier
-------------------------------------------------------------------
Reads tools/pipeline/socket_contract.json and applies all canonical Grip Archetype
sockets onto MHC_JohnAshenSpire_Body AND SK_Ashen_MetaHuman, saving both assets.
No other script should hardcode or overwrite John's socket transforms.
"""
import json
import os
import unreal

CONTRACT_PATH = os.path.join(os.path.dirname(os.path.abspath(__file__)), "pipeline", "socket_contract.json")


def make_ortho_rot(ax_x, ax_y, ax_z):
    vx = unreal.Vector(ax_x[0], ax_x[1], ax_x[2]).normal()
    vz = unreal.Vector(ax_z[0], ax_z[1], ax_z[2]).normal()
    vy = vz.cross(vx).normal()
    vx = vy.cross(vz).normal()
    return unreal.MathLibrary.make_rotation_from_axes(vx, vy, vz)


def apply_contract(target_skm=None):
    with open(CONTRACT_PATH, "r", encoding="utf-8") as f:
        data = json.load(f)

    body_path = data["master_mannequin"]["body_mesh_asset"]
    body_skm = target_skm if target_skm is not None else unreal.EditorAssetLibrary.load_asset(body_path)
    if not body_skm:
        raise RuntimeError(f"Failed to load body SkeletalMesh: {body_path}")

    results = {}
    failures = []

    for sname, spec in data["sk_ashen_metahuman_sockets"].items():
        bone = spec["bone"]
        loc_arr = spec["location_cm"]
        scl_arr = spec.get("scale", [1.0, 1.0, 1.0])
        loc = unreal.Vector(loc_arr[0], loc_arr[1], loc_arr[2])
        rot = make_ortho_rot(spec["axis_x"], spec["axis_y"], spec["axis_z"])
        scl = unreal.Vector(scl_arr[0], scl_arr[1], scl_arr[2])
        ok = bool(unreal.AshenPillar2AssetBuilder.upsert_skeletal_mesh_socket(
            body_skm, sname, bone, loc, rot, scl
        ))
        results[sname] = ok
        if not ok:
            failures.append(f"{sname} -> {bone}")
        print(
            f"SOCKET_CONTRACT_APPLIED: {sname} -> {bone} "
            f"loc=({loc.x:.2f},{loc.y:.2f},{loc.z:.2f}) "
            f"rot=(P={rot.pitch:.1f},Y={rot.yaw:.1f},R={rot.roll:.1f}) ok={ok}"
        )

    for sname, spec in data.get("rpg_accessory_sockets", {}).items():
        bone = spec["bone"]
        loc = unreal.Vector(*spec["location_cm"])
        rot = unreal.Rotator(*spec.get("rotation_pyr", [0.0, 0.0, 0.0]))
        scl = unreal.Vector(*spec.get("scale", [1.0, 1.0, 1.0]))
        ok = bool(unreal.AshenPillar2AssetBuilder.upsert_skeletal_mesh_socket(
            body_skm, sname, bone, loc, rot, scl
        ))
        results[sname] = ok
        if not ok:
            failures.append(f"{sname} -> {bone}")

    if failures:
        raise RuntimeError(f"Socket contract failed on {len(failures)} socket(s): {failures}")

    unreal.EditorAssetLibrary.save_loaded_asset(body_skm, only_if_is_dirty=False)
    if body_skm.skeleton:
        unreal.EditorAssetLibrary.save_loaded_asset(body_skm.skeleton, only_if_is_dirty=False)
    print(f"SOCKET_CONTRACT_SUMMARY={json.dumps(results)}")
    return results


def apply_goblin_contract(target_skm=None):
    with open(CONTRACT_PATH, "r", encoding="utf-8") as f:
        data = json.load(f)

    goblin_cfg = data.get("sk_ashen_goblin_sockets")
    if not goblin_cfg:
        raise RuntimeError("Missing 'sk_ashen_goblin_sockets' in socket_contract.json")

    skm_path = goblin_cfg["body_mesh_asset"]
    skm = target_skm if target_skm is not None else unreal.EditorAssetLibrary.load_asset(skm_path)
    if not skm:
        raise RuntimeError(f"Failed to load Goblin SkeletalMesh: {skm_path}")

    results = {}
    failures = []
    for sname, spec in goblin_cfg["sockets"].items():
        bone = spec["bone"]
        loc = unreal.Vector(*spec["location_cm"])
        rot = make_ortho_rot(spec["axis_x"], spec["axis_y"], spec["axis_z"])
        scl = unreal.Vector(*spec.get("scale", [1.0, 1.0, 1.0]))
        ok = bool(unreal.AshenPillar2AssetBuilder.upsert_skeletal_mesh_socket(skm, sname, bone, loc, rot, scl))
        results[sname] = ok
        if not ok:
            failures.append(f"{sname} -> {bone}")
        print(f"GOBLIN_SOCKET_CONTRACT_APPLIED: {sname} -> {bone} loc=({loc.x:.2f},{loc.y:.2f},{loc.z:.2f}) rot=(P={rot.pitch:.1f},Y={rot.yaw:.1f},R={rot.roll:.1f}) ok={ok}")

    if failures:
        raise RuntimeError(f"Goblin socket contract failed: {failures}")

    unreal.EditorAssetLibrary.save_loaded_asset(skm, only_if_is_dirty=False)
    if skm.skeleton:
        unreal.EditorAssetLibrary.save_loaded_asset(skm.skeleton, only_if_is_dirty=False)
    print(f"GOBLIN_SOCKET_CONTRACT_SUMMARY={json.dumps(results)}")
    return results


def apply_highland_troll_contract(target_skm=None):
    with open(CONTRACT_PATH, "r", encoding="utf-8") as f:
        data = json.load(f)

    troll_cfg = data.get("sk_ashen_highland_troll_sockets")
    if not troll_cfg:
        raise RuntimeError("Missing 'sk_ashen_highland_troll_sockets' in socket_contract.json")

    skm_path = troll_cfg["body_mesh_asset"]
    skm = target_skm if target_skm is not None else unreal.EditorAssetLibrary.load_asset(skm_path)
    if not skm:
        raise RuntimeError(f"Failed to load Highland Troll SkeletalMesh: {skm_path}")

    results = {}
    failures = []
    for sname, spec in troll_cfg["sockets"].items():
        bone = spec["bone"]
        loc = unreal.Vector(*spec["location_cm"])
        rot = make_ortho_rot(spec["axis_x"], spec["axis_y"], spec["axis_z"])
        scl = unreal.Vector(*spec.get("scale", [1.0, 1.0, 1.0]))
        ok = bool(unreal.AshenPillar2AssetBuilder.upsert_skeletal_mesh_socket(skm, sname, bone, loc, rot, scl))
        results[sname] = ok
        if not ok:
            failures.append(f"{sname} -> {bone}")
        print(f"TROLL_SOCKET_CONTRACT_APPLIED: {sname} -> {bone} loc=({loc.x:.2f},{loc.y:.2f},{loc.z:.2f}) rot=(P={rot.pitch:.1f},Y={rot.yaw:.1f},R={rot.roll:.1f}) ok={ok}")

    if failures:
        raise RuntimeError(f"Highland Troll socket contract failed: {failures}")

    unreal.EditorAssetLibrary.save_loaded_asset(skm, only_if_is_dirty=False)
    if skm.skeleton:
        unreal.EditorAssetLibrary.save_loaded_asset(skm.skeleton, only_if_is_dirty=False)
    print(f"TROLL_SOCKET_CONTRACT_SUMMARY={json.dumps(results)}")
    return results


if __name__ == "__main__":
    apply_contract()
    if unreal.EditorAssetLibrary.does_asset_exist("/Game/Art/Characters/Monsters/Goblin_Floor1/SKM_Monster_Goblin_Floor1"):
        apply_goblin_contract()
    if unreal.EditorAssetLibrary.does_asset_exist("/Game/Art/Characters/Monsters/SKM_Monster_HighlandTroll/SKM_Monster_HighlandTroll"):
        apply_highland_troll_contract()
