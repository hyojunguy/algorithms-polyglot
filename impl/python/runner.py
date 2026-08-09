#!/usr/bin/env python3
"""Python runner — the project's reference implementation.

    python3 runner.py --algo <id> --input <path.json> [--repeat N] [--warmup N]

Prints exactly one line of JSON to stdout (spec/CONTRACT.md §3/§4) and nothing else;
everything else goes to stderr. Exit codes follow CONTRACT.md §5.
"""

from __future__ import annotations

import argparse
import json
import sys
from pathlib import Path
from time import perf_counter_ns
from typing import Any, Callable

from algos import (
    arithmetic,
    backtracking,
    dp,
    flow,
    graph,
    greedy,
    mst,
    problems,
    shortest_path,
    sorting,
)
from algos.errors import InputSchemaError

AlgoFn = Callable[[dict[str, Any]], dict[str, Any]]

REGISTRY: dict[str, AlgoFn] = {
    "mergesort": sorting.mergesort,
    "quicksort": sorting.quicksort,
    "karatsuba": arithmetic.karatsuba,
    "fast-exponentiation": arithmetic.fast_exponentiation,
    "n-queens": backtracking.n_queens,
    "subset-sum-backtracking": backtracking.subset_sum_backtracking,
    "text-segmentation": backtracking.text_segmentation,
    "lis": dp.lis,
    "edit-distance": dp.edit_distance,
    "lcs": dp.lcs,
    "matrix-chain": dp.matrix_chain,
    "knapsack-01": dp.knapsack_01,
    "subset-sum-dp": dp.subset_sum_dp,
    "huffman": greedy.huffman,
    "interval-scheduling": greedy.interval_scheduling,
    "fractional-knapsack": greedy.fractional_knapsack,
    "bfs": graph.bfs,
    "dfs": graph.dfs,
    "topological-sort": graph.topological_sort,
    "scc-tarjan": graph.scc_tarjan,
    "dijkstra": shortest_path.dijkstra,
    "bellman-ford": shortest_path.bellman_ford,
    "floyd-warshall": shortest_path.floyd_warshall,
    "kruskal": mst.kruskal,
    "prim": mst.prim,
    "edmonds-karp": flow.edmonds_karp,
    "p-signal-decay": problems.p_signal_decay,
    "p-kiln-schedule": problems.p_kiln_schedule,
    "p-transfer-fare": problems.p_transfer_fare,
    "p-typeset-lines": problems.p_typeset_lines,
    "p-warehouse-pack": problems.p_warehouse_pack,
    "p-ribbon-cut": problems.p_ribbon_cut,
    "p-tower-shadow": problems.p_tower_shadow,
    "p-ledger-merge": problems.p_ledger_merge,
}


def parse_args(argv: list[str]) -> argparse.Namespace | None:
    parser = argparse.ArgumentParser(prog="runner.py")
    parser.add_argument("--algo", required=True)
    parser.add_argument("--input", required=True)
    parser.add_argument("--repeat", type=int, default=1)
    parser.add_argument("--warmup", type=int, default=0)
    try:
        return parser.parse_args(argv)
    except SystemExit:
        return None  # argparse already wrote usage to stderr; caller maps this to exit 2


def load_case(path: str) -> dict[str, Any]:
    text = sys.stdin.read() if path == "-" else Path(path).read_text(encoding="utf-8")
    data: Any = json.loads(text)
    if (not isinstance(data, dict) or "case_id" not in data or "algo" not in data
            or "input" not in data or not isinstance(data["input"], dict)):
        raise InputSchemaError("case file must be {case_id, algo, input:object}")
    return data


def run(argv: list[str]) -> int:
    args = parse_args(argv)
    if args is None:
        return 2
    if args.repeat < 1 or args.warmup < 0:
        print("--repeat must be >= 1 and --warmup >= 0", file=sys.stderr)
        return 2

    fn = REGISTRY.get(args.algo)
    if fn is None:
        print(f"unsupported --algo: {args.algo}", file=sys.stderr)
        return 2

    try:
        case = load_case(args.input)
    except InputSchemaError as exc:
        print(str(exc), file=sys.stderr)
        return 3
    except (OSError, json.JSONDecodeError) as exc:
        print(str(exc), file=sys.stderr)
        return 1

    payload: dict[str, Any] = case["input"]

    try:
        for _ in range(args.warmup):
            fn(payload)
        ns: list[int] = []
        output: dict[str, Any] = {}
        for _ in range(args.repeat):
            start = perf_counter_ns()
            output = fn(payload)
            ns.append(perf_counter_ns() - start)
    except InputSchemaError as exc:
        print(str(exc), file=sys.stderr)
        return 3
    except Exception as exc:
        print(f"runtime error: {exc}", file=sys.stderr)
        return 1

    result = {
        "case_id": case["case_id"],
        "algo": args.algo,
        "output": output,
        "ns": ns,
        "lang": "python",
    }
    sys.stdout.write(json.dumps(result, sort_keys=True, separators=(",", ":")))
    sys.stdout.write("\n")
    return 0


def main() -> None:
    sys.setrecursionlimit(100_000)
    sys.exit(run(sys.argv[1:]))


if __name__ == "__main__":
    main()
