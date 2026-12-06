"""
Ashen Spire — Seamless Nanite-Tessellation 400 x 400 cm Survival Stone Wall Slab
================================================================================
Generates a pure seamless 32x32 vertical wall sheet (X=0, Y=-200..+200, Z=0..400)
where EVERY front vertex has an identical (+1, 0, 0) normal so adjacent 400cm wall
modules fuse with ZERO seams under World-Aligned 3D Nanite Displacement, plus a
detached rear shadow-blocker plate at X=-18 so zero light leaks from behind.
"""

import os
import bpy
import bmesh
_REPO = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))  # repo root, resolved from this file

OUT_FBX = os.path.join(_REPO, "ArtSource", "Exports", "KitV1", "SM_Kit_SurvivalWallStone_400.fbx")
os.makedirs(os.path.dirname(OUT_FBX), exist_ok=True)

bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene
scene.unit_settings.system = "METRIC"
scene.unit_settings.scale_length = 0.01  # 1 Blender unit = 1 UE5 cm

mesh = bpy.data.meshes.new("SM_Kit_SurvivalWallStone_400")
obj = bpy.data.objects.new("SM_Kit_SurvivalWallStone_400", mesh)
bpy.context.collection.objects.link(obj)

bm = bmesh.new()

NY = 32
NZ = 32
W = 400.0
H = 400.0

verts = [[None] * (NZ + 1) for _ in range(NY + 1)]
for iy in range(NY + 1):
    y = -W * 0.5 + (W * iy / NY)
    for iz in range(NZ + 1):
        z = H * iz / NZ
        verts[iy][iz] = bm.verts.new((0.0, y, z))

# Front faces pointing strictly +X (right-hand rule: +Y x +Z = +X)
for iy in range(NY):
    for iz in range(NZ):
        bm.faces.new((
            verts[iy][iz],
            verts[iy + 1][iz],
            verts[iy + 1][iz + 1],
            verts[iy][iz + 1],
        ))

# Detached rear shadow-blocker plate at X = -18 (faces -X, zero shared edges with X = 0!)
r0 = bm.verts.new((-18.0, -200.0, 0.0))
r1 = bm.verts.new((-18.0,  200.0, 0.0))
r2 = bm.verts.new((-18.0,  200.0, 400.0))
r3 = bm.verts.new((-18.0, -200.0, 400.0))
bm.faces.new((r3, r2, r1, r0))

uv_layer = bm.loops.layers.uv.new("UVMap")
for f in bm.faces:
    for loop in f.loops:
        co = loop.vert.co
        loop[uv_layer].uv = (co.y / 210.0, co.z / 210.0)

bmesh.ops.triangulate(bm, faces=bm.faces)
bm.to_mesh(mesh)
bm.free()

mat = bpy.data.materials.new("MI_Kit_SurvivalWallSlate")
mesh.materials.append(mat)
for p in mesh.polygons:
    p.use_smooth = False

bpy.ops.object.select_all(action="DESELECT")
obj.select_set(True)
bpy.context.view_layer.objects.active = obj

bpy.ops.export_scene.fbx(
    filepath=OUT_FBX,
    use_selection=True,
    global_scale=1.0,
    apply_unit_scale=True,
    apply_scale_options="FBX_SCALE_ALL",
    axis_forward="-Y",
    axis_up="Z",
    mesh_smooth_type="FACE",
    use_mesh_modifiers=True,
    add_leaf_bones=False,
)
print(f"[WALL_NANITE_PASS] Exported seamless {OUT_FBX} verts={len(mesh.vertices)} tris={len(mesh.polygons)}")
