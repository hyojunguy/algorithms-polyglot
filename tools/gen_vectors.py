#!/usr/bin/env python3
"""Generate the shared test vectors every language is checked against.

The vectors are the only thing the six implementations have in common besides the
contract, so they carry the whole weight of "these are the same program". Two rules
follow from that:

  1. Every random case is SEEDED and the seed is in the filename. A vector you cannot
     regenerate byte-for-byte is not evidence; when a language disagrees six months
     from now you need the exact input back, not one from the same distribution.
  2. Random cases are the smaller half of the set. Most bugs live at the boundaries —
     empty input, one element, all-equal, already-sorted, reverse-sorted, disconnected
     graph, unreachable sink, negative cycle — and a uniform sampler almost never
     produces those. Each algorithm gets its degenerate cases written out by hand.

  python3 tools/gen_vectors.py [--algo ID] [--out vectors]
"""
from __future__ import annotations

import argparse
import json
import random
import zlib
from pathlib import Path
from typing import Any, Callable

REPO = Path(__file__).resolve().parents[1]
SPEC = json.loads((REPO / "spec" / "algorithms.json").read_text(encoding="utf-8"))
IDS = [a["id"] for a in SPEC["algorithms"]]


def write(out: Path, algo: str, name: str, payload: dict[str, Any]) -> None:
    d = out / algo
    d.mkdir(parents=True, exist_ok=True)
    case = {"case_id": f"{algo}/{name}", "algo": algo, "input": payload}
    (d / f"{name}.json").write_text(
        json.dumps(case, sort_keys=True, separators=(",", ":")) + "\n", encoding="utf-8")


def rand_graph(rng: random.Random, n: int, m: int, wmax: int = 100,
               wmin: int = 1) -> dict[str, Any]:
    edges = [[rng.randrange(n), rng.randrange(n), rng.randint(wmin, wmax)]
             for _ in range(m)]
    return {"n": n, "edges": edges}


def dag(rng: random.Random, n: int, m: int) -> dict[str, Any]:
    """Edges only ever point from a lower index to a higher one, so it cannot cycle."""
    edges = []
    for _ in range(m):
        u = rng.randrange(0, n - 1)
        v = rng.randrange(u + 1, n)
        edges.append([u, v, rng.randint(1, 100)])
    return {"n": n, "edges": edges}


# --- per-algorithm case sets ------------------------------------------------
# Each builder returns {name: input}. Names starting with "edge-" are the hand-written
# degenerate cases; "rand-" are seeded samples.

def sorting_cases(rng: random.Random) -> dict[str, Any]:
    return {
        "edge-empty": {"a": []},
        "edge-single": {"a": [42]},
        "edge-two-swapped": {"a": [2, 1]},
        "edge-all-equal": {"a": [7] * 64},
        "edge-sorted": {"a": list(range(128))},
        "edge-reverse": {"a": list(range(128, 0, -1))},
        "edge-negatives": {"a": [-5, 3, -5, 0, 12, -100, 3]},
        "edge-many-dups": {"a": [rng.randrange(3) for _ in range(256)]},
        "rand-small-s1": {"a": [rng.randrange(-1000, 1000) for _ in range(50)]},
        "rand-mid-s2": {"a": [rng.randrange(-10**6, 10**6) for _ in range(1000)]},
        "rand-organpipe-s3": {"a": list(range(200)) + list(range(200, 0, -1))},
    }


def graph_cases(rng: random.Random, directed: bool, source: bool = True) -> dict[str, Any]:
    base: dict[str, Any] = {
        "edge-single-vertex": {"graph": {"n": 1, "edges": []}},
        "edge-no-edges": {"graph": {"n": 8, "edges": []}},
        "edge-self-loop": {"graph": {"n": 4, "edges": [[0, 0, 1], [0, 1, 2], [1, 2, 3]]}},
        "edge-parallel": {"graph": {"n": 3, "edges": [[0, 1, 5], [0, 1, 2], [1, 2, 1]]}},
        "edge-disconnected": {"graph": {"n": 8, "edges": [[0, 1, 1], [2, 3, 1], [4, 5, 1]]}},
        "edge-path": {"graph": {"n": 16, "edges": [[i, i + 1, i + 1] for i in range(15)]}},
        "edge-star": {"graph": {"n": 12, "edges": [[0, i, 3] for i in range(1, 12)]}},
        "rand-sparse-s1": {"graph": rand_graph(rng, 200, 400)},
        "rand-dense-s2": {"graph": rand_graph(rng, 60, 900)},
        "rand-mid-s3": {"graph": rand_graph(rng, 1000, 3000)},
    }
    for v in base.values():
        v["directed"] = directed
        if source:
            v["source"] = 0
    return base


BUILDERS: dict[str, Callable[[random.Random], dict[str, Any]]] = {
    "mergesort": sorting_cases,
    "quicksort": sorting_cases,

    "karatsuba": lambda r: {
        "edge-zero": {"x": "0", "y": "0"},
        "edge-one-digit": {"x": "7", "y": "9"},
        "edge-uneven-len": {"x": "123456789", "y": "5"},
        "edge-nines": {"x": "9" * 32, "y": "9" * 32},
        "edge-power-of-ten": {"x": "1" + "0" * 40, "y": "1" + "0" * 40},
        **{f"rand-{d}d-s{i}": {"x": str(r.randrange(10**(d-1), 10**d)),
                               "y": str(r.randrange(10**(d-1), 10**d))}
           for i, d in enumerate((8, 32, 128, 512), 1)},
    },
    "fast-exponentiation": lambda r: {
        "edge-exp-zero": {"base": 12345, "exp": 0, "mod": 1000000007},
        "edge-base-zero": {"base": 0, "exp": 1000, "mod": 97},
        "edge-mod-two": {"base": 3, "exp": 999999, "mod": 2},
        "edge-large-mod": {"base": 2, "exp": 10**9, "mod": 2147483629},
        **{f"rand-s{i}": {"base": r.randrange(1, 10**9), "exp": r.randrange(1, 10**9),
                          "mod": r.choice([97, 1000000007, 2147483629])}
           for i in range(1, 5)},
    },

    "n-queens": lambda r: {f"n-{n}": {"n": n} for n in (1, 2, 3, 4, 5, 6, 8, 9)},
    "subset-sum-backtracking": lambda r: {
        "edge-empty": {"a": [], "target": 0},
        "edge-no-solution": {"a": [2, 4, 6], "target": 7},
        "edge-exact-single": {"a": [5, 10, 15], "target": 10},
        "edge-all-needed": {"a": [1, 2, 3], "target": 6},
        "edge-target-zero": {"a": [3, 5], "target": 0},
        "edge-dups": {"a": [3, 3, 3, 3], "target": 9},
        **{f"rand-s{i}": {"a": [r.randrange(1, 200) for _ in range(n)],
                          "target": r.randrange(50, 400)}
           for i, n in enumerate((10, 14, 18), 1)},
    },
    "text-segmentation": lambda r: {
        "edge-empty": {"text": "", "dict": ["a"]},
        "edge-single-word": {"text": "hello", "dict": ["hello", "he", "llo"]},
        "edge-ambiguous": {"text": "abcd", "dict": ["a", "ab", "bc", "cd", "abc", "d"]},
        "edge-impossible": {"text": "abcdef", "dict": ["ab", "cd"]},
        "edge-repeat": {"text": "aaaaaaaa", "dict": ["a", "aa", "aaa"]},
        "rand-s1": {"text": "".join(r.choice("abc") for _ in range(60)),
                    "dict": ["a", "b", "c", "ab", "bc", "ca", "abc", "bca"]},
    },

    "lis": lambda r: {
        "edge-empty": {"a": []},
        "edge-single": {"a": [1]},
        "edge-strictly-increasing": {"a": list(range(64))},
        "edge-strictly-decreasing": {"a": list(range(64, 0, -1))},
        "edge-all-equal": {"a": [5] * 32},
        "edge-plateau": {"a": [1, 2, 2, 3, 3, 4]},
        **{f"rand-s{i}": {"a": [r.randrange(-500, 500) for _ in range(n)]}
           for i, n in enumerate((40, 300, 2000), 1)},
    },
    "edit-distance": lambda r: _string_pairs(r),
    "lcs": lambda r: _string_pairs(r),
    "matrix-chain": lambda r: {
        "edge-two": {"dims": [10, 20, 30]},
        "edge-three": {"dims": [10, 20, 30, 40]},
        "edge-equal": {"dims": [10] * 8},
        "edge-spiky": {"dims": [1, 100, 1, 100, 1, 100, 1]},
        **{f"rand-s{i}": {"dims": [r.randrange(2, 200) for _ in range(n + 1)]}
           for i, n in enumerate((6, 15, 40), 1)},
    },
    "knapsack-01": lambda r: {
        "edge-empty": {"items": [], "capacity": 10},
        "edge-zero-capacity": {"items": [[1, 5], [2, 9]], "capacity": 0},
        "edge-none-fit": {"items": [[10, 5], [12, 9]], "capacity": 5},
        "edge-all-fit": {"items": [[1, 5], [2, 9], [3, 1]], "capacity": 100},
        "edge-tie-value": {"items": [[2, 3], [2, 3], [3, 3]], "capacity": 4},
        **{f"rand-s{i}": {"items": [[r.randrange(1, 50), r.randrange(1, 100)]
                                    for _ in range(n)], "capacity": cap}
           for i, (n, cap) in enumerate(((10, 50), (40, 200), (120, 600)), 1)},
    },
    "subset-sum-dp": lambda r: BUILDERS["subset-sum-backtracking"](r),

    "huffman": lambda r: {
        "edge-single-symbol": {"freq": [[65, 10]]},
        "edge-two-symbols": {"freq": [[65, 1], [66, 1]]},
        "edge-all-equal": {"freq": [[i, 4] for i in range(8)]},
        "edge-powers-of-two": {"freq": [[i, 2 ** i] for i in range(8)]},
        "edge-one-dominant": {"freq": [[0, 1000], [1, 1], [2, 1], [3, 1]]},
        **{f"rand-s{i}": {"freq": [[c, r.randrange(1, 10000)] for c in range(n)]}
           for i, n in enumerate((16, 64, 256), 1)},
    },
    "interval-scheduling": lambda r: {
        "edge-empty": {"intervals": []},
        "edge-single": {"intervals": [[0, 5]]},
        "edge-all-overlap": {"intervals": [[0, 10], [1, 9], [2, 8]]},
        "edge-disjoint": {"intervals": [[0, 1], [2, 3], [4, 5]]},
        "edge-same-end": {"intervals": [[0, 5], [1, 5], [2, 5]]},
        "edge-nested": {"intervals": [[0, 100], [10, 20], [30, 40]]},
        **{f"rand-s{i}": {"intervals": sorted(
            [[s, s + r.randrange(1, 50)] for s in
             (r.randrange(0, 1000) for _ in range(n))])}
           for i, n in enumerate((20, 200, 2000), 1)},
    },
    "fractional-knapsack": lambda r: {
        "edge-empty": {"items": [], "capacity": 10},
        "edge-zero-capacity": {"items": [[5, 10]], "capacity": 0},
        "edge-exact": {"items": [[5, 10], [5, 20]], "capacity": 10},
        "edge-fractional": {"items": [[10, 60], [20, 100], [30, 120]], "capacity": 50},
        "edge-equal-ratio": {"items": [[2, 4], [4, 8], [6, 12]], "capacity": 7},
        **{f"rand-s{i}": {"items": [[r.randrange(1, 60), r.randrange(1, 200)]
                                    for _ in range(n)], "capacity": cap}
           for i, (n, cap) in enumerate(((10, 40), (100, 300), (1000, 2000)), 1)},
    },

    "bfs": lambda r: graph_cases(r, directed=False),
    "dfs": lambda r: graph_cases(r, directed=False),
    "topological-sort": lambda r: {
        "edge-single": {"graph": {"n": 1, "edges": []}, "directed": True},
        "edge-no-edges": {"graph": {"n": 6, "edges": []}, "directed": True},
        "edge-chain": {"graph": {"n": 8, "edges": [[i, i + 1, 1] for i in range(7)]},
                       "directed": True},
        "edge-cycle": {"graph": {"n": 3, "edges": [[0, 1, 1], [1, 2, 1], [2, 0, 1]]},
                       "directed": True},
        "edge-self-loop": {"graph": {"n": 3, "edges": [[1, 1, 1]]}, "directed": True},
        "edge-diamond": {"graph": {"n": 4, "edges": [[0, 1, 1], [0, 2, 1], [1, 3, 1],
                                                     [2, 3, 1]]}, "directed": True},
        **{f"rand-dag-s{i}": {"graph": dag(r, n, m), "directed": True}
           for i, (n, m) in enumerate(((50, 120), (300, 900), (1000, 4000)), 1)},
    },
    "scc-tarjan": lambda r: {
        **{k: v for k, v in graph_cases(r, directed=True, source=False).items()},
        "edge-one-big-scc": {"graph": {"n": 5, "edges": [[i, (i + 1) % 5, 1]
                                                        for i in range(5)]},
                             "directed": True},
        "edge-two-sccs": {"graph": {"n": 6, "edges": [[0, 1, 1], [1, 2, 1], [2, 0, 1],
                                                      [3, 4, 1], [4, 5, 1], [5, 3, 1],
                                                      [2, 3, 1]]}, "directed": True},
    },

    "dijkstra": lambda r: graph_cases(r, directed=False),
    "bellman-ford": lambda r: {
        "edge-single": {"graph": {"n": 1, "edges": []}, "directed": True, "source": 0},
        "edge-unreachable": {"graph": {"n": 4, "edges": [[0, 1, 3]]},
                             "directed": True, "source": 0},
        "edge-negative-edge": {"graph": {"n": 4, "edges": [[0, 1, 5], [1, 2, -3],
                                                          [2, 3, 2]]},
                               "directed": True, "source": 0},
        "edge-negative-cycle": {"graph": {"n": 3, "edges": [[0, 1, 1], [1, 2, -1],
                                                           [2, 0, -1]]},
                                "directed": True, "source": 0},
        "edge-neg-cycle-unreachable": {
            "graph": {"n": 5, "edges": [[0, 1, 1], [2, 3, -1], [3, 4, -1], [4, 2, -1]]},
            "directed": True, "source": 0},
        **{f"rand-s{i}": {"graph": rand_graph(r, n, m, wmax=50, wmin=-5),
                          "directed": True, "source": 0}
           for i, (n, m) in enumerate(((30, 80), (100, 300)), 1)},
    },
    "floyd-warshall": lambda r: {
        "edge-single": {"graph": {"n": 1, "edges": []}, "directed": True},
        "edge-no-edges": {"graph": {"n": 5, "edges": []}, "directed": True},
        "edge-negative": {"graph": {"n": 4, "edges": [[0, 1, 5], [1, 2, -3], [2, 3, 2]]},
                          "directed": True},
        "edge-negative-cycle": {"graph": {"n": 3, "edges": [[0, 1, 1], [1, 2, -1],
                                                           [2, 0, -1]]}, "directed": True},
        **{f"rand-s{i}": {"graph": rand_graph(r, n, n * 3, wmax=40, wmin=1),
                          "directed": True}
           for i, n in enumerate((10, 40, 120), 1)},
    },

    "kruskal": lambda r: {k: {"graph": v["graph"]}
                          for k, v in graph_cases(r, directed=False, source=False).items()},
    "prim": lambda r: {k: {"graph": v["graph"]}
                       for k, v in graph_cases(r, directed=False, source=False).items()},

    "edmonds-karp": lambda r: {
        "edge-direct": {"graph": {"n": 2, "edges": [[0, 1, 7]]}, "source": 0, "sink": 1},
        "edge-no-path": {"graph": {"n": 3, "edges": [[0, 1, 5]]}, "source": 0, "sink": 2},
        "edge-zero-capacity": {"graph": {"n": 2, "edges": [[0, 1, 0]]},
                               "source": 0, "sink": 1},
        "edge-parallel": {"graph": {"n": 2, "edges": [[0, 1, 3], [0, 1, 4]]},
                          "source": 0, "sink": 1},
        "edge-diamond": {"graph": {"n": 4, "edges": [[0, 1, 3], [0, 2, 2], [1, 3, 2],
                                                     [2, 3, 3], [1, 2, 1]]},
                         "source": 0, "sink": 3},
        "edge-bottleneck": {"graph": {"n": 4, "edges": [[0, 1, 100], [1, 2, 1],
                                                        [2, 3, 100]]},
                            "source": 0, "sink": 3},
        **{f"rand-s{i}": {"graph": rand_graph(r, n, m, wmax=20), "source": 0,
                          "sink": n - 1}
           for i, (n, m) in enumerate(((12, 40), (40, 200), (100, 600)), 1)},
    },
}


def _string_pairs(r: random.Random) -> dict[str, Any]:
    def s(n: int, alpha: str = "abcdefg") -> str:
        return "".join(r.choice(alpha) for _ in range(n))
    return {
        "edge-both-empty": {"s": "", "t": ""},
        "edge-one-empty": {"s": "", "t": "abcdef"},
        "edge-identical": {"s": "kitten", "t": "kitten"},
        "edge-classic": {"s": "kitten", "t": "sitting"},
        "edge-no-common": {"s": "aaaa", "t": "bbbb"},
        "edge-prefix": {"s": "abc", "t": "abcdef"},
        **{f"rand-s{i}": {"s": s(n), "t": s(n)} for i, n in enumerate((20, 120, 600), 1)},
    }


# spec/SCHEMAS.md requires these pairs' outputs to agree on the SAME input
# (subset-sum-backtracking/-dp: identical tie-break; kruskal/prim: identical
# {total_weight, components}). A per-algorithm-name seed silently breaks that: the two
# builders run the identical code path but consume two different random streams, so
# every "rand-*" case ends up describing two different problems that only *look* shared
# because they share a filename. Seed the dependent side from its sibling's name so both
# directories are generated from one random stream and are byte-identical (input only —
# `case_id`/`algo` still differ, as they must).
SHARED_SEED: dict[str, str] = {
    "subset-sum-dp": "subset-sum-backtracking",
    "prim": "kruskal",
}


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--algo", help="only this id (default: all)")
    ap.add_argument("--out", default=str(REPO / "vectors"))
    args = ap.parse_args()

    out = Path(args.out)
    targets = [args.algo] if args.algo else IDS
    missing = [t for t in targets if t not in BUILDERS]
    if missing:
        print(f"no builder for: {missing}")
        return 1

    total = 0
    for algo in targets:
        # One seed per algorithm (or per shared-vector group), derived from a name, so
        # adding an algorithm never perturbs another one's vectors. crc32 and not
        # hash(): CPython randomizes str.__hash__ per process unless PYTHONHASHSEED is
        # pinned, which would make "seeded" a lie — the same command would emit
        # different vectors tomorrow.
        #
        # SHARED_SEED is the exception, and finding out why cost a false bug report.
        # Pairs that SCHEMAS.md requires to agree must be fed the SAME input; seeding
        # each by its own name produced kruskal/rand-mid-s3 and prim/rand-mid-s3 with
        # identical filenames over *different graphs*, and the invariant gate then
        # correctly reported a mismatch that no implementation had caused. Same-named
        # vector, same bytes — verify with a diff of the two `input` objects, not by
        # trusting the filenames.
        seed_source = SHARED_SEED.get(algo, algo)
        rng = random.Random(zlib.crc32(seed_source.encode()))
        cases = BUILDERS[algo](rng)
        for name, payload in cases.items():
            write(out, algo, name, payload)
        total += len(cases)
        print(f"{algo:26s} {len(cases):3d} cases")
    print(f"\n{total} vectors across {len(targets)} algorithms -> {out}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
