"""
Ashen Spire - import the Forma arming sword (ArtSource/Forma/SM_Weapon_ArmingSword_01.glb, built from
tools/forma/build_arming_sword.forma) as /Game/Art/Meshes/Weapons/SM_Weapon_ArmingSword_01.

Materials bind by slot name to the shared MI_Ashen_* instances (same as the longsword). Fails (raises) on a
missing file, an unbound slot, or a grip/blade extent that disagrees with the Forma script.
Run in the editor: exec(open(r"<repo>/tools/ue5_import_arming_sword.py").read()); result = import_arming_sword()
"""
import os
import sys
import unreal

_TOOLS = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(_TOOLS, "lib"))
import ue5_gym_common as gym  # noqa: E402

SRC = os.path.join(_TOOLS, "..", "ArtSource", "Forma", "SM_Weapon_ArmingSword_01.glb")
DEST_DIR = "/Game/Art/Meshes/Weapons"
NAME = "SM_Weapon_ArmingSword_01"
MATS = ["MI_Ashen_ForgedSteel", "MI_Ashen_AgedBronze", "MI_Ashen_WroughtIron", "MI_Ashen_WornLeather"]
# build_arming_sword.forma: pommel bottom ~Z -9.75, blade tip Z 86, crossguard X +-9.5 (cm)
EXPECT_Z = (-9.75, 86.0)
EXPECT_HALF_X = 9.5
TOL_CM = 0.5


def import_arming_sword():
    mi_map = {n: unreal.load_asset(f"/Game/Art/Materials/{n}") for n in MATS}
    missing = [n for n, mi in mi_map.items() if mi is None]
    if missing:
        raise RuntimeError(f"missing materials {missing}")
    mesh = gym.import_static_mesh(os.path.normpath(SRC), DEST_DIR, NAME, mi_map)
    slots = [(str(s.material_slot_name), s.material_interface) for s in mesh.get_editor_property("static_materials")]
    unbound = [n for n, mi in slots if mi is None or mi.get_name() not in MATS]
    if unbound:
        raise RuntimeError(f"{NAME}: unbound material slots {unbound}")
    b = mesh.get_bounding_box()
    got = {"z": (round(b.min.z, 2), round(b.max.z, 2)), "half_x": round(max(-b.min.x, b.max.x), 2)}
    if (abs(b.min.z - EXPECT_Z[0]) > TOL_CM or abs(b.max.z - EXPECT_Z[1]) > TOL_CM
            or abs(got["half_x"] - EXPECT_HALF_X) > TOL_CM):
        raise RuntimeError(f"{NAME}: extents {got} differ from Forma script (z {EXPECT_Z}, half_x {EXPECT_HALF_X})")
    return {"asset": mesh.get_path_name(), "slots": [n for n, _ in slots], **got}
