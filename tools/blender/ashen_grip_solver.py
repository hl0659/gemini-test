"""Ashen grip solver: closes MetaHuman finger chains onto a weapon grip in Blender.

Run inside Blender (MCP or Text Editor):
    exec(open(r"<repo>/tools/blender/ashen_grip_solver.py").read())
    report = solve_grip("John_Body_root", "John_Body_MHC_JohnAshenSpire_Body.001", "SM_Weapon_ArmingSword_01")

How it works
- Pose math is done here (forward kinematics + linear-blend skinning on the hand's vertices), so each solver
  step costs milliseconds instead of a full depsgraph update.
- The weapon is first seated on the palm skin along the palm normal (seat_weapon).
- Each finger's MCP/PIP/DIP angles are searched (coarse grid with DIP coupled to PIP, then coordinate descent)
  to close the finger as far as the weapon allows, rejecting any pose where skin sinks deeper than squeeze_mm.
  The thumb instead minimises its gap to the grip (it rests on the weapon rather than wrapping it).
- MetaHuman "_half" helper bones are counter-rotated to half the joint rotation so knuckle creases look right
  in Blender. Unreal drives the helpers itself, so only the main finger bones matter for export.
- Ring and pinky metacarpals cup slightly before solving (palm cupping, docs/SCOPE_DECISIONS.md).
"""
import bpy
from mathutils import Vector, Matrix, Quaternion
from mathutils.bvhtree import BVHTree

FINGERS = ("index", "middle", "ring", "pinky")
MIN_DEG = (-10.0, 0.0, 0.0)          # MCP / PIP / DIP: fingers may not hyperextend at PIP/DIP
MAX_DEG = (95.0, 110.0, 85.0)
THUMB_MIN_DEG = (-45.0, -30.0, -10.0)   # the thumb may open away from the handle before it closes over it
THUMB_MAX_DEG = (45.0, 60.0, 80.0)
GRIP_MID_LOCAL_Z_CM = 1.9            # middle of the arming-sword grip (Z -3.8 .. +7.6) in weapon space
COUPLING_PENALTY_MM_PER_10DEG = 1.0  # soft prior: DIP ~= 0.7 * PIP (tendon coupling)
PALM_CUP_MAX_DEG = {"index": 8.0, "middle": 10.0, "ring": 20.0, "pinky": 30.0}   # how far each metacarpal may fold in


def _subtree(arm, root):
    order, stack = [], [arm.data.bones[root]]
    while stack:
        b = stack.pop()
        order.append(b.name)
        stack.extend(reversed(b.children))
    return order


class _Hand:
    def __init__(self, arm, body, weapon, side="r"):
        self.arm, self.body, self.weapon, self.s = arm, body, weapon, side
        bpy.context.view_layer.update()
        hand = f"hand_{side}"
        self.hand = hand
        self.order = _subtree(arm, hand)
        bones = arm.data.bones
        self.rest = {n: bones[n].matrix_local.copy() for n in self.order}
        self.rest_inv = {n: m.inverted() for n, m in self.rest.items()}
        self.rel = {n: self.rest_inv[bones[n].parent.name] @ self.rest[n] for n in self.order[1:]}
        self.parent = {n: bones[n].parent.name for n in self.order[1:]}
        self.M_hand = arm.pose.bones[hand].matrix.copy()
        self.basis = {n: arm.pose.bones[n].matrix_basis.copy() for n in self.order}
        self.static_D = {pb.name: pb.matrix @ pb.bone.matrix_local.inverted() for pb in arm.pose.bones}
        self.arm_w = arm.matrix_world.copy()
        self.arm_w_inv = self.arm_w.inverted()
        # weapon surface in world space
        me = weapon.data
        mw = weapon.matrix_world
        self.bvh = BVHTree.FromPolygons([mw @ v.co for v in me.vertices], [tuple(p.vertices) for p in me.polygons])
        self.grip_origin = mw.translation.copy()
        self.grip_axis = (mw.to_3x3() @ Vector((0, 0, 1))).normalized()
        # skin data for vertices touched by the hand subtree
        T = self.arm_w_inv @ body.matrix_world
        names = {g.index: g.name for g in body.vertex_groups}
        sub = set(self.order)
        self.verts = []   # (rest co in armature space, [(bone, w)], segment)
        self.vidx = []    # body-mesh vertex index of each entry in self.verts
        for v in body.data.vertices:
            ws = [(names[g.group], g.weight) for g in v.groups if g.weight > 1e-4 and names[g.group] in self.static_D]
            if not ws or not any(b in sub for b, _ in ws):
                continue
            tot = sum(w for _, w in ws)
            ws = [(b, w / tot) for b, w in ws]
            dom = max(ws, key=lambda x: x[1])[0]
            self.verts.append((T @ v.co, ws, self._segment(dom)))
            self.vidx.append(v.index)
        self.by_seg = {}
        for i, (_, _, seg) in enumerate(self.verts):
            self.by_seg.setdefault(seg, []).append(i)

    def _segment(self, bone):
        """Nearest main finger bone at or above `bone` (e.g. index_02_r), or None for palm/wrist."""
        bones = self.arm.data.bones
        b = bones.get(bone)
        while b is not None:
            parts = b.name.split("_")
            if len(parts) == 3 and parts[0] in FINGERS + ("thumb",) and parts[1] in ("01", "02", "03") and parts[2] == self.s:
                return b.name
            b = b.parent
        return None

    def fk(self):
        M = {self.hand: self.M_hand}
        for n in self.order[1:]:
            M[n] = M[self.parent[n]] @ self.rel[n] @ self.basis[n]
        return M

    def update_halves(self):
        for main in [n for n in self.order if self._segment(n) == n]:
            half = main.replace(f"_{self.s}", f"_half_{self.s}")
            if half not in self.basis:
                continue
            relq = (self.rest_inv[main] @ self.rest[half]).to_quaternion()
            q = self.basis[main].to_quaternion()
            qh = Quaternion((1, 0, 0, 0)).slerp(q, 0.5)
            self.basis[half] = (relq.inverted() @ qh.inverted() @ relq).to_matrix().to_4x4()

    def seg_min_mm(self, segs, M=None, stride=1):
        M = M or self.fk()
        D = {n: M[n] @ self.rest_inv[n] for n in self.order}
        out = {}
        for seg in segs:
            best = 1e9
            for i in self.by_seg.get(seg, ())[::stride]:
                co, ws, _ = self.verts[i]
                p = Vector((0.0, 0.0, 0.0))
                for b, w in ws:
                    p += w * ((D.get(b) or self.static_D[b]) @ co)
                pw = self.arm_w @ p
                loc, nrm, _, dist = self.bvh.find_nearest(pw)
                if loc is None:
                    continue
                sd = dist if (pw - loc).dot(nrm) >= 0 else -dist
                best = min(best, sd)
            out[seg] = best * 1000.0   # metres -> mm
        return out


def _palm_normal(h, M):
    idx, pk, mid, hand = (M[f"index_01_{h.s}"].translation, M[f"pinky_01_{h.s}"].translation,
                          M[f"middle_01_{h.s}"].translation, M[h.hand].translation)
    n = (idx - pk).cross(mid - hand).normalized()
    # Palm side = the side the REST-pose fingers curl toward (MetaHuman's rest pose has relaxed, curled
    # fingers). Measured on the rest pose, not the current one: a flattened or posed hand must not flip it.
    R = h.rest
    n_rest = (R[f"index_01_{h.s}"].translation - R[f"pinky_01_{h.s}"].translation).cross(
        R[f"middle_01_{h.s}"].translation - R[h.hand].translation).normalized()
    curl = Vector((0.0, 0.0, 0.0))
    for f in FINGERS:
        p1, p2, p3 = (R[f"{f}_0{k}_{h.s}"].translation for k in (1, 2, 3))
        curl += (p3 - p2).normalized() - (p2 - p1).normalized()
    if n_rest.dot(curl) < 0:
        n_rest = -n_rest
    # carry the rest-pose palm side into the current pose through the hand bone's rotation
    rot = (M[h.hand].to_3x3() @ R[h.hand].to_3x3().inverted())
    if n.dot(rot @ n_rest) < 0:
        n = -n
    return n


def _flex_axis(M, joint, nxt, prev, toward):
    j = M[joint].translation
    d = (M[nxt].translation - j) if nxt else (j - M[prev].translation)
    d.normalize()
    a = d.cross(toward).normalized()
    return (M[joint].to_3x3().inverted() @ a).normalized()


def _fit_chain(h, joints, axes, min_deg, max_deg, squeeze_mm, coupled_last=0.7, grid=5, mode="wrap"):
    """Search joint angles for one chain, never letting a segment sink deeper than squeeze_mm.
    mode "wrap": close the chain as far as the weapon allows (maximise total flexion) - a closed finger that
                 can't go further without entering the grip is wrapped around it.
    mode "rest": minimise the summed skin-to-weapon gap (used for the thumb, which rests on the grip).
    Coarse grid (last joint coupled to the one before it), then coordinate descent with every joint free."""
    base = {j: h.basis[j].copy() for j in joints}

    def apply(a):
        for j, ax, t in zip(joints, axes, a):
            h.basis[j] = base[j] @ Matrix.Rotation(t * 3.14159265 / 180.0, 4, ax)
        h.update_halves()

    def cost(a, stride=1):
        apply(a)
        d = h.seg_min_mm(joints, stride=stride)
        if min(d.values()) < -squeeze_mm:
            return None, d
        prior = COUPLING_PENALTY_MM_PER_10DEG * abs(a[-1] - coupled_last * a[-2]) / 10.0
        if mode == "wrap":
            return -sum(a) / 10.0 + prior, d
        return sum(max(v, 0.0) for v in d.values()) + prior, d

    start = cost([max(0.0, m) for m in min_deg])[1]
    best, best_a = None, [max(0.0, m) for m in min_deg]
    if len(joints) == 3:
        cands = [(t1, t2, max(min_deg[2], min(max_deg[2], coupled_last * t2)))
                 for t1 in range(int(min_deg[0]), int(max_deg[0]) + 1, grid)
                 for t2 in range(int(min_deg[1]), int(max_deg[1]) + 1, grid)]
    else:
        cands = [(t1, t2) for t1 in range(int(min_deg[0]), int(max_deg[0]) + 1, grid)
                 for t2 in range(int(min_deg[1]), int(max_deg[1]) + 1, grid)]
    for a in cands:
        c, _ = cost(list(a), stride=3)
        if c is not None and (best is None or c < best):
            best, best_a = c, list(a)
    best = cost(best_a)[0]
    if best is None:
        best = 1e9
        for k in range(len(best_a)):          # coarse pick sank too deep at full resolution: back off
            while best is None or best >= 1e9:
                if best_a[k] <= min_deg[k]:
                    break
                best_a[k] = max(min_deg[k], best_a[k] - 1.0)
                c = cost(best_a)[0]
                if c is not None:
                    best = c
                    break
    for _ in range(4):
        improved = False
        for k in range(len(joints)):
            for dlt in (-4, -2, -1, 1, 2, 4):
                a = list(best_a)
                a[k] = min(max_deg[k], max(min_deg[k], a[k] + dlt))
                c, _ = cost(a)
                if c is not None and c < best - 1e-3:
                    best, best_a, improved = c, a, True
        if not improved:
            break
    _, final = cost(best_a)
    return best_a, start, final


def _set_weapon(h, m):
    h.weapon.matrix_world = m
    me = h.weapon.data
    h.bvh = BVHTree.FromPolygons([m @ v.co for v in me.vertices], [tuple(p.vertices) for p in me.polygons])
    h.grip_origin = m.translation.copy()
    h.grip_axis = (m.to_3x3() @ Vector((0, 0, 1))).normalized()


def place_diagonal(h, index_t=0.5, heel_t=0.3, palm_offset_cm=3.0):
    """Lay the grip diagonally across the palm: from the middle of the index proximal phalanx
    (index_01 -> index_02 at index_t) to the heel of the hand (pinky_metacarpal -> pinky_01 at heel_t).
    Flats face the palm (+Y = palm normal), striking edge (+X) toward the finger direction, blade (+Z)
    out past the index side. Seating and centring then refine the position."""
    s = h.s
    M = h.fk()
    P = lambda n: M[n].translation
    idx = P(f"index_01_{s}").lerp(P(f"index_02_{s}"), index_t)
    heel = P(f"pinky_metacarpal_{s}").lerp(P(f"pinky_01_{s}"), heel_t)
    n = _palm_normal(h, M)
    z = (idx - heel).normalized()
    y = (n - z * n.dot(z)).normalized()
    x = y.cross(z).normalized()
    fingers = (P(f"middle_01_{s}") - P(h.hand)).normalized()
    if x.dot(fingers) < 0:
        x, y = -x, -y
    centre = (idx + heel) / 2.0 + n * palm_offset_cm
    R = Matrix((x, y, z)).transposed()
    m_arm = R.to_4x4()
    m_arm.translation = centre
    m_w = h.arm_w @ m_arm
    loc, rot, _ = m_w.decompose()
    _set_weapon(h, Matrix.LocRotScale(loc, rot, Vector((1, 1, 1))))


def place_thumb_web(h, web_t=0.5, pinky_t=0.25, palm_offset_cm=3.0):
    """How people actually pick something up (Hayden's reference photos, 2026-12-06): the handle is tucked
    into the web of the thumb first, then laid across the distal palm crease - just below the finger bases -
    and leaves the palm on the pinky edge a little below the pinky knuckle. Not across the heel of the hand.
    Flats face the palm (+Y = palm normal), striking edge (+X) toward the fingers, blade (+Z) out of the thumb
    side. Seating then presses it onto the palm skin; the fingers and thumb close around it afterwards."""
    s = h.s
    M = h.fk()
    P = lambda n: M[n].translation
    web = P(f"index_01_{s}").lerp(P(f"thumb_02_{s}"), web_t)
    pinky_edge = P(f"pinky_01_{s}").lerp(P(f"pinky_metacarpal_{s}"), pinky_t)
    n = _palm_normal(h, M)
    z = (web - pinky_edge).normalized()
    y = (n - z * n.dot(z)).normalized()
    x = y.cross(z).normalized()
    fingers = (P(f"middle_01_{s}") - P(h.hand)).normalized()
    if x.dot(fingers) < 0:
        x, y = -x, -y
    centre = (web + pinky_edge) / 2.0 + n * palm_offset_cm
    m_arm = Matrix((x, y, z)).transposed().to_4x4()
    m_arm.translation = centre
    loc, rot, _ = (h.arm_w @ m_arm).decompose()
    _set_weapon(h, Matrix.LocRotScale(loc, rot, Vector((1, 1, 1))))


def place_on_skin(h, handle_radius_cm=1.5, web_depth_cm=0.0, pinky_t=0.3, palm_side_cm=2.0):
    """Handle placement from Hayden's pool-cue photos, measured on the skin rather than on bone heads:
    - web: the skin point nearest the gap between the index knuckle and the thumb's middle joint (the fold of
      the thumb web, where the handle is tucked first);
    - pinky exit: the palm-side skin just below the pinky knuckle (a little toward the wrist);
    - the handle's centre line runs between them, lifted off the skin by its radius so it rests ON the palm.
    Flats face the palm, edge toward the fingers, blade out of the thumb side."""
    s = h.s
    M = h.fk()
    P = lambda n: M[n].translation
    n = _palm_normal(h, M)
    all_idx = list(range(len(h.verts)))
    skin = [h.arm_w_inv @ p for p in _deformed_world(h, all_idx, M)]
    def nearest(q):
        return min(skin, key=lambda v: (v - q).length_squared)
    web_air = (P(f"index_01_{s}") + P(f"thumb_02_{s}")) / 2.0
    web = nearest(web_air) - n * web_depth_cm
    pk = P(f"pinky_01_{s}").lerp(P(f"pinky_metacarpal_{s}"), pinky_t)
    pinky_skin = nearest(pk + n * palm_side_cm)
    z = (web - pinky_skin).normalized()
    y = (n - z * n.dot(z)).normalized()
    x = y.cross(z).normalized()
    fingers = (P(f"middle_01_{s}") - P(h.hand)).normalized()
    if x.dot(fingers) < 0:
        x, y = -x, -y
    centre = (web + pinky_skin) / 2.0 + y * handle_radius_cm * (1 if y.dot(n) > 0 else -1)
    # put the GRIP centre (not the weapon origin) on that line
    m_arm = Matrix((x, y, z)).transposed().to_4x4()
    m_arm.translation = centre - z * GRIP_MID_LOCAL_Z_CM
    loc, rot, _ = (h.arm_w @ m_arm).decompose()
    _set_weapon(h, Matrix.LocRotScale(loc, rot, Vector((1, 1, 1))))
    return {"web": list(web), "pinky": list(pinky_skin)}


def centre_on_grip(h, grip_mid_local_z_cm=GRIP_MID_LOCAL_Z_CM):
    """Slide the weapon along its own axis so the knuckle line (index_01 .. pinky_01) is centred on the grip."""
    M = h.fk()
    mid_w = h.arm_w @ ((M[f"index_01_{h.s}"].translation + M[f"pinky_01_{h.s}"].translation) / 2.0)
    m = h.weapon.matrix_world.copy()
    target_w = m @ Vector((0.0, 0.0, grip_mid_local_z_cm / 100.0))
    shift = (mid_w - target_w).dot(h.grip_axis)
    m.translation = m.translation + h.grip_axis * shift
    _set_weapon(h, m)
    return shift * 1000.0


def _close_chain(h, joints, axes, min_deg, max_deg, squeeze_mm, rates=(1.0, 1.1, 0.75), step=1.0):
    """Close the chain at coupled rates. When a segment's skin reaches the weapon, that joint and every joint
    proximal to it stop; distal joints keep closing until their own segment touches or hits its limit."""
    base = {j: h.basis[j].copy() for j in joints}
    ang = [max(0.0, m) for m in min_deg]
    frozen = [False] * len(joints)

    def apply(a):
        for j, ax, t in zip(joints, axes, a):
            h.basis[j] = base[j] @ Matrix.Rotation(t * 3.14159265 / 180.0, 4, ax)
        h.update_halves()

    apply(ang)
    start = h.seg_min_mm(joints)
    for k, j in enumerate(joints):          # already touching at the start: that joint stays put
        if start[j] <= -squeeze_mm:
            for i in range(k + 1):
                frozen[i] = True
    for _ in range(400):
        active = [k for k in range(len(joints)) if not frozen[k] and ang[k] < max_deg[k]]
        if not active:
            break
        prev = list(ang)
        for k in active:
            ang[k] = min(max_deg[k], ang[k] + step * rates[k])
        apply(ang)
        d = h.seg_min_mm(joints)
        hit = [k for k, j in enumerate(joints) if d[j] <= -squeeze_mm]
        if hit:
            kmax = max(hit)
            for k in range(kmax + 1):
                if not frozen[k]:
                    ang[k] = prev[k]
                    frozen[k] = True
            apply(ang)
    return ang, start, h.seg_min_mm(joints)


def _settle_chain(h, joints, axes, ang, min_deg, max_deg, squeeze_mm, base, coupled_last=0.7, passes=6, segs=None):
    """After closing: trade angle between joints (coordinate descent) to pull every segment onto the handle,
    so a finger whose tip landed first still wraps with its base. Same no-sinking rule; small DIP coupling prior."""
    def apply(a):
        for j, ax, t in zip(joints, axes, a):
            h.basis[j] = base[j] @ Matrix.Rotation(t * 3.14159265 / 180.0, 4, ax)
        h.update_halves()

    segs = segs or joints

    def cost(a):
        apply(a)
        d = h.seg_min_mm(segs)
        if min(d.values()) < -squeeze_mm:
            return None
        prior = 0.0 if coupled_last is None else COUPLING_PENALTY_MM_PER_10DEG * abs(a[-1] - coupled_last * a[-2]) / 10.0
        return sum(max(v, 0.0) for v in d.values()) + prior

    best_a = list(ang)
    best = cost(best_a)
    if best is None:
        best = 1e9
    for _ in range(passes):
        improved = False
        for k in range(len(joints)):
            for dlt in (16, -16, 8, -8, 4, -4, 2, -2, 1, -1):
                a = list(best_a)
                a[k] = min(max_deg[k], max(min_deg[k], a[k] + dlt))
                c = cost(a)
                if c is not None and c < best - 1e-3:
                    best, best_a, improved = c, a, True
        if not improved:
            break
    apply(best_a)
    return best_a, h.seg_min_mm(segs)


PLACEMENTS_JSON = __import__("os").path.join(
    __import__("os").path.dirname(__file__) if "__file__" in globals() else "", "grip_placements.json")


def save_placement(arm_name, weapon_name, bone="hand_r", path=None):
    """Store the weapon's transform relative to `bone` (current pose) as the default placement."""
    import json, os
    path = path or PLACEMENTS_JSON
    arm, w = bpy.data.objects[arm_name], bpy.data.objects[weapon_name]
    bone_w = arm.matrix_world @ arm.pose.bones[bone].matrix
    rel = bone_w.inverted() @ w.matrix_world
    data = json.load(open(path)) if os.path.exists(path) else {}
    side = bone.rsplit("_", 1)[1]
    thumb = {f"thumb_0{k}_{side}": list(arm.pose.bones[f"thumb_0{k}_{side}"].matrix_basis.to_quaternion())
             for k in (1, 2, 3)}
    data[weapon_name] = {"bone": bone, "matrix_in_bone_space": [list(r) for r in rel],
                         "thumb_start_quat_wxyz": thumb,
                         "note": "weapon matrix_world = (armature.matrix_world @ pose_bone.matrix) @ this; "
                                 "thumb_start = Hayden's hand-set thumb pose the squeeze starts from"}
    with open(path, "w") as f:
        json.dump(data, f, indent=1)
    return path


def load_placement(arm_name, weapon_name, path=None):
    import json, os
    path = path or PLACEMENTS_JSON
    if not os.path.exists(path):
        return False
    entry = json.load(open(path)).get(weapon_name)
    if not entry:
        return False
    arm, w = bpy.data.objects[arm_name], bpy.data.objects[weapon_name]
    for bname, q in entry.get("thumb_start_quat_wxyz", {}).items():
        arm.pose.bones[bname].matrix_basis = Quaternion(q).to_matrix().to_4x4()
    bpy.context.view_layer.update()
    bone_w = arm.matrix_world @ arm.pose.bones[entry["bone"]].matrix
    w.matrix_world = bone_w @ Matrix(entry["matrix_in_bone_space"])
    bpy.context.view_layer.update()
    return True


def seat_weapon(h, squeeze_mm=1.0, max_mm=40.0):
    """Slide the weapon along the palm normal (either way) until it rests on the palm skin: deepest palm
    penetration == squeeze_mm. Fingers are ignored here; MetaHuman's rest pose already curls them."""
    M = h.fk()
    n_arm = _palm_normal(h, M)
    n_w = (h.arm_w.to_3x3() @ n_arm).normalized()
    segs = [None]
    w = h.weapon
    mw0 = w.matrix_world.copy()

    def place(mm):
        m = mw0.copy()
        m.translation = mw0.translation + n_w * (mm / 1000.0)
        _set_weapon(h, m)
        return min(h.seg_min_mm(segs).values())

    lo, hi = -max_mm, max_mm          # palm depth is monotonic in the offset: deeper at lo, clear at hi
    for _ in range(16):
        mid = (lo + hi) / 2
        if place(mid) >= -squeeze_mm:
            hi = mid
        else:
            lo = mid
    place(hi)
    return hi


def solve_grip(arm_name, body_name, weapon_name, side="r", squeeze_mm=1.0, cup_deg=(0.0, 0.0, 4.0, 9.0),
               do_thumb=True, placement="saved", finger_mode="close", from_current=False):
    """placement: "saved" (grip_placements.json, else leave the weapon where it is), "keep" (leave it),
    "thumb_web" (tuck into the thumb web, across the distal palm crease, then centre + seat) or
    "auto" (old index-to-heel diagonal + centre + seat). finger_mode: "close" (GripKit-style), "wrap" or "rest" (searches)."""
    arm, body, weapon = bpy.data.objects[arm_name], bpy.data.objects[body_name], bpy.data.objects[weapon_name]
    if not from_current:                    # from_current: keep the user's finger pose and close from there
        reset_hand(arm_name, side)
    else:
        cup_deg = (0.0, 0.0, 0.0, 0.0)
    report = {"fingers": {}, "squeeze_mm": squeeze_mm, "placement": placement}
    if placement == "saved":
        report["placement"] = "saved" if load_placement(arm_name, weapon_name) else "keep (no saved placement)"
    h = _Hand(arm, body, weapon, side)
    s = side
    M = h.fk()
    n = _palm_normal(h, M)
    for f, c in zip(FINGERS, cup_deg):          # cup the palm first, so seating sees the cupped palm
        if c:
            mc = f"{f}_metacarpal_{s}"
            ax = _flex_axis(M, mc, f"{f}_01_{s}", None, n)
            h.basis[mc] = h.basis[mc] @ Matrix.Rotation(c * 3.14159265 / 180.0, 4, ax)
    M = h.fk()
    if placement == "thumb_web":
        place_thumb_web(h)                      # the thumb web is the anchor: no sliding along the grip
        report["seated_mm"] = round(seat_weapon(h, squeeze_mm), 1)
    elif placement == "auto":
        place_diagonal(h)
        report["slid_along_grip_mm"] = round(centre_on_grip(h), 1)
        report["seated_mm"] = round(seat_weapon(h, squeeze_mm), 1)
    report["palm_start_mm"] = round(h.seg_min_mm([None])[None], 1)

    for f in FINGERS:
        joints = [f"{f}_01_{s}", f"{f}_02_{s}", f"{f}_03_{s}"]
        axes = [_flex_axis(M, joints[0], joints[1], None, n),
                _flex_axis(M, joints[1], joints[2], None, n),
                _flex_axis(M, joints[2], None, joints[1], n)]
        if finger_mode == "close":
            base = {j: h.basis[j].copy() for j in joints}
            ang, start, final = _close_chain(h, joints, axes, MIN_DEG, MAX_DEG, squeeze_mm)
            # Hayden (pool-cue photos): in a real squeeze EVERY finger segment touches the handle and the palm
            # folds in to make that happen. So settle with the metacarpal free too (the palm cups toward the
            # handle) and minimise the gap of all three segments.
            mc = f"{f}_metacarpal_{s}"
            mc_axis = _flex_axis(h.fk(), mc, joints[0], None, n)
            chain = [mc] + joints
            base[mc] = h.basis[mc].copy()
            for j, t, ax in zip(joints, ang, axes):          # bake the closed angles into the base
                base[j] = base[j] @ Matrix.Rotation(t * 3.14159265 / 180.0, 4, ax)
            mins = (0.0,) + tuple(m - a for m, a in zip(MIN_DEG, ang))
            maxs = (PALM_CUP_MAX_DEG[f],) + tuple(m - a for m, a in zip(MAX_DEG, ang))
            rel, final = _settle_chain(h, chain, [mc_axis] + axes, [0.0, 0.0, 0.0, 0.0], mins, maxs, squeeze_mm,
                                       base, segs=joints, coupled_last=None)
            report.setdefault("palm_cup_deg", {})[f] = round(rel[0], 1)
            ang = [a + r for a, r in zip(ang, rel[1:])]
        else:
            ang, start, final = _fit_chain(h, joints, axes, MIN_DEG, MAX_DEG, squeeze_mm, mode=finger_mode)
        M = h.fk()
        report["fingers"][f] = {"deg": [round(a, 1) for a in ang],
                                "start_mm": {k: round(v, 1) for k, v in start.items()},
                                "final_mm": {k: round(v, 1) for k, v in final.items()}}

    if do_thumb == "over_index":
        report["fingers"]["thumb"] = solve_thumb_over_index(h, squeeze_mm)
    elif do_thumb:
        joints = [f"thumb_01_{s}", f"thumb_02_{s}", f"thumb_03_{s}"]
        go = h.arm_w_inv @ h.grip_origin
        ga = (h.arm_w_inv.to_3x3() @ h.grip_axis).normalized()
        axes = []
        for j, nxt, prv in ((joints[0], joints[1], None), (joints[1], joints[2], None), (joints[2], None, joints[1])):
            p = M[j].translation
            closest = go + ga * (p - go).dot(ga)
            axes.append(_flex_axis(M, j, nxt, prv, (closest - p).normalized()))
        ang, start, final = _fit_chain(h, joints, axes, THUMB_MIN_DEG, THUMB_MAX_DEG, squeeze_mm, mode="rest")
        report["fingers"]["thumb"] = {"deg": [round(a, 1) for a in ang],
                                      "start_mm": {k: round(v, 1) for k, v in start.items()},
                                      "final_mm": {k: round(v, 1) for k, v in final.items()}}

    report["palm_min_mm"] = round(h.seg_min_mm([None])[None], 1)
    for name, mb in h.basis.items():
        arm.pose.bones[name].matrix_basis = mb
    bpy.context.view_layer.update()
    return report


def _deformed_world(h, idx_list, M=None):
    M = M or h.fk()
    D = {n: M[n] @ h.rest_inv[n] for n in h.order}
    out = []
    for i in idx_list:
        co, ws, _ = h.verts[i]
        p = Vector((0.0, 0.0, 0.0))
        for b, w in ws:
            p += w * ((D.get(b) or h.static_D[b]) @ co)
        out.append(h.arm_w @ p)
    return out


def _finger_surface_bvh(h, segs):
    """BVH of the skin of the given finger segments in their CURRENT pose (fingers are solved first)."""
    pick = [i for seg in segs for i in h.by_seg.get(seg, ())]
    local = {h.vidx[i]: k for k, i in enumerate(pick)}
    pos = _deformed_world(h, pick)
    polys = [tuple(local[v] for v in p.vertices) for p in h.body.data.polygons if all(v in local for v in p.vertices)]
    return BVHTree.FromPolygons(pos, polys)


def _signed_min_mm(bvh, pts):
    best = 1e9
    for pw in pts:
        loc, nrm, _, dist = bvh.find_nearest(pw)
        if loc is None:
            continue
        best = min(best, dist if (pw - loc).dot(nrm) >= 0 else -dist)
    return best * 1000.0


def solve_thumb_over_index(h, squeeze_mm=1.0, grid=6):
    """Closed-fist thumb (Hayden): the thumb pad rests on top of the closed index finger (its middle segment),
    wrapping over the fingers - not standing up beside the handle. Searches thumb_01/02/03 flexion toward the
    index's middle segment; the thumb may not sink deeper than squeeze_mm into the weapon or into the fingers."""
    s = h.s
    finger_segs = [f"index_02_{s}", f"index_03_{s}", f"middle_02_{s}", f"middle_03_{s}"]
    fbvh = _finger_surface_bvh(h, finger_segs)
    M = h.fk()
    target_pts = _deformed_world(h, h.by_seg[f"index_02_{s}"], M)
    target = sum(target_pts, Vector()) / len(target_pts)
    target_arm = h.arm_w_inv @ target
    joints = [f"thumb_01_{s}", f"thumb_02_{s}", f"thumb_03_{s}"]
    axes = []
    for j, nxt, prv in ((joints[0], joints[1], None), (joints[1], joints[2], None), (joints[2], None, joints[1])):
        p = M[j].translation
        axes.append(_flex_axis(M, j, nxt, prv, (target_arm - p).normalized()))
    base = {j: h.basis[j].copy() for j in joints}
    thumb_idx = {j: h.by_seg.get(j, []) for j in joints}

    def apply(a):
        for j, ax, t in zip(joints, axes, a):
            h.basis[j] = base[j] @ Matrix.Rotation(t * 3.14159265 / 180.0, 4, ax)

    def cost(a, stride=1):
        apply(a)
        M2 = h.fk()
        worst = 1e9
        for j in joints:
            pts = _deformed_world(h, thumb_idx[j][::stride], M2)
            worst = min(worst, _signed_min_mm(fbvh, pts))
            d_w = h.seg_min_mm([j], M2, stride)[j]
            worst = min(worst, d_w)
        if worst < -squeeze_mm:
            return None, None
        pad = _signed_min_mm(fbvh, _deformed_world(h, thumb_idx[joints[2]][::stride], M2))
        return abs(pad), pad

    lo, hi = (-30, -30, -10), (60, 70, 80)
    best, best_a = None, [0.0, 0.0, 0.0]
    for t1 in range(lo[0], hi[0] + 1, grid):
        for t2 in range(lo[1], hi[1] + 1, grid):
            a = [t1, t2, max(lo[2], min(hi[2], 0.8 * t2))]
            c, _ = cost(a, stride=3)
            if c is not None and (best is None or c < best):
                best, best_a = c, a
    best = cost(best_a)[0]
    best = 1e9 if best is None else best
    for _ in range(5):
        improved = False
        for k in range(3):
            for dlt in (8, -8, 4, -4, 2, -2, 1, -1):
                a = list(best_a)
                a[k] = min(hi[k], max(lo[k], a[k] + dlt))
                c, _ = cost(a)
                if c is not None and c < best - 1e-3:
                    best, best_a, improved = c, a, True
        if not improved:
            break
    _, pad = cost(best_a)
    return {"deg": [round(v, 1) for v in best_a], "thumb_pad_to_index_mm": None if pad is None else round(pad, 1)}


def reset_hand(arm_name, side="r"):
    arm = bpy.data.objects[arm_name]
    for n in _subtree(arm, f"hand_{side}")[1:]:
        arm.pose.bones[n].matrix_basis = Matrix.Identity(4)
    bpy.context.view_layer.update()
