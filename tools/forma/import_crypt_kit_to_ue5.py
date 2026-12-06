"""
Batch-imports the 9 Stage 2 Forma Crypt Kit .glb assets into UE 5.8 in one pass
with Nanite enabled, Weighted Normals preserved, and canonical MI_Ashen_* bindings.
"""
import os
import sys

SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))
if SCRIPT_DIR not in sys.path:
    sys.path.insert(0, SCRIPT_DIR)

import import_forma_to_ue5 as imp
_REPO = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))  # repo root, resolved from this file

GLB_DIR = os.path.join(_REPO, "ArtSource", "Exports", "CryptKit")

BATCH = [
    ("SM_Crypt_DoorArch_01.glb",         "/Game/Art/Meshes/Architecture", "SM_Crypt_DoorArch_01",         True),
    ("SM_Crypt_Portcullis_01.glb",       "/Game/Art/Meshes/Architecture", "SM_Crypt_Portcullis_01",       True),
    ("SM_Crypt_Balustrade_01.glb",       "/Game/Art/Meshes/Architecture", "SM_Crypt_Balustrade_01",       True),
    ("SM_Crypt_VaultRib_01.glb",         "/Game/Art/Meshes/Architecture", "SM_Crypt_VaultRib_01",         True),
    ("SM_Crypt_WallSconce_01.glb",       "/Game/Art/Meshes/Props",        "SM_Crypt_WallSconce_01",       True),
    ("SM_Crypt_CrystalThreshold_01.glb", "/Game/Art/Meshes/Props",        "SM_Crypt_CrystalThreshold_01", True),
    ("SM_Crypt_CrystalCore_01.glb",      "/Game/Art/Meshes/Props",        "SM_Crypt_CrystalCore_01",      True),
    ("SM_Crypt_CampBedroll_01.glb",      "/Game/Art/Meshes/Props",        "SM_Crypt_CampBedroll_01",      True),
    ("SM_Crypt_MonolithShard_01.glb",    "/Game/Art/Meshes/Props",        "SM_Crypt_MonolithShard_01",    True),
]

for fname, dest, name, nanite in BATCH:
    glb = os.path.join(GLB_DIR, fname)
    imp.import_forma_glb(glb, dest, name, nanite)

print("CRYPT_KIT_BATCH_IMPORT_PASS")
