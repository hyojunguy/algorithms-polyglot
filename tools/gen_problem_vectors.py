#!/usr/bin/env python3
"""Generate the shared vectors for the eight re-authored problems.

Same contract as tools/gen_vectors.py — seeded, regenerable, degenerate cases written
by hand — but with one extra obligation. Every problem in spec/PROBLEMS.md was built
around a specific twist, and a vector set that does not exercise that twist lets a
textbook-but-wrong implementation pass. So each problem gets at least one case named
`trap-*` whose only job is to fail the version that ignored the twist:

  p-signal-decay/trap-exact-double   equality in `>= 2x` (off-by-one on the threshold)
  p-signal-decay/trap-all-zero       counts overflow 32 bits, and 0 pairs with 0
  p-kiln-schedule/trap-zero-cooldown reduces to plain interval scheduling
  p-kiln-schedule/trap-tie           several optimal answers; pins the tie-break
  p-transfer-fare/trap-cheap-loses   cheapest arrival at the middle node loses overall
  p-typeset-lines/trap-last-free     answer differs if the last line is charged
  p-warehouse-pack/trap-same-category  the reverse-weight loop alone does not stop this
  p-ribbon-cut/trap-huge-count       piece count overflows 32 bits at length 1
  p-tower-shadow/trap-all-equal      `<` vs `<=`; the whole problem in one case
  p-ledger-merge/trap-deep-chain     50k-long chain; recursive find blows the stack
  p-ledger-merge/trap-group-order    output order is NOT input order

  python3 tools/gen_problem_vectors.py [--problem ID] [--out vectors]
"""
from __future__ import annotations

import argparse
import json
import random
import zlib
from pathlib import Path
from typing import Any, Callable

REPO = Path(__file__).resolve().parents[1]
IDS = ["p-signal-decay", "p-kiln-schedule", "p-transfer-fare", "p-typeset-lines",
       "p-warehouse-pack", "p-ribbon-cut", "p-tower-shadow", "p-ledger-merge"]


def write(out: Path, algo: str, name: str, payload: dict[str, Any]) -> None:
    d = out / algo
    d.mkdir(parents=True, exist_ok=True)
    case = {"case_id": f"{algo}/{name}", "algo": algo, "input": payload}
    (d / f"{name}.json").write_text(
        json.dumps(case, sort_keys=True, separators=(",", ":")) + "\n", encoding="utf-8")


def b_signal_decay(rng: random.Random) -> dict[str, dict]:
    return {
        "edge-single": {"strength": [7]},
        "edge-two-no-pair": {"strength": [1, 5]},
        "edge-all-equal": {"strength": [4] * 12},
        # 8>=2*4 and 4>=2*2 and 8>=2*2: equality must count, so > instead of >= loses.
        "trap-exact-double": {"strength": [8, 4, 2]},
        # Every pair qualifies (x >= 0), so the answer is C(n,2). The first version used
        # n=60000, which is 1.8e9 — UNDER INT32_MAX (2.147e9). A 32-bit implementation
        # produced the identical correct answer, so the trap named for overflow did not
        # test overflow. n=200000 gives ~2.0e10, an order of magnitude past it.
        "trap-all-zero": {"strength": [0] * 200000},
        "edge-increasing": {"strength": list(range(1, 200))},
        "edge-decreasing": {"strength": list(range(200, 0, -1))},
        "rand-small-s1": {"strength": [rng.randrange(0, 50) for _ in range(60)]},
        "rand-mid-s2": {"strength": [rng.randrange(0, 10**6) for _ in range(3000)]},
        "rand-skew-s3": {"strength": [rng.choice([0, 1, 2, 10**9])
                                      for _ in range(2000)]},
    }


def b_kiln_schedule(rng: random.Random) -> dict[str, dict]:
    def jobs(n: int, span: int) -> list[list[int]]:
        out = []
        for _ in range(n):
            s = rng.randrange(0, span)
            out.append([s, s + rng.randrange(1, span // 8 + 2)])
        return out
    return {
        "edge-single": {"jobs": [[0, 5]], "cooldown": 3},
        "trap-zero-cooldown": {"jobs": [[0, 3], [3, 5], [4, 7], [8, 10]], "cooldown": 0},
        "edge-example": {"jobs": [[0, 3], [4, 7], [3, 5], [8, 10]], "cooldown": 2},
        # Same END, different STARTS. Four fully-identical jobs (the first version)
        # cannot separate "sort by end only" from "sort by (end, start, index)" — with
        # every field equal, both orders are the same order, and a mutant sorting on
        # end alone produced identical output. Differing starts make the second key
        # actually decide something.
        "trap-tie": {"jobs": [[3, 9], [0, 9], [7, 9], [1, 9]], "cooldown": 1},
        # Cooldown larger than the whole timeline: exactly one job fits.
        "edge-huge-cooldown": {"jobs": [[0, 1], [2, 3], [4, 5]], "cooldown": 10**9},
        "edge-nested": {"jobs": [[0, 100], [10, 20], [30, 40], [50, 60]], "cooldown": 1},
        "edge-same-end": {"jobs": [[0, 9], [3, 9], [7, 9], [1, 9]], "cooldown": 0},
        # end + cooldown must actually exceed 2^31. The first version used 1e9 + 1e9 =
        # 2.0e9, which is BELOW INT32_MAX (2.147e9) — a 32-bit implementation passed it
        # unchanged. At 1e12 the sum is 2e12, three orders past. problem.md carried the
        # same wrong arithmetic and has been corrected along with the bound.
        "trap-overflow": {"jobs": [[0, 10**12], [2 * 10**12, 2 * 10**12 + 5]],
                          "cooldown": 10**12},
        "rand-small-s1": {"jobs": jobs(40, 100), "cooldown": 3},
        "rand-mid-s2": {"jobs": jobs(4000, 20000), "cooldown": 7},
    }


def b_transfer_fare(rng: random.Random) -> dict[str, dict]:
    def net(n: int, m: int, lines: int) -> list[list[int]]:
        e = [[i, i + 1, rng.randrange(1, lines + 1), rng.randrange(1, 50)]
             for i in range(n - 1)]
        for _ in range(m - (n - 1)):
            u = rng.randrange(n)
            v = rng.randrange(n)
            if u != v:
                e.append([u, v, rng.randrange(1, lines + 1), rng.randrange(1, 50)])
        return e
    return {
        "edge-same-node": {"n": 3, "edges": [[0, 1, 1, 5]], "transfer": 2,
                           "source": 1, "target": 1},
        "edge-unreachable": {"n": 4, "edges": [[0, 1, 1, 5]], "transfer": 2,
                             "source": 0, "target": 3},
        # The worked example: arriving at node 1 for 1 costs 16 overall; arriving
        # for 5 costs 10. Plain per-node Dijkstra reports 16.
        "trap-cheap-loses": {"n": 3, "edges": [[0, 1, 100, 5], [0, 1, 200, 1],
                                               [1, 2, 100, 5]],
                             "transfer": 10, "source": 0, "target": 2},
        "edge-zero-transfer": {"n": 3, "edges": [[0, 1, 100, 5], [0, 1, 200, 1],
                                                 [1, 2, 100, 5]],
                               "transfer": 0, "source": 0, "target": 2},
        # One line end to end: transfer must never be charged.
        "edge-single-line": {"n": 5, "edges": [[i, i + 1, 7, 2] for i in range(4)],
                             "transfer": 1000, "source": 0, "target": 4},
        # Alternating lines: transfer charged on every hop but the first.
        "edge-alternating": {"n": 5, "edges": [[i, i + 1, 1 + i % 2, 1]
                                               for i in range(4)],
                             "transfer": 4, "source": 0, "target": 4},
        "rand-small-s1": {"n": 40, "edges": net(40, 90, 4), "transfer": 6,
                          "source": 0, "target": 39},
        "rand-mid-s2": {"n": 2000, "edges": net(2000, 6000, 12), "transfer": 15,
                        "source": 0, "target": 1999},
        "rand-many-lines-s3": {"n": 800, "edges": net(800, 3000, 200), "transfer": 30,
                               "source": 0, "target": 799},
    }


def b_typeset_lines(rng: random.Random) -> dict[str, dict]:
    return {
        "edge-empty": {"widths": [], "line_width": 10},
        "edge-single": {"widths": [4], "line_width": 10},
        "edge-all-one-line": {"widths": [2, 2, 2], "line_width": 10},
        "edge-example": {"widths": [3, 2, 2, 5], "line_width": 6},
        # Every word exactly fills a line: one word per line, all slack 0.
        "edge-exact-fit": {"widths": [6, 6, 6], "line_width": 6},
        # Charging the last line changes which split wins, not just the total.
        "trap-last-free": {"widths": [4, 4, 1], "line_width": 9},
        "edge-wide-slack": {"widths": [1, 1, 1], "line_width": 10000},
        "rand-small-s1": {"widths": [rng.randrange(1, 9) for _ in range(30)],
                          "line_width": 20},
        "rand-mid-s2": {"widths": [rng.randrange(1, 15) for _ in range(1200)],
                        "line_width": 60},
        "rand-narrow-s3": {"widths": [rng.randrange(1, 5) for _ in range(400)],
                           "line_width": 5},
    }


def b_warehouse_pack(rng: random.Random) -> dict[str, dict]:
    def items(n: int, cats: int) -> list[list[int]]:
        return [[rng.randrange(1, 30), rng.randrange(0, 200), rng.randrange(0, cats)]
                for _ in range(n)]
    return {
        "edge-single": {"items": [[3, 7, 0]], "capacity": 5},
        "edge-too-heavy": {"items": [[9, 100, 0], [8, 90, 1]], "capacity": 5},
        "edge-example": {"items": [[3, 4, 0], [4, 5, 0], [5, 6, 1], [2, 3, 1]],
                         "capacity": 10},
        # All one category: the answer is a single item however much room is left.
        # An implementation that only guards against re-picking the SAME item takes two.
        "trap-same-category": {"items": [[1, 5, 0], [1, 5, 0], [1, 5, 0]],
                               "capacity": 10},
        "edge-all-distinct-cat": {"items": [[2, 3, 0], [2, 3, 1], [2, 3, 2]],
                                  "capacity": 4},
        # Two equal-value packings; only the tie-break separates them.
        "trap-tie": {"items": [[2, 5, 0], [2, 5, 1], [2, 5, 2], [2, 5, 3]],
                     "capacity": 4},
        "edge-sparse-cat-ids": {"items": [[1, 4, 900], [2, 9, 5], [1, 4, 900]],
                                "capacity": 3},
        "edge-zero-value": {"items": [[1, 0, 0], [2, 0, 1]], "capacity": 5},
        # A free item sitting at an index BEFORE the one that carries the value.
        # Optimal sets are [3], [1,3] and [3,4] — all value 5 — so the answer is
        # [1,3]. An implementation that decides each category once, preferring to
        # skip it, commits to [3] and never revisits index 1. Found by an
        # implementer's own fuzzer, not by this suite: every shipped vector put its
        # free items after the valuable one, so nothing exercised the direction.
        "trap-free-item-earlier": {
            "items": [[6, 1, 0], [2, 0, 0], [5, 0, 0], [1, 5, 2], [2, 0, 0]],
            "capacity": 5},
        "rand-small-s1": {"items": items(25, 5), "capacity": 60},
        "rand-mid-s2": {"items": items(600, 40), "capacity": 2000},
    }


def b_ribbon_cut(rng: random.Random) -> dict[str, dict]:
    return {
        "edge-single-ribbon": {"ribbons": [10], "pieces": 3},
        "edge-example": {"ribbons": [8, 5, 3], "pieces": 4},
        "edge-impossible": {"ribbons": [2, 2], "pieces": 100},
        "edge-one-piece": {"ribbons": [7, 3], "pieces": 1},
        "edge-all-ones": {"ribbons": [1] * 50, "pieces": 50},
        "edge-exact": {"ribbons": [6, 6], "pieces": 4},
        # The count has to overflow at the length the SEARCH ACTUALLY CONVERGES ON, not
        # merely somewhere in the range. The first version asked for 3 pieces, so the
        # decisive comparisons happened at huge lengths with tiny counts; a 32-bit
        # implementation corrupted an early probe and still returned the right answer.
        # 100k ribbons of 1e9 is 1e14 of total length, so demanding 5e10 pieces puts the
        # answer near length 2000, where the count is ~5e10 — the comparison that
        # decides the answer is itself past 2^31.
        "trap-huge-count": {"ribbons": [10**9] * 100000, "pieces": 5 * 10**10},
        "rand-small-s1": {"ribbons": [rng.randrange(1, 100) for _ in range(20)],
                          "pieces": 25},
        "rand-mid-s2": {"ribbons": [rng.randrange(1, 10**6) for _ in range(5000)],
                        "pieces": 9999},
        "rand-wide-s3": {"ribbons": [rng.randrange(1, 10**9) for _ in range(1000)],
                         "pieces": 1234},
    }


def b_tower_shadow(rng: random.Random) -> dict[str, dict]:
    return {
        "edge-single": {"heights": [5]},
        "edge-example": {"heights": [2, 1, 2, 4, 3]},
        # The entire problem in one case: `<=` answers [1,1,0], `<` answers [0,0,0].
        "trap-all-equal": {"heights": [2, 2, 2]},
        "edge-increasing": {"heights": [1, 2, 3, 4, 5]},
        "edge-decreasing": {"heights": [5, 4, 3, 2, 1]},
        "edge-zeros": {"heights": [0, 0, 1, 0]},
        "edge-plateau-then-rise": {"heights": [3, 3, 3, 4]},
        "rand-small-s1": {"heights": [rng.randrange(0, 10) for _ in range(50)]},
        "rand-mid-s2": {"heights": [rng.randrange(0, 10**9) for _ in range(5000)]},
        "rand-few-values-s3": {"heights": [rng.randrange(0, 3) for _ in range(3000)]},
    }


def b_ledger_merge(rng: random.Random) -> dict[str, dict]:
    def names(n: int) -> list[str]:
        return [f"a{i:06d}" for i in range(n)]
    chain_n = 50000
    return {
        "edge-single": {"aliases": ["solo"], "links": []},
        "edge-no-links": {"aliases": ["kim", "lee", "park"], "links": []},
        "edge-example": {"aliases": ["kim", "lee", "park", "choi"],
                         "links": [[0, 2], [1, 3]]},
        # Group order is by each group's smallest alias, not by input position.
        "trap-group-order": {"aliases": ["zed", "alpha", "yak", "beta"],
                             "links": [[0, 2], [1, 3]]},
        "edge-all-linked": {"aliases": ["d", "c", "b", "a"],
                            "links": [[0, 1], [1, 2], [2, 3]]},
        "edge-self-link": {"aliases": ["x", "y"], "links": [[0, 0], [1, 1]]},
        "edge-duplicate-links": {"aliases": ["p", "q", "r"],
                                 "links": [[0, 1], [0, 1], [1, 0]]},
        # A 50k-deep chain. Recursive path compression overflows the stack here;
        # a plain iterative find with union-by-rank does not.
        "trap-deep-chain": {"aliases": names(chain_n),
                            "links": [[i, i + 1] for i in range(chain_n - 1)]},
        "rand-small-s1": {"aliases": names(60),
                          "links": [[rng.randrange(60), rng.randrange(60)]
                                    for _ in range(40)]},
        "rand-mid-s2": {"aliases": names(5000),
                        "links": [[rng.randrange(5000), rng.randrange(5000)]
                                  for _ in range(4000)]},
    }


BUILDERS: dict[str, Callable[[random.Random], dict[str, dict]]] = {
    "p-signal-decay": b_signal_decay,
    "p-kiln-schedule": b_kiln_schedule,
    "p-transfer-fare": b_transfer_fare,
    "p-typeset-lines": b_typeset_lines,
    "p-warehouse-pack": b_warehouse_pack,
    "p-ribbon-cut": b_ribbon_cut,
    "p-tower-shadow": b_tower_shadow,
    "p-ledger-merge": b_ledger_merge,
}


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--problem")
    ap.add_argument("--out", default=str(REPO / "vectors"))
    args = ap.parse_args()

    out = Path(args.out)
    targets = [args.problem] if args.problem else IDS
    if bad := [t for t in targets if t not in BUILDERS]:
        print(f"no builder for: {bad}")
        return 1

    total = 0
    for algo in targets:
        # crc32 of the id, matching gen_vectors.py: hash() is randomized per process
        # unless PYTHONHASHSEED is pinned, which would make "seeded" untrue.
        rng = random.Random(zlib.crc32(algo.encode()))
        cases = BUILDERS[algo](rng)
        for name, payload in cases.items():
            write(out, algo, name, payload)
        total += len(cases)
        traps = sum(1 for n in cases if n.startswith("trap-"))
        print(f"{algo:20s} {len(cases):3d} cases ({traps} trap)")
    print(f"\n{total} vectors across {len(targets)} problems -> {out}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
