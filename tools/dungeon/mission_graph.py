#!/usr/bin/env python3
"""
Ashen Spire — Seeded Cyclic Dungeon Mission-Graph Generator & Validators (Milestone B Spike C).

Implements Dormans / Unexplored-style mission graphs with 1–2 genuine gameplay cycles:
  - lock_key: long open arc holds a key that unlocks a short gated arc
  - lever_gate: side loop reaches a lever that opens a gated shortcut/passage
  - shortcut_back: one-way return edge ("does not open from this side") from late loop to earlier hub

Pure Python (+ optional Pillow for deterministic PNG rendering). Zero machine-specific paths.
"""

from __future__ import annotations

import argparse
import dataclasses
import json
import math
import random
import statistics
import sys
from collections import deque
from dataclasses import dataclass, field
from pathlib import Path
from typing import Dict, FrozenSet, List, Optional, Sequence, Set, Tuple

REPO_ROOT = Path(__file__).resolve().parents[2]

NODE_KINDS = ("start", "hub", "combat", "key", "lever", "lock", "shrine", "treasure", "boss", "goal")
EDGE_KINDS = ("open", "locked", "gated", "shortcut")
CYCLE_KINDS = ("lock_key", "lever_gate", "shortcut_back")


@dataclass
class MissionNode:
    node_id: str
    kind: str
    layer: int
    lane: int = 0
    provides: Optional[str] = None  # key_id or lever_id granted on visiting
    cycle_ids: List[str] = field(default_factory=list)


@dataclass
class MissionEdge:
    src: str
    dst: str
    kind: str = "open"  # open | locked | gated | shortcut
    bidirectional: bool = True
    requires: Optional[str] = None  # key_id or lever_id required to traverse
    cycle_id: Optional[str] = None


@dataclass
class CycleRecord:
    cycle_id: str
    kind: str  # lock_key | lever_gate | shortcut_back
    nodes: List[str]
    requirement_id: Optional[str] = None


@dataclass
class MissionGraph:
    seed: int
    nodes: Dict[str, MissionNode] = field(default_factory=dict)
    edges: List[MissionEdge] = field(default_factory=list)
    cycles: List[CycleRecord] = field(default_factory=list)

    def add_node(self, node: MissionNode) -> None:
        if node.node_id in self.nodes:
            raise ValueError(f"Duplicate node_id: {node.node_id}")
        self.nodes[node.node_id] = node

    def has_undirected_edge(self, u: str, v: str) -> bool:
        for e in self.edges:
            if (e.src == u and e.dst == v) or (e.src == v and e.dst == u):
                return True
        return False

    def add_edge(self, edge: MissionEdge) -> None:
        if edge.src == edge.dst:
            raise ValueError(f"Self-loop forbidden on {edge.src}")
        if edge.src not in self.nodes or edge.dst not in self.nodes:
            raise ValueError(f"Edge references missing node: {edge.src} -> {edge.dst}")
        if self.has_undirected_edge(edge.src, edge.dst):
            raise ValueError(f"Parallel edge forbidden between {edge.src} and {edge.dst}")
        self.edges.append(edge)

    def to_dict(self) -> dict:
        return {
            "seed": self.seed,
            "nodes": [dataclasses.asdict(n) for n in self.nodes.values()],
            "edges": [dataclasses.asdict(e) for e in self.edges],
            "cycles": [dataclasses.asdict(c) for c in self.cycles],
        }


# ---------------------------------------------------------------------------
# Seeded Dormans-style cyclic grammar generator
# ---------------------------------------------------------------------------

def generate_mission_graph(seed: int) -> MissionGraph:
    """Deterministically generates a 1-to-2-cycle dungeon mission graph for `seed`."""
    rng = random.Random(seed)
    g = MissionGraph(seed=seed)
    counter = 0

    def next_id(prefix: str) -> str:
        nonlocal counter
        counter += 1
        return f"{prefix}_{counter}"

    # Spine start -> entry hub
    g.add_node(MissionNode("start", "start", layer=0, lane=0))
    entry = next_id("hub")
    g.add_node(MissionNode(entry, "hub", layer=1, lane=0))
    g.add_edge(MissionEdge("start", entry, kind="open", bidirectional=True))

    num_cycles = rng.choice([1, 2, 2])  # bias slightly toward rich 2-cycle floors while testing both 1 & 2
    # Pick 1 or 2 distinct cycle templates so layouts have varied gameplay loops
    primary_kind = rng.choice(["lock_key", "lever_gate"])
    cycle_kinds = [primary_kind]
    if num_cycles == 2:
        second_choices = [k for k in CYCLE_KINDS if k != primary_kind]
        cycle_kinds.append(rng.choice(second_choices))

    current_anchor = entry
    current_layer = 1
    early_hub = entry

    for idx, ckind in enumerate(cycle_kinds, start=1):
        cid = f"C{idx}"
        if ckind == "lock_key":
            key_id = f"key_{idx}"
            # Long upper arc (3 nodes: combat -> key -> optional combat)
            u1 = next_id("combat")
            u2 = next_id("key")
            u3 = next_id("combat")
            # Short lower arc: gated lock node -> merge hub
            l1 = next_id("lock")
            merge = next_id("hub")

            g.add_node(MissionNode(u1, "combat", layer=current_layer + 1, lane=-1, cycle_ids=[cid]))
            g.add_node(MissionNode(u2, "key", layer=current_layer + 2, lane=-1, provides=key_id, cycle_ids=[cid]))
            g.add_node(MissionNode(u3, "combat", layer=current_layer + 3, lane=-1, cycle_ids=[cid]))
            g.add_node(MissionNode(l1, "lock", layer=current_layer + 2, lane=1, cycle_ids=[cid]))
            g.add_node(MissionNode(merge, "hub", layer=current_layer + 4, lane=0, cycle_ids=[cid]))
            g.nodes[current_anchor].cycle_ids.append(cid)

            # Dormans lock-key cycle:
            #   Main progression: anchor --(locked:key)--> lock_room -> merge
            #   Key wing: anchor -> u1 -> u2(key) -> u3, with one-way shortcut merge -> u3 closing the loop.
            g.add_edge(MissionEdge(current_anchor, u1, kind="open", bidirectional=True, cycle_id=cid))
            g.add_edge(MissionEdge(u1, u2, kind="open", bidirectional=True, cycle_id=cid))
            g.add_edge(MissionEdge(u2, u3, kind="open", bidirectional=True, cycle_id=cid))
            g.add_edge(MissionEdge(current_anchor, l1, kind="locked", bidirectional=True, requires=key_id, cycle_id=cid))
            g.add_edge(MissionEdge(l1, merge, kind="open", bidirectional=True, cycle_id=cid))
            g.add_edge(MissionEdge(merge, u3, kind="shortcut", bidirectional=False, cycle_id=cid))

            g.cycles.append(CycleRecord(
                cycle_id=cid,
                kind="lock_key",
                nodes=[current_anchor, u1, u2, u3, merge, l1],
                requirement_id=key_id,
            ))
            current_anchor = merge
            current_layer += 4

        elif ckind == "lever_gate":
            lever_id = f"lever_{idx}"
            # Genuine progression lever-gate cycle:
            #   Main progression: anchor --(gated:lever)--> gate_room -> merge (blocked until lever is pulled!)
            #   Lever wing: anchor -> s1 -> s2(lever) -> s3, with one-way return shortcut merge -> s3 closing the loop.
            s1 = next_id("combat")
            s2 = next_id("lever")
            s3 = next_id("shrine" if rng.random() < 0.5 else "combat")
            gate_room = next_id("gate")
            merge = next_id("hub")

            g.add_node(MissionNode(s1, "combat", layer=current_layer + 1, lane=-1, cycle_ids=[cid]))
            g.add_node(MissionNode(s2, "lever", layer=current_layer + 2, lane=-1, provides=lever_id, cycle_ids=[cid]))
            g.add_node(MissionNode(s3, "shrine" if s3.startswith("shrine") else "combat", layer=current_layer + 3, lane=-1, cycle_ids=[cid]))
            g.add_node(MissionNode(gate_room, "lock", layer=current_layer + 2, lane=1, cycle_ids=[cid]))
            g.add_node(MissionNode(merge, "hub", layer=current_layer + 4, lane=0, cycle_ids=[cid]))
            g.nodes[current_anchor].cycle_ids.append(cid)

            # Open wing to pull lever
            g.add_edge(MissionEdge(current_anchor, s1, kind="open", bidirectional=True, cycle_id=cid))
            g.add_edge(MissionEdge(s1, s2, kind="open", bidirectional=True, cycle_id=cid))
            g.add_edge(MissionEdge(s2, s3, kind="open", bidirectional=True, cycle_id=cid))
            # Gated forward passage opened once lever is pulled
            g.add_edge(MissionEdge(current_anchor, gate_room, kind="gated", bidirectional=True, requires=lever_id, cycle_id=cid))
            g.add_edge(MissionEdge(gate_room, merge, kind="open", bidirectional=True, cycle_id=cid))
            # One-way return from merge -> s3 closes the loop after opening the gate
            g.add_edge(MissionEdge(merge, s3, kind="shortcut", bidirectional=False, cycle_id=cid))

            g.cycles.append(CycleRecord(
                cycle_id=cid,
                kind="lever_gate",
                nodes=[current_anchor, s1, s2, s3, merge, gate_room],
                requirement_id=lever_id,
            ))
            current_anchor = merge
            current_layer += 4

        elif ckind == "shortcut_back":
            # Forward wing: current_anchor -> w1(combat) -> w2(shrine) -> merge
            # Plus one-way shortcut-back from w2 -> sc_mid -> early_hub (closes macro loop back to early floor!)
            w1 = next_id("combat")
            w2 = next_id("shrine")
            sc_mid = next_id("combat")
            merge = next_id("hub")

            g.add_node(MissionNode(w1, "combat", layer=current_layer + 1, lane=0, cycle_ids=[cid]))
            g.add_node(MissionNode(w2, "shrine", layer=current_layer + 2, lane=0, cycle_ids=[cid]))
            g.add_node(MissionNode(sc_mid, "combat", layer=max(2, (current_layer + 2) // 2), lane=2, cycle_ids=[cid]))
            g.add_node(MissionNode(merge, "hub", layer=current_layer + 3, lane=0))
            g.nodes[current_anchor].cycle_ids.append(cid)
            g.nodes[early_hub].cycle_ids.append(cid)

            g.add_edge(MissionEdge(current_anchor, w1, kind="open", bidirectional=True, cycle_id=cid))
            g.add_edge(MissionEdge(w1, w2, kind="open", bidirectional=True, cycle_id=cid))
            g.add_edge(MissionEdge(w2, merge, kind="open", bidirectional=True))
            # One-way shortcut-back loop
            g.add_edge(MissionEdge(w2, sc_mid, kind="shortcut", bidirectional=False, cycle_id=cid))
            g.add_edge(MissionEdge(sc_mid, early_hub, kind="shortcut", bidirectional=False, cycle_id=cid))

            # Record the actual closed loop path from early_hub -> ... -> current_anchor -> w1 -> w2 -> sc_mid -> early_hub
            spine_path: List[str] = [early_hub]
            if early_hub != current_anchor:
                undir_tmp: Dict[str, List[str]] = {nid: [] for nid in g.nodes}
                for ex in g.edges:
                    if ex.src != sc_mid and ex.dst != sc_mid:
                        undir_tmp[ex.src].append(ex.dst)
                        undir_tmp[ex.dst].append(ex.src)
                parent: Dict[str, Optional[str]] = {early_hub: None}
                dq_p = deque([early_hub])
                while dq_p:
                    cur_p = dq_p.popleft()
                    if cur_p == current_anchor:
                        break
                    for nxt_p in undir_tmp[cur_p]:
                        if nxt_p not in parent:
                            parent[nxt_p] = cur_p
                            dq_p.append(nxt_p)
                rev: List[str] = []
                walk: Optional[str] = current_anchor
                while walk is not None:
                    rev.append(walk)
                    walk = parent.get(walk)
                spine_path = list(reversed(rev))

            g.cycles.append(CycleRecord(
                cycle_id=cid,
                kind="shortcut_back",
                nodes=spine_path + [w1, w2, sc_mid],
                requirement_id=None,
            ))
            current_anchor = merge
            current_layer += 3

    # Optional 1–2 small side branches (treasure / shrine dead-ends, bounded by dead-end ratio)
    num_side_branches = rng.choice([0, 1, 1, 2])
    branch_candidates = [nid for nid, n in g.nodes.items() if n.kind in ("hub", "combat") and nid != "start"]
    rng.shuffle(branch_candidates)
    for b_idx in range(min(num_side_branches, len(branch_candidates))):
        host_id = branch_candidates[b_idx]
        host = g.nodes[host_id]
        bkind = "treasure" if b_idx == 0 else "shrine"
        bid = next_id(bkind)
        # Put dead-end on an unoccupied lane offset at host.layer + 1
        used_lanes = {n.lane for n in g.nodes.values() if n.layer == host.layer + 1}
        lane = -2 if -2 not in used_lanes else (2 if 2 not in used_lanes else max(used_lanes, default=0) + 1)
        g.add_node(MissionNode(bid, bkind, layer=host.layer + 1, lane=lane))
        g.add_edge(MissionEdge(host_id, bid, kind="open", bidirectional=True))

    # Finale: Boss -> Goal
    boss = next_id("boss")
    g.add_node(MissionNode(boss, "boss", layer=current_layer + 1, lane=0))
    g.add_node(MissionNode("goal", "goal", layer=current_layer + 2, lane=0))
    g.add_edge(MissionEdge(current_anchor, boss, kind="open", bidirectional=True))
    g.add_edge(MissionEdge(boss, "goal", kind="open", bidirectional=True))

    return g


# ---------------------------------------------------------------------------
# Fail-Closed Validators & Flow Metrics
# ---------------------------------------------------------------------------

def _state_space_bfs(
    g: MissionGraph,
    start_node: str,
    disabled_edge_indices: Optional[Set[int]] = None,
) -> Tuple[Set[str], Dict[str, int], Set[Tuple[str, FrozenSet[str]]]]:
    """
    Runs progression-aware BFS over (node_id, frozenset(acquired_items)).
    Respects directed one-way edges and locked/gated edge requirements.
    Returns (visited_nodes, min_steps_to_node, visited_states).
    """
    disabled = disabled_edge_indices or set()
    adj: Dict[str, List[Tuple[str, Optional[str]]]] = {nid: [] for nid in g.nodes}
    for idx, e in enumerate(g.edges):
        if idx in disabled or e.src not in g.nodes or e.dst not in g.nodes:
            continue
        adj[e.src].append((e.dst, e.requires))
        if e.bidirectional:
            adj[e.dst].append((e.src, e.requires))

    init_items: Set[str] = set()
    if start_node in g.nodes and g.nodes[start_node].provides:
        init_items.add(g.nodes[start_node].provides)
    init_state = (start_node, frozenset(init_items))

    visited_states: Set[Tuple[str, FrozenSet[str]]] = {init_state}
    visited_nodes: Set[str] = {start_node}
    min_steps: Dict[str, int] = {start_node: 0}
    q: deque[Tuple[str, FrozenSet[str], int]] = deque([(start_node, frozenset(init_items), 0)])

    while q:
        u, items, dist = q.popleft()
        for v, req in adj.get(u, ()):
            if req is not None and req not in items:
                continue
            next_items = items
            prov = g.nodes[v].provides
            if prov and prov not in items:
                next_items = items | {prov}
            st = (v, next_items)
            if st not in visited_states:
                visited_states.add(st)
                visited_nodes.add(v)
                if v not in min_steps or dist + 1 < min_steps[v]:
                    min_steps[v] = dist + 1
                q.append((v, next_items, dist + 1))

    return visited_nodes, min_steps, visited_states


def _can_reach_target_from_state(
    g: MissionGraph,
    start_state: Tuple[str, FrozenSet[str]],
    targets: Set[str],
) -> bool:
    adj: Dict[str, List[Tuple[str, Optional[str]]]] = {nid: [] for nid in g.nodes}
    for e in g.edges:
        if e.src not in g.nodes or e.dst not in g.nodes:
            continue
        adj[e.src].append((e.dst, e.requires))
        if e.bidirectional:
            adj[e.dst].append((e.src, e.requires))

    seen: Set[Tuple[str, FrozenSet[str]]] = {start_state}
    q: deque[Tuple[str, FrozenSet[str]]] = deque([start_state])
    while q:
        u, items = q.popleft()
        if u in targets:
            return True
        for v, req in adj.get(u, ()):
            if req is not None and req not in items:
                continue
            next_items = items | {g.nodes[v].provides} if g.nodes[v].provides else items
            st = (v, next_items)
            if st not in seen:
                seen.add(st)
                q.append(st)
    return False


def validate_mission_graph(
    g: MissionGraph,
    max_dead_end_ratio: float = 0.35,
    min_cycles: int = 1,
) -> Tuple[bool, List[str], Dict[str, float]]:
    """
    Validates a mission graph fail-closed. Returns (is_valid, errors, metrics).
    Checks:
      1. start and goal exist, no parallel edges or self-loops
      2. 100% node reachability + goal reachability under directed & lock/gate progression
      3. Every key/lever is strictly reachable BEFORE its lock/gate (lock/gate edge removed individually)
      4. No one-way soft-lock trap (every visited state can still reach start or goal)
      5. Undirected cyclomatic number (E - V + 1) >= min_cycles AND every cycle record has >= 4 distinct nodes
      6. Dead-end ratio (degree-1 non-start/non-goal nodes / total nodes) <= max_dead_end_ratio
    """
    errors: List[str] = []

    if "start" not in g.nodes:
        errors.append("Missing 'start' node")
    if "goal" not in g.nodes:
        errors.append("Missing 'goal' node")
    if errors:
        return False, errors, {}

    # 1. Duplicate/parallel edge & self-loop integrity
    seen_pairs: Set[Tuple[str, str]] = set()
    undirected_deg: Dict[str, int] = {nid: 0 for nid in g.nodes}
    for e in g.edges:
        if e.src == e.dst:
            errors.append(f"Self-loop on {e.src}")
        if e.src not in g.nodes or e.dst not in g.nodes:
            errors.append(f"Dangling edge {e.src} -> {e.dst}")
            continue
        pair = (min(e.src, e.dst), max(e.src, e.dst))
        if pair in seen_pairs:
            errors.append(f"Parallel edge between {e.src} and {e.dst}")
        seen_pairs.add(pair)
        undirected_deg[e.src] += 1
        undirected_deg[e.dst] += 1

    # 2. Full state-space progression reachability
    visited_nodes, min_steps, visited_states = _state_space_bfs(g, "start")
    unreachable = sorted(set(g.nodes.keys()) - visited_nodes)
    if unreachable:
        errors.append(f"Unreachable nodes ({len(unreachable)}): {', '.join(unreachable[:5])}")
    if "goal" not in visited_nodes:
        errors.append("Goal is unreachable from start")

    # 3. Every key/lever strictly reachable BEFORE its lock/gate (with that edge removed individually)
    providers: Dict[str, List[str]] = {}
    for nid, n in g.nodes.items():
        if n.provides:
            providers.setdefault(n.provides, []).append(nid)

    locked_edge_count = 0
    for idx, e in enumerate(g.edges):
        if e.requires is None:
            continue
        locked_edge_count += 1
        prov_nodes = providers.get(e.requires, [])
        if not prov_nodes:
            errors.append(f"Locked edge {e.src}->{e.dst} requires '{e.requires}' which no node provides")
            continue
        vis_without_lock, _, _ = _state_space_bfs(g, "start", disabled_edge_indices={idx})
        if not any(pn in vis_without_lock for pn in prov_nodes):
            errors.append(
                f"Requirement '{e.requires}' (on {prov_nodes}) is NOT reachable before its own lock/gate {e.src}->{e.dst}"
            )
        if "goal" in vis_without_lock:
            errors.append(
                f"Redundant lock/gate {e.src}->{e.dst} (requires '{e.requires}'): goal is still reachable with this edge removed"
            )

    # 4. No soft-lock trap from any reachable state (must still be able to reach goal or start)
    for st in visited_states:
        if not _can_reach_target_from_state(g, st, {"goal", "start"}):
            errors.append(f"Soft-lock trap at node '{st[0]}' (cannot reach goal or start)")
            break

    # 5. Topological cycle count (undirected cyclomatic complexity on connected graph: E - V + C)
    # Count connected components on undirected graph
    undir_adj: Dict[str, List[str]] = {nid: [] for nid in g.nodes}
    for e in g.edges:
        if e.src in undir_adj and e.dst in undir_adj:
            undir_adj[e.src].append(e.dst)
            undir_adj[e.dst].append(e.src)

    comp_seen: Set[str] = set()
    components = 0
    for nid in g.nodes:
        if nid not in comp_seen:
            components += 1
            dq = deque([nid])
            comp_seen.add(nid)
            while dq:
                cur = dq.popleft()
                for nxt in undir_adj[cur]:
                    if nxt not in comp_seen:
                        comp_seen.add(nxt)
                        dq.append(nxt)

    cycle_rank = len(g.edges) - len(g.nodes) + components
    if cycle_rank < min_cycles:
        errors.append(f"Insufficient topological cycles: {cycle_rank} < {min_cycles}")

    for c in g.cycles:
        if len(set(c.nodes)) < 4:
            errors.append(f"Cycle {c.cycle_id} ({c.kind}) too trivial: only {len(set(c.nodes))} distinct nodes")
            continue
        missing = [nid for nid in c.nodes if nid not in g.nodes]
        if missing:
            errors.append(f"Cycle {c.cycle_id} references unknown nodes: {missing}")
            continue
        # Verify CycleRecord nodes actually form a closed undirected loop in g.edges
        n_c = len(c.nodes)
        for ci in range(n_c):
            u, v = c.nodes[ci], c.nodes[(ci + 1) % n_c]
            if v not in undir_adj.get(u, ()):
                errors.append(f"Cycle {c.cycle_id} is not a real loop: missing edge {u} -- {v}")
                break

    # 6. Dead-end ratio (degree-1 nodes excluding start & goal)
    dead_ends = [nid for nid, deg in undirected_deg.items() if deg <= 1 and nid not in ("start", "goal")]
    dead_end_ratio = len(dead_ends) / max(1, len(g.nodes))
    if dead_end_ratio > max_dead_end_ratio + 1e-9:
        errors.append(f"Dead-end ratio {dead_end_ratio:.3f} exceeds max {max_dead_end_ratio:.3f} ({dead_ends})")

    # Compute flow metrics
    goal_dist = float(min_steps.get("goal", -1))
    branching_nodes = sum(1 for deg in undirected_deg.values() if deg >= 3)
    metrics = {
        "node_count": float(len(g.nodes)),
        "edge_count": float(len(g.edges)),
        "cycle_rank": float(cycle_rank),
        "recorded_cycles": float(len(g.cycles)),
        "dead_ends": float(len(dead_ends)),
        "dead_end_ratio": round(dead_end_ratio, 4),
        "critical_path_len": goal_dist,
        "branching_nodes": float(branching_nodes),
        "locked_edges": float(locked_edge_count),
    }
    return len(errors) == 0, errors, metrics


# ---------------------------------------------------------------------------
# Deterministic Pillow Renderer (with fail-closed zero-label-overlap check)
# ---------------------------------------------------------------------------

def render_mission_graph_png(
    g: MissionGraph,
    out_path: Path,
    width: int = 1280,
    height: int = 720,
) -> Dict[str, object]:
    """
    Renders `g` to `out_path` using Pillow with:
      - Deterministic layered layout (layer -> X, lane -> Y)
      - Color-blind-safe distinct shapes per node kind + distinct colors
      - Curved quadratic Bezier edges for shortcuts/back-edges and arrowheads on directed/gated edges
      - Cycle legend & flow metrics footer
      - Fail-closed bounding-box intersection check asserting ZERO overlapping node/label boxes
    """
    from PIL import Image, ImageDraw, ImageFont

    ok, errs, metrics = validate_mission_graph(g)

    img = Image.new("RGB", (width, height), (20, 24, 32))
    draw = ImageDraw.Draw(img)

    font_title = ImageFont.load_default(size=22)
    font_node = ImageFont.load_default(size=13)
    font_small = ImageFont.load_default(size=12)

    # Title bar
    cycle_desc = ", ".join(f"{c.cycle_id}:{c.kind}" for c in g.cycles) or "none"
    title = f"Ashen Spire Mission Graph - Seed {g.seed}   |   Cycles ({int(metrics.get('cycle_rank', 0))}): {cycle_desc}"
    draw.text((28, 18), title, fill=(235, 240, 248), font=font_title)

    # Compute deterministic layered coordinates
    layers = sorted({n.layer for n in g.nodes.values()})
    lanes = sorted({n.lane for n in g.nodes.values()})
    min_layer, max_layer = min(layers), max(layers)
    min_lane, max_lane = min(lanes), max(lanes)

    pad_l, pad_r = 90, 90
    pad_t, pad_b = 110, 155
    usable_w = width - pad_l - pad_r
    usable_h = height - pad_t - pad_b

    pos: Dict[str, Tuple[float, float]] = {}
    for nid, n in g.nodes.items():
        tx = (n.layer - min_layer) / max(1, (max_layer - min_layer))
        ty = (n.lane - min_lane) / max(1, (max_lane - min_lane)) if max_lane > min_lane else 0.5
        x = pad_l + tx * usable_w
        y = pad_t + ty * usable_h
        pos[nid] = (x, y)

    # Helpers for curved Bezier paths and arrowheads
    def quad_bezier(p0, p1, p2, steps: int = 28):
        pts = []
        for s in range(steps + 1):
            t = s / steps
            mt = 1.0 - t
            x = mt * mt * p0[0] + 2 * mt * t * p1[0] + t * t * p2[0]
            y = mt * mt * p0[1] + 2 * mt * t * p1[1] + t * t * p2[1]
            pts.append((x, y))
        return pts

    def draw_dashed_polyline(pts, fill, w: int = 3, dash_every: int = 2):
        for i in range(0, len(pts) - 1, dash_every):
            draw.line([pts[i], pts[i + 1]], fill=fill, width=w)

    def draw_arrowhead(p_from, p_to, fill, tip_pullback: float = 28.0, size: float = 11.0):
        dx = p_to[0] - p_from[0]
        dy = p_to[1] - p_from[1]
        length = math.hypot(dx, dy)
        if length < 1e-3:
            return
        ux, uy = dx / length, dy / length
        tip = (p_to[0] - ux * tip_pullback, p_to[1] - uy * tip_pullback)
        base = (tip[0] - ux * size, tip[1] - uy * size)
        px, py = -uy * (size * 0.55), ux * (size * 0.55)
        draw.polygon([tip, (base[0] + px, base[1] + py), (base[0] - px, base[1] - py)], fill=fill)

    cycle_colors = {
        "C1": (95, 195, 255),
        "C2": (255, 165, 80),
        None: (130, 142, 160),
    }

    # Draw edges first
    for e in g.edges:
        p0 = pos[e.src]
        p2 = pos[e.dst]
        col = cycle_colors.get(e.cycle_id, (165, 175, 195))
        is_back_or_long = (e.kind == "shortcut") or (abs(g.nodes[e.src].layer - g.nodes[e.dst].layer) > 2)

        if e.kind == "locked":
            col = (240, 92, 92)
        elif e.kind == "gated":
            col = (245, 196, 72)
        elif e.kind == "shortcut":
            col = (110, 232, 168)

        if is_back_or_long:
            mx = (p0[0] + p2[0]) * 0.5
            my = (p0[1] + p2[1]) * 0.5
            # Curve outward away from vertical center so shortcuts never cut across interior nodes
            center_y = pad_t + usable_h * 0.5
            bend = 75.0 if my >= center_y else -75.0
            p1 = (mx, my + bend)
            pts = quad_bezier(p0, p1, p2)
            if e.kind == "shortcut":
                draw_dashed_polyline(pts, fill=col, w=3, dash_every=2)
            else:
                draw.line(pts, fill=col, width=3)
            # Place arrowheads at midpoint/70% along directed shortcut curves so node labels never cover them
            if not e.bidirectional:
                a_idx = max(1, int(len(pts) * 0.65))
                draw_arrowhead(pts[a_idx - 1], pts[a_idx], fill=col, tip_pullback=0.0, size=12.0)
            mid_pt = pts[len(pts) // 2]
        else:
            draw.line([p0, p2], fill=col, width=3)
            if not e.bidirectional:
                mid_arrow = (p0[0] + (p2[0] - p0[0]) * 0.65, p0[1] + (p2[1] - p0[1]) * 0.65)
                draw_arrowhead(p0, mid_arrow, fill=col, tip_pullback=0.0, size=12.0)
            mid_pt = ((p0[0] + p2[0]) * 0.5, (p0[1] + p2[1]) * 0.5)

        if e.requires:
            tag = f"[{e.requires}]"
            tb = draw.textbbox((0, 0), tag, font=font_small)
            tw, th = tb[2] - tb[0], tb[3] - tb[1]
            lx, ly = mid_pt[0] - tw * 0.5, mid_pt[1] - th - 6
            draw.rectangle([lx - 3, ly - 2, lx + tw + 3, ly + th + 2], fill=(28, 32, 42), outline=col)
            draw.text((lx, ly), tag, fill=col, font=font_small)

    # Draw nodes with distinct color-blind-safe shapes and track label boxes for overlap gate
    node_palette = {
        "start":    (76, 209, 132),
        "goal":     (255, 214, 92),
        "hub":      (94, 162, 245),
        "combat":   (150, 160, 178),
        "key":      (255, 198, 66),
        "lever":    (196, 130, 255),
        "lock":     (235, 92, 92),
        "shrine":   (82, 224, 214),
        "treasure": (255, 164, 72),
        "boss":     (224, 72, 118),
    }

    label_boxes: List[Tuple[str, Tuple[float, float, float, float]]] = []
    r = 22.0

    for nid, n in g.nodes.items():
        x, y = pos[nid]
        col = node_palette.get(n.kind, (180, 180, 180))
        fill_bg = (30, 36, 48)

        if n.kind in ("start", "goal"):
            draw.ellipse([x - r - 4, y - r - 4, x + r + 4, y + r + 4], fill=fill_bg, outline=col, width=3)
            draw.ellipse([x - r + 2, y - r + 2, x + r - 2, y + r - 2], fill=fill_bg, outline=col, width=2)
        elif n.kind == "key":
            pts = [(x, y - r - 2), (x + r + 2, y), (x, y + r + 2), (x - r - 2, y)]
            draw.polygon(pts, fill=fill_bg, outline=col)
            draw.line(pts + [pts[0]], fill=col, width=3)
        elif n.kind == "lever":
            pts = [(x, y - r - 2), (x + r + 2, y + r), (x - r - 2, y + r)]
            draw.polygon(pts, fill=fill_bg, outline=col)
            draw.line(pts + [pts[0]], fill=col, width=3)
        elif n.kind == "lock":
            sq_col = (245, 196, 72) if nid.startswith("gate_") else col
            draw.rectangle([x - r, y - r, x + r, y + r], fill=fill_bg, outline=sq_col, width=3)
            col = sq_col
        elif n.kind == "boss":
            pts = [
                (x + (r + 3) * math.cos(math.radians(60 * k + 30)), y + (r + 3) * math.sin(math.radians(60 * k + 30)))
                for k in range(6)
            ]
            draw.polygon(pts, fill=fill_bg, outline=col)
            draw.line(pts + [pts[0]], fill=col, width=3)
        else:
            draw.ellipse([x - r, y - r, x + r, y + r], fill=fill_bg, outline=col, width=3)

        # Short unique label below node
        short_label = n.kind.upper() if n.kind in ("start", "goal", "boss") else nid
        if n.provides:
            short_label = n.provides
        tb = draw.textbbox((0, 0), short_label, font=font_node)
        tw, th = tb[2] - tb[0], tb[3] - tb[1]
        lx = x - tw * 0.5
        ly = y + r + 6
        box = (lx - 2, ly - 1, lx + tw + 2, ly + th + 1)
        draw.rectangle(box, fill=(20, 24, 32))
        draw.text((lx, ly), short_label, fill=(232, 238, 246), font=font_node)
        label_boxes.append((nid, box))

        # Node ID badge inside shape
        badge = n.kind[:1].upper()
        bb = draw.textbbox((0, 0), badge, font=font_node)
        draw.text((x - (bb[2] - bb[0]) * 0.5, y - (bb[3] - bb[1]) * 0.5 - 1), badge, fill=col, font=font_node)

    # Check zero label-box intersections (fail-closed)
    overlaps: List[Tuple[str, str]] = []
    for i in range(len(label_boxes)):
        id_a, a = label_boxes[i]
        for j in range(i + 1, len(label_boxes)):
            id_b, b = label_boxes[j]
            if not (a[2] <= b[0] or b[2] <= a[0] or a[3] <= b[1] or b[3] <= a[1]):
                overlaps.append((id_a, id_b))

    # Footer: legend & metrics
    footer_y = height - 102
    draw.rectangle([24, footer_y, width - 24, height - 18], fill=(28, 34, 44), outline=(65, 78, 98), width=2)
    legend = (
        "SHAPES: Double-Circle=Start/Goal | Diamond=Key | Triangle=Lever | Square=Lock(Red)/Gate(Gold) | Hexagon=Boss | Circle=Room/Hub\n"
        "EDGES: Blue=C1 Open | Orange=C2 Open | Red=Locked(Key) | Gold=Gated(Lever) | Dashed-Green-Arrow=One-Way Shortcut\n"
        f"METRICS: Nodes={int(metrics.get('node_count', 0))}  Edges={int(metrics.get('edge_count', 0))}  "
        f"CycleRank={int(metrics.get('cycle_rank', 0))}  DeadEnds={int(metrics.get('dead_ends', 0))} "
        f"({metrics.get('dead_end_ratio', 0.0)*100:.1f}%)  CritPath={int(metrics.get('critical_path_len', 0))}  "
        f"Validators={'OK' if ok else 'FAIL'}  LabelOverlaps={len(overlaps)}"
    )
    draw.multiline_text((40, footer_y + 12), legend, fill=(216, 224, 236), font=font_small, spacing=6)

    out_path.parent.mkdir(parents=True, exist_ok=True)
    img.save(out_path)
    return {
        "path": str(out_path),
        "valid": ok,
        "errors": errs,
        "label_overlaps": overlaps,
        "metrics": metrics,
    }


def render_contact_sheet(image_paths: Sequence[Path], out_path: Path) -> Path:
    """Stacks rendered graph PNGs vertically into one inspectable contact sheet."""
    from PIL import Image

    imgs = [Image.open(p) for p in image_paths]
    if not imgs:
        raise ValueError("No images provided for contact sheet")
    max_w = max(im.width for im in imgs)
    gap = 16
    total_h = sum(im.height for im in imgs) + gap * (len(imgs) - 1)
    sheet = Image.new("RGB", (max_w, total_h), (12, 15, 20))
    y = 0
    for im in imgs:
        sheet.paste(im, (0, y))
        y += im.height + gap
    out_path.parent.mkdir(parents=True, exist_ok=True)
    sheet.save(out_path)
    return out_path


# ---------------------------------------------------------------------------
# Batch 500-seed evaluator CLI
# ---------------------------------------------------------------------------

def evaluate_seed_batch(num_seeds: int = 500, start_seed: int = 1) -> Dict[str, object]:
    passed = 0
    failed_seeds: List[Dict[str, object]] = []
    metric_lists: Dict[str, List[float]] = {}
    cycle_kind_counts: Dict[str, int] = {k: 0 for k in CYCLE_KINDS}

    for s in range(start_seed, start_seed + num_seeds):
        g = generate_mission_graph(s)
        ok, errs, metrics = validate_mission_graph(g)
        if ok:
            passed += 1
        else:
            failed_seeds.append({"seed": s, "errors": errs})
        for k, v in metrics.items():
            metric_lists.setdefault(k, []).append(v)
        for c in g.cycles:
            cycle_kind_counts[c.kind] = cycle_kind_counts.get(c.kind, 0) + 1

    summary = {}
    for k, vals in metric_lists.items():
        summary[k] = {
            "min": round(min(vals), 4),
            "mean": round(statistics.mean(vals), 4),
            "max": round(max(vals), 4),
        }

    return {
        "total_seeds": num_seeds,
        "passed": passed,
        "failed": len(failed_seeds),
        "failed_samples": failed_seeds[:10],
        "cycle_kind_counts": cycle_kind_counts,
        "metrics_summary": summary,
    }


def main(argv: Optional[Sequence[str]] = None) -> int:
    parser = argparse.ArgumentParser(description="Ashen Spire Cyclic Dungeon Mission-Graph Generator & Validator")
    parser.add_argument("--seeds", type=int, default=500, help="Number of seeds to generate and validate")
    parser.add_argument("--render-seeds", type=int, nargs="*", default=[1, 5, 19], help="Seed IDs to render as PNGs")
    parser.add_argument(
        "--out-dir",
        type=Path,
        default=REPO_ROOT / "Saved" / "QA" / "DungeonGraphs",
        help="Output directory for rendered PNGs and metrics JSON",
    )
    args = parser.parse_args(argv)

    batch = evaluate_seed_batch(num_seeds=args.seeds)
    args.out_dir.mkdir(parents=True, exist_ok=True)
    summary_path = args.out_dir / "mission_graph_500seed_metrics.json"
    summary_path.write_text(json.dumps(batch, indent=2), encoding="utf-8")

    rendered_paths: List[Path] = []
    overlap_failures = 0
    for s in args.render_seeds:
        g = generate_mission_graph(s)
        png_path = args.out_dir / f"seed_{s}.png"
        info = render_mission_graph_png(g, png_path)
        rendered_paths.append(png_path)
        if info["label_overlaps"]:
            overlap_failures += 1
            print(f"[RENDER FAIL] seed={s} label overlaps: {info['label_overlaps']}", file=sys.stderr)

    if rendered_paths:
        sheet_path = args.out_dir / "mission_graphs_sheet.png"
        render_contact_sheet(rendered_paths, sheet_path)

    print(
        f"[MISSION_GRAPH] passed={batch['passed']}/{batch['total_seeds']} "
        f"failed={batch['failed']} render_overlaps={overlap_failures} "
        f"cycle_kinds={batch['cycle_kind_counts']} "
        f"nodes_mean={batch['metrics_summary']['node_count']['mean']} "
        f"cycles_mean={batch['metrics_summary']['cycle_rank']['mean']} "
        f"dead_end_mean={batch['metrics_summary']['dead_end_ratio']['mean']:.3f}"
    )

    if batch["failed"] > 0 or overlap_failures > 0:
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
