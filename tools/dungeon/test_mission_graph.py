#!/usr/bin/env python3
"""
Fail-closed unit tests for tools/dungeon/mission_graph.py.

Proves:
  1. Validators REJECT every planted defect (unreachable node, key behind its own lock,
     acyclic tree, excessive dead-end ratio, one-way soft-lock trap, parallel edge).
  2. 500/500 generated seeds pass every validator deterministically (same seed -> identical JSON).
  3. Rendered PNGs have zero overlapping node labels.
"""

from __future__ import annotations

import json
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import mission_graph as mg


def _make_minimal_valid_graph() -> mg.MissionGraph:
    g = mg.MissionGraph(seed=0)
    g.add_node(mg.MissionNode("start", "start", layer=0, lane=0))
    g.add_node(mg.MissionNode("hub", "hub", layer=1, lane=0))
    g.add_node(mg.MissionNode("wing", "combat", layer=2, lane=-1))
    g.add_node(mg.MissionNode("key_room", "key", layer=3, lane=-1, provides="k1"))
    g.add_node(mg.MissionNode("lock_room", "lock", layer=2, lane=1))
    g.add_node(mg.MissionNode("merge", "hub", layer=4, lane=0))
    g.add_node(mg.MissionNode("goal", "goal", layer=5, lane=0))

    g.add_edge(mg.MissionEdge("start", "hub"))
    g.add_edge(mg.MissionEdge("hub", "wing"))
    g.add_edge(mg.MissionEdge("wing", "key_room"))
    g.add_edge(mg.MissionEdge("hub", "lock_room", kind="locked", requires="k1"))
    g.add_edge(mg.MissionEdge("lock_room", "merge"))
    g.add_edge(mg.MissionEdge("merge", "key_room", kind="shortcut", bidirectional=False))
    g.add_edge(mg.MissionEdge("merge", "goal"))
    g.cycles.append(mg.CycleRecord("C1", "lock_key", ["hub", "wing", "key_room", "merge", "lock_room"], "k1"))
    return g


def test_planted_validator_failures() -> int:
    caught = 0

    # Baseline valid graph must pass
    base = _make_minimal_valid_graph()
    ok, errs, _ = mg.validate_mission_graph(base)
    assert ok, f"Minimal valid graph unexpectedly failed: {errs}"

    # 1. Unreachable orphan node
    g1 = _make_minimal_valid_graph()
    g1.add_node(mg.MissionNode("orphan", "treasure", layer=3, lane=2))
    ok, errs, _ = mg.validate_mission_graph(g1)
    assert not ok and any("Unreachable" in e for e in errs), f"Failed to catch orphan node: {errs}"
    caught += 1

    # 2. Key placed BEHIND its own lock
    g2 = mg.MissionGraph(seed=0)
    g2.add_node(mg.MissionNode("start", "start", layer=0))
    g2.add_node(mg.MissionNode("lock_room", "lock", layer=1))
    g2.add_node(mg.MissionNode("key_room", "key", layer=2, provides="k1"))
    g2.add_node(mg.MissionNode("loop_back", "combat", layer=2, lane=1))
    g2.add_node(mg.MissionNode("goal", "goal", layer=3))
    g2.add_edge(mg.MissionEdge("start", "lock_room", kind="locked", requires="k1"))
    g2.add_edge(mg.MissionEdge("lock_room", "key_room"))
    g2.add_edge(mg.MissionEdge("key_room", "loop_back"))
    g2.add_edge(mg.MissionEdge("loop_back", "lock_room"))
    g2.add_edge(mg.MissionEdge("key_room", "goal"))
    ok, errs, _ = mg.validate_mission_graph(g2)
    assert not ok and any("NOT reachable before its own lock" in e for e in errs), f"Failed to catch key-behind-lock: {errs}"
    caught += 1

    # 3. Acyclic tree (0 cycles)
    g3 = mg.MissionGraph(seed=0)
    g3.add_node(mg.MissionNode("start", "start", layer=0))
    g3.add_node(mg.MissionNode("r1", "combat", layer=1))
    g3.add_node(mg.MissionNode("goal", "goal", layer=2))
    g3.add_edge(mg.MissionEdge("start", "r1"))
    g3.add_edge(mg.MissionEdge("r1", "goal"))
    ok, errs, _ = mg.validate_mission_graph(g3)
    assert not ok and any("Insufficient topological cycles" in e for e in errs), f"Failed to catch acyclic tree: {errs}"
    caught += 1

    # 4. Excessive dead-end ratio
    g4 = _make_minimal_valid_graph()
    for i in range(6):
        g4.add_node(mg.MissionNode(f"dead_{i}", "treasure", layer=2, lane=i + 2))
        g4.add_edge(mg.MissionEdge("hub", f"dead_{i}"))
    ok, errs, _ = mg.validate_mission_graph(g4, max_dead_end_ratio=0.35)
    assert not ok and any("Dead-end ratio" in e for e in errs), f"Failed to catch high dead-end ratio: {errs}"
    caught += 1

    # 5. One-way soft-lock trap
    g5 = _make_minimal_valid_graph()
    g5.add_node(mg.MissionNode("pit", "combat", layer=3, lane=2))
    g5.add_edge(mg.MissionEdge("hub", "pit", kind="shortcut", bidirectional=False))
    ok, errs, _ = mg.validate_mission_graph(g5)
    assert not ok and any("Soft-lock trap" in e for e in errs), f"Failed to catch soft-lock trap: {errs}"
    caught += 1

    # 6. Parallel edge rejection
    g6 = _make_minimal_valid_graph()
    g6.edges.append(mg.MissionEdge("start", "hub", kind="open"))
    ok, errs, _ = mg.validate_mission_graph(g6)
    assert not ok and any("Parallel edge" in e for e in errs), f"Failed to catch parallel edge: {errs}"
    caught += 1

    # 7. Redundant lock/gate that does NOT gate goal progression (open bypass around lock)
    g7 = _make_minimal_valid_graph()
    g7.add_edge(mg.MissionEdge("wing", "merge", kind="open", bidirectional=True))
    ok, errs, _ = mg.validate_mission_graph(g7)
    assert not ok and any("Redundant lock/gate" in e for e in errs), f"Failed to catch redundant lock/gate: {errs}"
    caught += 1

    # 8. Lock requiring a key no node provides
    g8 = _make_minimal_valid_graph()
    g8.nodes["key_room"].provides = None
    ok, errs, _ = mg.validate_mission_graph(g8)
    assert not ok and any("no node provides" in e for e in errs), f"Failed to catch missing key provider: {errs}"
    caught += 1

    # 9. Dangling edge fails cleanly with errors (no KeyError crash)
    g9 = _make_minimal_valid_graph()
    g9.edges.append(mg.MissionEdge("hub", "ghost_room", kind="open"))
    ok, errs, _ = mg.validate_mission_graph(g9)
    assert not ok and any("Dangling edge" in e for e in errs), f"Failed to catch dangling edge cleanly: {errs}"
    caught += 1

    # 10. Fake CycleRecord whose nodes do not form a real edge loop
    g10 = _make_minimal_valid_graph()
    g10.cycles.append(mg.CycleRecord("C_FAKE", "lock_key", ["start", "key_room", "goal", "lock_room"], "k1"))
    ok, errs, _ = mg.validate_mission_graph(g10)
    assert not ok and any("not a real loop" in e for e in errs), f"Failed to catch fake cycle record: {errs}"
    caught += 1

    return caught


def test_determinism_and_500_seeds() -> dict:
    # Determinism check
    a = json.dumps(mg.generate_mission_graph(42).to_dict(), sort_keys=True)
    b = json.dumps(mg.generate_mission_graph(42).to_dict(), sort_keys=True)
    assert a == b, "Generator is non-deterministic for identical seed!"

    # Full 500-seed batch check
    batch = mg.evaluate_seed_batch(num_seeds=500, start_seed=1)
    assert batch["passed"] == 500 and batch["failed"] == 0, f"500-seed batch had failures: {batch['failed_samples']}"
    # Ensure all 3 cycle templates actually appear across the 500 seeds (anti-vacuous!)
    for kind in mg.CYCLE_KINDS:
        assert batch["cycle_kind_counts"].get(kind, 0) >= 50, f"Cycle template '{kind}' underrepresented: {batch['cycle_kind_counts']}"
    return batch


def test_render_zero_overlaps() -> None:
    with tempfile.TemporaryDirectory() as tmp:
        for s in (1, 2, 3, 7, 19):
            g = mg.generate_mission_graph(s)
            info = mg.render_mission_graph_png(g, Path(tmp) / f"seed_{s}.png")
            assert info["valid"], f"Rendered seed {s} invalid: {info['errors']}"
            assert not info["label_overlaps"], f"Rendered seed {s} had label overlaps: {info['label_overlaps']}"


def main() -> int:
    caught = test_planted_validator_failures()
    batch = test_determinism_and_500_seeds()
    test_render_zero_overlaps()
    print(
        f"[MISSION_GRAPH_TESTS] OK - {caught}/10 planted defects caught, "
        f"{batch['passed']}/{batch['total_seeds']} seeds valid, "
        f"cycle_kinds={batch['cycle_kind_counts']}, 5/5 renders zero label overlaps"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
