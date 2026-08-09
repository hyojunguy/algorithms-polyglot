#!/usr/bin/env python3
"""Generate the benchmark inputs — the size ladder each algorithm is timed on.

Separate from `gen_vectors.py` on purpose. Vectors exist to catch wrong answers, so
they are small, hand-picked and full of degenerate shapes. Benchmark inputs exist to
expose the constant factor, so they are large, uniform, and shaped to keep the
algorithm on its stated complexity path. Mixing the two would give a benchmark
dominated by empty-graph cases and a correctness suite too slow to run.

Two rules the numbers depend on:

  1. **Every language gets the identical bytes.** The input is generated once, on
     disk, and all six runners read the same file. Generating "an array of a million
     random ints" per language would compare six different arrays.
  2. **The ladder stays on the algorithm's own curve.** Sizes come from `bench_n` in
     spec/algorithms.json, and the shape is chosen so the work is real: dense enough
     graphs that Dijkstra's heap actually churns, quicksort inputs that don't
     accidentally hit the sorted best case, DP dimensions that fill the whole table.

  python3 tools/gen_bench_inputs.py [--algo ID ...]
"""
from __future__ import annotations

import argparse
import json
import random
import zlib
from pathlib import Path
from typing import Any

REPO = Path(__file__).resolve().parents[1]
SPEC = json.loads((REPO / "spec" / "algorithms.json").read_text(encoding="utf-8"))
OUT = REPO / "bench" / "inputs"
BENCH_N = {a["id"]: a["bench_n"] for a in SPEC["algorithms"]}


def graph(rng: random.Random, n: int, m: int, wmax: int = 1000,
          wmin: int = 1, dag: bool = False) -> dict[str, Any]:
    """Connected-ish by construction: a spanning path first, then random extra edges.
    A purely random sparse graph is mostly isolated vertices, and an algorithm that
    terminates early on an unreachable component is not being measured."""
    edges = [[i, i + 1, rng.randint(wmin, wmax)] for i in range(n - 1)]
    for _ in range(max(0, m - (n - 1))):
        u = rng.randrange(n - 1)
        v = rng.randrange(u + 1, n) if dag else rng.randrange(n)
        edges.append([u, v, rng.randint(wmin, wmax)])
    return {"n": n, "edges": edges}


def build(algo: str, n: int, rng: random.Random) -> dict[str, Any] | None:
    if algo in ("mergesort", "quicksort"):
        # Uniform random, not shuffled-sorted: quicksort's median-of-3 turns an
        # almost-sorted array into its best case and the ladder would flatten.
        return {"a": [rng.randrange(-2**31, 2**31) for _ in range(n)]}
    if algo == "karatsuba":
        d = str(rng.randrange(10 ** (n - 1), 10 ** n))
        e = str(rng.randrange(10 ** (n - 1), 10 ** n))
        return {"x": d, "y": e}
    if algo == "fast-exponentiation":
        return {"base": rng.randrange(2, 10**9), "exp": n, "mod": 2147483629}
    if algo == "n-queens":
        return {"n": n}
    if algo == "subset-sum-backtracking":
        # Wide, near-distinct values: few subsets collide, so pruning rarely gets a lucky
        # early hit and the search actually has to explore. Cost here is exponential in n
        # (ladder tops out at 24), and the magnitude of the values does not enter it.
        a = [rng.randrange(1, 10**6) for _ in range(n)]
        return {"a": a, "target": sum(a) // 2}
    if algo == "subset-sum-dp":
        # Deliberately NOT the same input as backtracking above, even though the two
        # solve the same problem. The DP is pseudo-polynomial — its cost is n * target,
        # not f(n) — so wide values made target grow WITH n and the ladder went quadratic
        # in the wrong variable: n=4000 with 10^6-scale values is 4e12 table cells, hours
        # even in C. Bounding the values pins target near 20n, which puts the cell count
        # at ~20n^2, matching knapsack-01's shape and making the two directly comparable.
        a = [rng.randrange(1, 40) for _ in range(n)]
        return {"a": a, "target": sum(a) // 2}
    if algo == "text-segmentation":
        words = ["".join(rng.choice("abcd") for _ in range(rng.randint(2, 5)))
                 for _ in range(40)]
        text = "".join(rng.choice(words) for _ in range(max(1, n // 3)))[:n]
        return {"text": text, "dict": sorted(set(words))}
    if algo == "lis":
        return {"a": [rng.randrange(-10**9, 10**9) for _ in range(n)]}
    if algo in ("edit-distance", "lcs"):
        def s(k: int) -> str:
            return "".join(rng.choice("abcdefghij") for _ in range(k))
        return {"s": s(n), "t": s(n)}
    if algo == "matrix-chain":
        return {"dims": [rng.randrange(2, 500) for _ in range(n + 1)]}
    if algo == "knapsack-01":
        return {"items": [[rng.randrange(1, 100), rng.randrange(1, 1000)]
                          for _ in range(n)], "capacity": n * 20}
    if algo == "huffman":
        # Skewed, not uniform: a uniform frequency table produces a balanced tree and
        # hides the heap behaviour that Huffman is actually about.
        return {"freq": [[i, rng.randint(1, 10**6)] for i in range(n)]}
    if algo == "interval-scheduling":
        return {"intervals": sorted([[s, s + rng.randrange(1, 1000)]
                                     for s in (rng.randrange(0, n * 10)
                                               for _ in range(n))])}
    if algo == "fractional-knapsack":
        return {"items": [[rng.randrange(1, 100), rng.randrange(1, 1000)]
                          for _ in range(n)], "capacity": n * 20}
    if algo in ("bfs", "dfs", "dijkstra"):
        return {"graph": graph(rng, n, n * 4), "source": 0, "directed": False}
    if algo == "topological-sort":
        return {"graph": graph(rng, n, n * 4, dag=True), "directed": True}
    if algo == "scc-tarjan":
        return {"graph": graph(rng, n, n * 4), "directed": True}
    if algo == "bellman-ford":
        return {"graph": graph(rng, n, n * 4, wmin=-3, wmax=200),
                "source": 0, "directed": True}
    if algo == "floyd-warshall":
        # Denser than the others (n^2/4 edges): at n<=400 an O(V^3) triple loop is the
        # cost regardless, but a dense graph keeps the relaxation branch taken often
        # enough that branch prediction is being measured rather than sidestepped.
        return {"graph": graph(rng, n, n * n // 4), "directed": True}
    if algo in ("kruskal", "prim"):
        return {"graph": graph(rng, n, n * 4)}
    if algo == "edmonds-karp":
        return {"graph": graph(rng, n, n * 6, wmax=100),
                "source": 0, "sink": n - 1}
    return None


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--algo", nargs="*")
    args = ap.parse_args()
    ids = args.algo or list(BENCH_N)

    total = 0
    for algo in ids:
        # Seeded per (algo, n) so regenerating one size never disturbs the others,
        # and so a result file can always be traced back to a reproducible input.
        d = OUT / algo
        d.mkdir(parents=True, exist_ok=True)
        made = []
        for n in BENCH_N[algo]:
            rng = random.Random(zlib.crc32(f"{algo}:{n}".encode()))
            payload = build(algo, n, rng)
            if payload is None:
                print(f"{algo}: no builder, skipped")
                break
            case = {"case_id": f"{algo}/n{n}", "algo": algo, "input": payload}
            (d / f"n{n:09d}.json").write_text(
                json.dumps(case, separators=(",", ":")) + "\n", encoding="utf-8")
            made.append(n)
        if made:
            sizes = ",".join(str(x) for x in made)
            mb = sum(f.stat().st_size for f in d.glob("*.json")) / 2**20
            print(f"{algo:26s} n={sizes:35s} {mb:6.1f} MiB")
            total += len(made)
    print(f"\n{total} benchmark inputs -> {OUT.relative_to(REPO)}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
