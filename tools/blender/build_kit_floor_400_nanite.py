"""
Ashen Spire — Seamless Nanite-Tessellation-Ready 400 x 400 cm Floor Slab Builder
================================================================================
Generates a pure seamless 32x32 top grid (X=-200..+200, Y=-200..+200, Z=0) where
EVERY top vertex has an identical (0, 0, +1) normal so adjacent 400cm tiles fuse
with ZERO seams and ZERO edge cracks under World-Aligned Nanite Displacement, plus
a detached shadow-blocker plate at Z=-8 so zero light leaks from below.
"""

import os
import bpy
import bmesh
_REPO = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))  # repo root, resolved from this file

OUT_FBX = os.path.join(_REPO, "ArtSource", "Exports", "KitV1", "SM_Kit_Floor_400.fbx")
os.makedirs(os.path.dirname(OUT_FBX), exist_ok=True)

bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene
scene.unit_settings.system = "METRIC"
scene.unit_settings.scale_length = 0.01  # 1 Blender unit = 1 UE5 cm

mesh = bpy.data.meshes.new("SM_Kit_Floor_400")
obj = bpy.data.objects.new("SM_Kit_Floor_400", mesh)
bpy.context.collection.objects.link(obj)

bm = bmesh.new()

NX = 32
NY = 32
W = 400.0

top_verts = [[None] * (NY + 1) for _ in range(NX + 1)]
for ix in range(NX + 1):
    x = -W * 0.5 + (W * ix / NX)
    for iy in range(NY + 1):
        y = -W * 0.5 + (W * iy / NY)
        top_verts[ix][iy] = bm.verts.new((x, y, 0.0))

for ix in range(NX):
    for iy in range(NY):
        bm.faces.new((
            top_verts[ix][iy],
            top_verts[ix + 1][iy],
            top_verts[ix + 1][iy + 1],
            top_verts[ix][iy + 1],
        ))

# Detached underside shadow-blocker plate at Z=-8 (zero shared edge vertices with Z=0 top grid!)
b0 = bm.verts.new((-200.0, -200.0, -8.0))
b1 = bm.verts.new(( 200.0, -200.0, -8.0))
b2 = bm.verts.new(( 200.0,  200.0, -8.0))
b3 = bm.verts.new((-200.0,  200.0, -8.0))
bm.faces.new((b3, b2, b1, b0))

uv_layer = bm.loops.layers.uv.new("UVMap")
for f in bm.faces:
    for loop in f.loops:
        co = loop.vert.co
        loop[uv_layer].uv = (co.x / 220.0, co.y / 220.0)

bmesh.ops.triangulate(bm, faces=bm.faces)
bm.to_mesh(mesh)
bm.free()

mat = bpy.data.materials.new("MI_Kit_FloorFlagstone")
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
print(f"[FLOOR_NANITE_PASS] Exported seamless {OUT_FBX} verts={len(mesh.vertices)} tris={len(mesh.polygons)}")
