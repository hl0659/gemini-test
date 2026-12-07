"""Ashen grip wrap: the hand-posing workflow that produced the approved arming-sword grip (Hayden, 2026-12-06).

Run inside Blender after the solver file (reuses its skin/distance helpers):
    __file__ = r"<repo>/tools/blender/ashen_grip_solver.py"; exec(open(__file__).read())
    exec(open(r"<repo>/tools/blender/ashen_grip_wrap.py").read())
    g = GripWrap("John_Body_root", "John_Body_MHC_JohnAshenSpire_Body.001", "SM_Weapon_ArmingSword_01")
    g.wrap("index", t=0.5); g.wrap("middle", t=0.5)      # look, get approval
    g.press("ring", "middle"); g.press("pinky", "ring")  # look, get approval
    g.apply(); g.save("my_grip_name")

Lessons baked in:
- The handle is placed BY HAND (Hayden nudges it into the thumb web); code never auto-places it.
- Grip must be thick enough: if finger length (knuckle..tip) > grip circumference, fingertips curl into the palm.
  John (193 cm) needed ~4.2 x 3.5 cm, not a real-world 3.3 x 2.7 cm grip.
- Each joint closes until the NEXT segment lands on the handle (base knuckle lays the middle segment on top,
  middle joint lays the tip on, tip joint until the tip touches) - not until its own segment touches.
- Curl axis per finger = blend between the handle axis (t=0, fingers stay parallel) and the finger's own rest
  curl (t=1, fingers converge like a bare fist). Index/middle t=0.5 worked.
- Neighbours are pressed ~3-4 mm into each other along the handle (flesh squish) so no handle shows between
  them from the palm side. Measured as overlap of each segment's extent along the handle axis, per segment.
- Handle/palm clipping is acceptable (VT2 does it). Judge from the palm side (what the player sees).
"""
import bpy, math, json, os
from mathutils import Vector, Matrix

REF_POSES_JSON = os.path.join(os.path.dirname(PLACEMENTS_JSON), "grip_reference_poses.json")


class GripWrap:
    def __init__(self, arm_name, body_name, weapon_name, side="r"):
        self.names = (arm_name, body_name, weapon_name)
        self.s = side
        self.arm = bpy.data.objects[arm_name]
        self.h = _Hand(*[bpy.data.objects[n] for n in self.names], side)
        self.R = self.h.rest
        w = bpy.data.objects[weapon_name]
        self.ga = (self.h.arm_w_inv.to_3x3() @ (w.matrix_world.to_3x3() @ Vector((0, 0, 1)))).normalized()
        self.g0 = self.h.arm_w_inv @ w.matrix_world.translation

    def _own_axis(self, chain, bone, d_rest):
        R = self.R
        r1, r2, r3 = (R[b].translation for b in chain)
        curl = (r3 - r2).normalized() - (r2 - r1).normalized()
        curl = (curl - d_rest * curl.dot(d_rest)).normalized()
        return (R[bone].to_3x3().inverted() @ d_rest.cross(curl)).normalized()

    def wrap(self, f, t=0.5, spread=0.0, tip_bend=0.0, touch_mm=-1.0, limits=(95, 110, 85)):
        h, R, s = self.h, self.R, self.s
        chain = [f"{f}_0{k}_{s}" for k in (1, 2, 3)]
        for b in chain:
            h.basis[b] = Matrix.Identity(4)
        out = []
        for k, b in enumerate(chain):
            M = h.fk()
            d_rest = ((R[chain[k + 1]].translation - R[b].translation) if k < 2
                      else (R[b].translation - R[chain[k - 1]].translation)).normalized()
            own = self._own_axis(chain, b, d_rest)
            hax = (M[b].to_3x3().inverted() @ self.ga).normalized()
            if hax.dot(own) < 0:
                hax = -hax
            axl = hax.lerp(own, t).normalized()
            pre = Matrix.Identity(4)
            sd = spread if k == 0 else (tip_bend if k == 1 else 0.0)
            if sd:
                d_loc = (M[b].to_3x3().inverted() @ d_rest).normalized()
                pre = Matrix.Rotation(math.radians(sd), 4, axl.cross(d_loc).normalized())
            watch = chain[k + 1] if k < 2 else chain[k]
            ang = 0
            while ang < limits[k]:
                h.basis[b] = pre @ Matrix.Rotation(math.radians(ang + 1), 4, axl); h.update_halves()
                if h.seg_min_mm([watch])[watch] <= touch_mm:
                    break
                ang += 1
            h.basis[b] = pre @ Matrix.Rotation(math.radians(ang), 4, axl); h.update_halves()
            out.append(ang)
        return out

    def _zr(self, f, k):
        h = self.h
        zs = [(h.arm_w_inv @ p - self.g0).dot(self.ga) for p in _deformed_world(h, h.by_seg[f"{f}_0{k}_{self.s}"], h.fk())]
        return min(zs), max(zs)

    def seg_gaps(self, a, b):
        """Edge gap along the handle between neighbours a and b, for the middle segment and the tip (cm)."""
        out = []
        for k in (2, 3):
            a0, a1 = self._zr(a, k); b0, b1 = self._zr(b, k)
            out.append((b0 - a1) if (a0 + a1) < (b0 + b1) else (a0 - b1))
        return out

    def press(self, f, neighbour, target_cm=-0.35):
        """Wrap f so it presses into `neighbour` by ~target_cm along the handle at both mid segment and tip."""
        best = None
        for t in (0.0, 0.5, 1.0):
            for sp in range(-24, 25, 4):
                for tw in range(-20, 21, 5):
                    self.wrap(f, t, sp, tw)
                    g = self.seg_gaps(neighbour, f)
                    score = sum(abs(x - target_cm) for x in g)
                    if best is None or score < best[0]:
                        best = (score, t, sp, tw, g)
        self.wrap(f, *best[1:4])
        return {"t": best[1], "spread": best[2], "tip_bend": best[3], "overlap_cm": [round(x, 2) for x in best[4]]}

    def clench(self, f, ratio=(0.9, 1.0, 0.75), limits=(95, 110, 85), touch_mm=0.5):
        """Clenched fist (no handle): close all three joints together on the finger's own curl axis, in a fixed
        ratio, until the tip pad meets the finger's own base segment (Hayden: in a clenched fist the pads press
        against the long part of the finger). Produced the approved `fist_tight_v1` (2026-12-06)."""
        from mathutils.kdtree import KDTree
        h, R, s = self.h, self.R, self.s
        chain = [f"{f}_0{k}_{s}" for k in (1, 2, 3)]
        axes = []
        for k, b in enumerate(chain):
            d_rest = ((R[chain[k + 1]].translation - R[b].translation) if k < 2
                      else (R[b].translation - R[chain[k - 1]].translation)).normalized()
            axes.append(self._own_axis(chain, b, d_rest))

        def set_s(a):
            for k, b in enumerate(chain):
                h.basis[b] = Matrix.Rotation(math.radians(min(a * ratio[k], limits[k])), 4, axes[k])
            h.update_halves()

        def seg_pts(seg, M):
            D = {n: M[n] @ h.rest_inv[n] for n in h.order}
            out = []
            for i in h.by_seg.get(seg, ()):
                co, ws, _ = h.verts[i]
                p = Vector((0.0, 0.0, 0.0))
                for b, w in ws:
                    p += w * ((D.get(b) or h.static_D[b]) @ co)
                out.append(p)
            return out

        a, gap = 0, None
        while a <= math.ceil(max(l / r for l, r in zip(limits, ratio))):
            set_s(a)
            M = h.fk()
            base = seg_pts(chain[0], M)
            kd = KDTree(len(base))
            for i, p in enumerate(base):
                kd.insert(p, i)
            kd.balance()
            gap = min(kd.find(p)[2] for p in seg_pts(chain[2], M)) * 10.0   # armature cm -> mm
            if gap <= touch_mm:
                break
            a += 1
        return {"deg": [round(min(a * r, l)) for r, l in zip(ratio, limits)], "tip_to_base_mm": round(gap, 1)}

    def apply(self, fingers=("index", "middle", "ring", "pinky")):
        for b in self.h.order:
            if b.split("_")[0] in fingers:
                self.arm.pose.bones[b].matrix_basis = self.h.basis[b]
        bpy.context.view_layer.update()

    def save(self, name, note=""):
        arm, w = self.arm, bpy.data.objects[self.names[2]]
        hand_w = arm.matrix_world @ arm.pose.bones[f"hand_{self.s}"].matrix
        data = json.load(open(REF_POSES_JSON)) if os.path.exists(REF_POSES_JSON) else {}
        data[name] = {"bone_local_quat_wxyz": {b.name: list(b.matrix_basis.to_quaternion()) for b in arm.pose.bones
                                               if b.name.endswith(f"_{self.s}") and b.name.split("_")[0] in FINGERS + ("thumb",)},
                      "weapon_matrix_in_hand_space": [list(r) for r in hand_w.inverted() @ w.matrix_world], "note": note}
        json.dump(data, open(REF_POSES_JSON, "w"), indent=1)
        return REF_POSES_JSON


def grip_views(arm_name, body_name, weapon_name, side="r"):
    """Fixed review cameras around the grip: palm (what the player sees), back, knuckle_side, other_side."""
    h = _Hand(*[bpy.data.objects[n] for n in (arm_name, body_name, weapon_name)], side); M = h.fk()
    w = bpy.data.objects[weapon_name]
    ax = (w.matrix_world.to_3x3() @ Vector((0, 0, 1))).normalized()
    n_w = (h.arm_w.to_3x3() @ _palm_normal(h, M)).normalized()
    c = w.matrix_world @ Vector((0, 0, 0.019))
    side_v = n_w.cross(ax).normalized()
    v = {"palm": (n_w + ax * 0.1).normalized(), "back": (-n_w + ax * 0.1).normalized(),
         "knuckle_side": side_v, "other_side": -side_v}
    bpy.app.driver_namespace["grip_views"] = {k: (c, d) for k, d in v.items()}
    return list(v)


def show_view(name, dist=0.24):
    cc, d = bpy.app.driver_namespace["grip_views"][name]
    for win in bpy.context.window_manager.windows:
        for area in win.screen.areas:
            if area.type == 'VIEW_3D':
                r3d = area.spaces.active.region_3d
                r3d.view_location = cc; r3d.view_distance = dist
                r3d.view_rotation = d.to_track_quat('Z', 'Y'); area.tag_redraw()
