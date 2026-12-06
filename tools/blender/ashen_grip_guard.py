"""Ashen grip guard: makes the hand "solid" against a weapon while you pose fingers by hand in Blender.

Run inside Blender after the solver file (it reuses its skinning/distance code):
    __file__ = r"<repo>/tools/blender/ashen_grip_solver.py"; exec(open(__file__).read())
    exec(open(r"<repo>/tools/blender/ashen_grip_guard.py").read())
    start_grip_guard("John_Body_root", "John_Body_MHC_JohnAshenSpire_Body.001", "SM_Weapon_ArmingSword_01", limit_mm=2.0)
    ... pose fingers in Pose Mode ...
    save_reference_pose("arming_sword_r_gold")
    stop_grip_guard()

While running:
- A readout in the 3D view lists every finger segment's skin-to-weapon gap in mm (negative = sinking in);
  red past the limit.
- When you finish a rotation and a finger sinks deeper than limit_mm, that finger is eased back toward its last
  legal pose until it sits exactly at the limit, so the weapon feels solid. (It waits until the pose stops
  changing, so it never fights an active drag.)
- MetaHuman "_half" crease helpers follow at half the joint rotation, as in the solver.
"""
import bpy, blf, json, os
from mathutils import Matrix

_NS = "ashen_grip_guard"
GUARD_FINGERS = FINGERS + ("thumb",)
REFERENCE_JSON = os.path.join(os.path.dirname(PLACEMENTS_JSON) if os.path.dirname(PLACEMENTS_JSON) else "", "grip_reference_poses.json")


class _Guard:
    def __init__(self, arm_name, body_name, weapon_name, side, limit_mm):
        self.names = (arm_name, body_name, weapon_name)
        self.side, self.limit = side, limit_mm
        self.h = _Hand(bpy.data.objects[arm_name], bpy.data.objects[body_name], bpy.data.objects[weapon_name], side)
        self.chains = {f: [f"{f}_0{k}_{side}" for k in (1, 2, 3)] for f in GUARD_FINGERS}
        self.last_sig = None
        self.prev_sig = None
        self.valid = {}
        self.readout = {}
        self.weapon_m = None
        self._capture_valid(force=True)

    def _sig(self):
        arm = self.h.arm
        vals = []
        for chain in self.chains.values():
            for j in chain:
                vals.extend(round(v, 5) for v in arm.pose.bones[j].rotation_quaternion)
                vals.extend(round(v, 5) for v in arm.pose.bones[j].rotation_euler)
        vals.extend(round(v, 5) for row in self.h.weapon.matrix_world for v in row)
        vals.extend(round(v, 5) for row in arm.pose.bones[self.h.hand].matrix for v in row)
        return tuple(vals)

    def _alive(self):
        """Undo/redo in Blender replaces every Object; rebuild the hand data when that happens."""
        try:
            self.h.arm.name, self.h.body.name, self.h.weapon.name
            return True
        except ReferenceError:
            a, b, w = self.names
            self.h = _Hand(bpy.data.objects[a], bpy.data.objects[b], bpy.data.objects[w], self.side)
            self.weapon_m = None
            self.valid = {}
            return False

    def _sync_from_blender(self):
        self._alive()
        h, arm = self.h, self.h.arm
        h.M_hand = arm.pose.bones[h.hand].matrix.copy()
        h.arm_w = arm.matrix_world.copy()
        h.arm_w_inv = h.arm_w.inverted()
        for n in h.order:
            h.basis[n] = arm.pose.bones[n].matrix_basis.copy()
        h.update_halves()
        wm = h.weapon.matrix_world.copy()
        if self.weapon_m is None or any(abs(a - b) > 1e-7 for ra, rb in zip(wm, self.weapon_m) for a, b in zip(ra, rb)):
            _set_weapon(h, wm)
            self.weapon_m = wm

    def _capture_valid(self, force=False):
        self._sync_from_blender()
        d = self.h.seg_min_mm([j for c in self.chains.values() for j in c] + [None])
        self.readout = d
        for f, chain in self.chains.items():
            # remember the newest pose as "valid" when it is legal, or when the finger had no legal pose yet
            if force or min(d[j] for j in chain) >= -self.limit or f not in self.valid:
                self.valid[f] = {j: self.h.basis[j].copy() for j in chain}
            elif min(d[j] for j in chain) < -self.limit and self._was_illegal(f):
                self.valid[f] = {j: self.h.basis[j].copy() for j in chain}

    def _was_illegal(self, f):
        """True when the stored pose for finger f is itself inside the weapon, so tracking the user is better."""
        h = self.h
        keep = {j: h.basis[j].copy() for j in self.chains[f]}
        for j in self.chains[f]:
            h.basis[j] = self.valid[f][j]
        h.update_halves()
        bad = min(h.seg_min_mm(self.chains[f]).values()) < -self.limit
        for j in self.chains[f]:
            h.basis[j] = keep[j]
        h.update_halves()
        return bad

    def _write_back(self, bones):
        arm = self.h.arm
        for n in bones:
            arm.pose.bones[n].matrix_basis = self.h.basis[n]
        for main in bones:
            half = main.replace(f"_{self.side}", f"_half_{self.side}")
            if half in self.h.basis:
                arm.pose.bones[half].matrix_basis = self.h.basis[half]

    def enforce(self):
        self._sync_from_blender()
        h = self.h
        d = h.seg_min_mm([j for c in self.chains.values() for j in c] + [None])
        touched = []
        for f, chain in self.chains.items():
            if min(d[j] for j in chain) >= -self.limit or f not in self.valid:
                continue
            cur = {j: h.basis[j].to_quaternion() for j in chain}
            old = {j: self.valid[f][j].to_quaternion() for j in chain}
            for j in chain:
                h.basis[j] = old[j].to_matrix().to_4x4()
            h.update_halves()
            if min(h.seg_min_mm(chain).values()) < -self.limit:
                # the last pose was already inside the weapon (e.g. after moving the sword): let the user
                # move freely until the finger is out, instead of snapping it back into the weapon
                for j in chain:
                    h.basis[j] = cur[j].to_matrix().to_4x4()
                h.update_halves()
                continue
            lo, hi = 0.0, 1.0                  # fraction of the way from last legal pose to the new one
            for _ in range(12):
                mid = (lo + hi) / 2
                for j in chain:
                    h.basis[j] = old[j].slerp(cur[j], mid).to_matrix().to_4x4()
                h.update_halves()
                if min(h.seg_min_mm(chain).values()) >= -self.limit:
                    lo = mid
                else:
                    hi = mid
            for j in chain:
                h.basis[j] = old[j].slerp(cur[j], lo).to_matrix().to_4x4()
            h.update_halves()
            touched.extend(chain)
        # keep crease helpers following everything the user moved
        self._write_back([j for c in self.chains.values() for j in c])
        self._capture_valid()
        return touched

    def tick(self):
        try:
            if bpy.context.mode not in ("POSE", "OBJECT"):
                return 0.2
            self._alive()
            sig = self._sig()
            if sig != self.last_sig:            # still moving: just remember, don't fight the drag
                self.prev_sig, self.last_sig = self.last_sig, sig
                self._sync_from_blender()
                self.readout = self.h.seg_min_mm([j for c in self.chains.values() for j in c] + [None])
                self._redraw()
                return 0.15
            if self.prev_sig is not None:      # pose just settled after a change
                self.enforce()
                self.prev_sig = None
                self.last_sig = self._sig()
                self._redraw()
        except Exception as e:                  # never kill the timer silently: show the error in the readout
            self.readout = {"ERROR": str(e)}
            self._redraw()
        return 0.15

    def _redraw(self):
        for w in bpy.context.window_manager.windows:
            for a in w.screen.areas:
                if a.type == 'VIEW_3D':
                    a.tag_redraw()

    def draw(self):
        font, x, y = 0, 20, 140
        blf.size(font, 15)
        if "ERROR" in self.readout:
            blf.color(font, 1, 0.3, 0.3, 1)
            blf.position(font, x, y, 0)
            blf.draw(font, "Grip guard error: " + self.readout["ERROR"][:120])
            return
        blf.color(font, 0.85, 0.85, 0.85, 1)
        blf.position(font, x, y + 22 * 6, 0)
        blf.draw(font, f"Grip guard  (limit {self.limit:.1f} mm, gaps base / mid / tip)")
        for i, (f, chain) in enumerate(self.chains.items()):
            line = f"{f:>6}: " + "  ".join(f"{self.readout.get(j, 0):6.1f}" for j in chain)
            worst = min(self.readout.get(j, 0) for j in chain)
            blf.color(font, *((1, 0.35, 0.35, 1) if worst < -self.limit else (0.6, 1, 0.6, 1) if worst <= 1.0 else (0.85, 0.85, 0.85, 1)))
            blf.position(font, x, y + 22 * (5 - i), 0)
            blf.draw(font, line)
        blf.color(font, 0.85, 0.85, 0.85, 1)
        blf.position(font, x, y - 22 * 0 - 4, 0)
        blf.draw(font, f"  palm: {self.readout.get(None, 0):6.1f}")


def start_grip_guard(arm_name, body_name, weapon_name, side="r", limit_mm=2.0):
    stop_grip_guard()
    g = _Guard(arm_name, body_name, weapon_name, side, limit_mm)
    ns = bpy.app.driver_namespace
    ns[_NS] = {"guard": g,
               "draw": bpy.types.SpaceView3D.draw_handler_add(g.draw, (), 'WINDOW', 'POST_PIXEL'),
               "timer": g.tick}
    bpy.app.timers.register(g.tick, first_interval=0.2)
    g._redraw()
    return g


def stop_grip_guard():
    ns = bpy.app.driver_namespace
    st = ns.get(_NS)
    if not st:
        return False
    try:
        bpy.types.SpaceView3D.draw_handler_remove(st["draw"], 'WINDOW')
    except Exception:
        pass
    if bpy.app.timers.is_registered(st["timer"]):
        bpy.app.timers.unregister(st["timer"])
    del ns[_NS]
    for w in bpy.context.window_manager.windows:
        for a in w.screen.areas:
            if a.type == 'VIEW_3D':
                a.tag_redraw()
    return True


def save_reference_pose(name, side="r", path=None):
    """Save the current hand pose (main finger bones + metacarpals, local rotations) and the weapon placement
    as a named reference ("gold standard") grip."""
    path = path or REFERENCE_JSON
    st = bpy.app.driver_namespace.get(_NS)
    if not st:
        raise RuntimeError("start_grip_guard first")
    g = st["guard"]
    arm = g.h.arm
    bones = [f"{f}_metacarpal_{side}" for f in FINGERS] + [j for c in g.chains.values() for j in c]
    hand_w = arm.matrix_world @ arm.pose.bones[g.h.hand].matrix
    data = json.load(open(path)) if os.path.exists(path) else {}
    data[name] = {
        "weapon": g.h.weapon.name,
        "bone_local_quat_wxyz": {b: list(arm.pose.bones[b].matrix_basis.to_quaternion()) for b in bones},
        "weapon_matrix_in_hand_space": [list(r) for r in hand_w.inverted() @ g.h.weapon.matrix_world],
        "gaps_mm": {str(k): round(v, 2) for k, v in g.readout.items()},
    }
    with open(path, "w") as f:
        json.dump(data, f, indent=1)
    return path


def load_reference_pose(name, arm_name="John_Body_root", path=None):
    path = path or REFERENCE_JSON
    entry = json.load(open(path))[name]
    arm = bpy.data.objects[arm_name]
    for b, q in entry["bone_local_quat_wxyz"].items():
        from mathutils import Quaternion
        arm.pose.bones[b].matrix_basis = Quaternion(q).to_matrix().to_4x4()
    w = bpy.data.objects[entry["weapon"]]
    pb = arm.pose.bones["hand_" + list(entry["bone_local_quat_wxyz"])[0].rsplit("_", 1)[1]]
    w.matrix_world = (arm.matrix_world @ pb.matrix) @ Matrix(entry["weapon_matrix_in_hand_space"])
    bpy.context.view_layer.update()
