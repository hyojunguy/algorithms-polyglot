#!/usr/bin/env python3
"""Benchmark the six implementations on the same inputs, and record the conditions.

What this measures, stated up front because it is easy to misread: not "which language
is fastest". Every implementation here runs the same algorithm at the same asymptotic
complexity, so the curves have the same shape by construction. What differs is the
CONSTANT — allocation, bounds checking, cache behaviour, GC pauses, JIT warmup — and
that constant is the subject.

Rules the numbers depend on:
  - Median of `--repeat` runs, not mean. One GC pause or one scheduler preemption moves
    a mean and does not move a median.
  - `--warmup` runs are executed and discarded first. Without this Java is measured
    mid-JIT and looks several times slower than it is at steady state, which would be a
    measurement artifact presented as a language property.
  - Timing comes from inside the process (`ns` in the runner's output), so process
    startup — where a JVM pays ~50ms and a C binary pays ~1ms — is excluded. Startup is
    a real cost but it is not the algorithm's cost; it is reported separately.
  - The machine is recorded into the result file. A benchmark without its environment
    is an assertion, not evidence.

  python3 tools/bench.py --algo dijkstra mergesort --repeat 7 --warmup 3
"""
from __future__ import annotations

import argparse
import json
import platform
import shlex
import statistics
import subprocess
import sys
import time
from pathlib import Path
from typing import Any

REPO = Path(__file__).resolve().parents[1]
SPEC = json.loads((REPO / "spec" / "algorithms.json").read_text(encoding="utf-8"))
BENCH_IN = REPO / "bench" / "inputs"
RESULTS = REPO / "bench" / "results"
sys.path.insert(0, str(REPO / "tools"))
from conformance import RUNNERS, available  # noqa: E402


def environment() -> dict[str, Any]:
    def sh(cmd: str) -> str:
        try:
            return subprocess.run(cmd, shell=True, capture_output=True, text=True,
                                  timeout=20).stdout.strip()
        except Exception:
            return ""
    return {
        "os": platform.platform(),
        "machine": platform.machine(),
        "cpu": sh("sysctl -n machdep.cpu.brand_string") or sh("lscpu | grep 'Model name'"),
        "cores": sh("sysctl -n hw.ncpu") or sh("nproc"),
        "memory": sh("sysctl -n hw.memsize") or sh("free -b | awk '/Mem:/{print $2}'"),
        "python": platform.python_version(),
        "go": sh("go version"),
        "rustc": sh("rustc --version"),
        "cc": sh("cc --version | head -1"),
        # The launcher the runners actually use, not bare `java`. On a machine where
        # PATH points at a JRE too old to load our classes, recording `java -version`
        # would stamp a result file with a runtime that produced none of the numbers.
        "java": sh(f"{shlex.quote(RUNNERS['java'][0])} -version 2>&1 | head -1"),
    }


def startup_cost_ns(lang: str) -> int:
    """Process startup, measured separately. It is a real cost of choosing a language
    and a lie if folded into the algorithm's time — a 50ms JVM launch would swamp a
    200us sort and tell you nothing about the sort."""
    cmd = RUNNERS[lang] + ["--algo", "__noop__", "--input", "-"]
    times = []
    for _ in range(5):
        t0 = time.perf_counter_ns()
        subprocess.run(cmd, capture_output=True, input="", text=True, timeout=60)
        times.append(time.perf_counter_ns() - t0)
    return int(statistics.median(times))


def run(lang: str, algo: str, vec: Path, repeat: int, warmup: int) -> dict[str, Any]:
    cmd = RUNNERS[lang] + ["--algo", algo, "--input", str(vec),
                           "--repeat", str(repeat), "--warmup", str(warmup)]
    t0 = time.perf_counter_ns()
    p = subprocess.run(cmd, capture_output=True, text=True, timeout=900)
    wall = time.perf_counter_ns() - t0
    if p.returncode != 0:
        return {"error": f"exit {p.returncode}: {(p.stderr or '')[:200]}"}
    obj = json.loads(p.stdout)
    ns = obj.get("ns") or []
    if not ns:
        return {"error": "runner reported no timings"}
    return {"median_ns": int(statistics.median(ns)), "min_ns": min(ns), "max_ns": max(ns),
            "runs": len(ns), "wall_ns": wall}


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--algo", nargs="*", help="ids (default: all)")
    ap.add_argument("--lang", nargs="*", default=list(RUNNERS))
    ap.add_argument("--repeat", type=int, default=7)
    ap.add_argument("--warmup", type=int, default=3)
    ap.add_argument("--out", default=None)
    args = ap.parse_args()

    langs = [l for l in args.lang if available(l)]
    missing = [l for l in args.lang if l not in langs]
    if missing:
        # Logged, never silent: a language quietly absent from a comparison chart is
        # the most misleading thing this tool could produce.
        print(f"NOT BUILT, EXCLUDED FROM RESULTS: {', '.join(missing)}")
    ids = args.algo or [a["id"] for a in SPEC["algorithms"]]

    out: dict[str, Any] = {"environment": environment(), "repeat": args.repeat,
                           "warmup": args.warmup, "languages": langs,
                           "excluded": missing, "results": []}
    out["startup_ns"] = {l: startup_cost_ns(l) for l in langs}

    for algo in ids:
        for vec in sorted((BENCH_IN / algo).glob("*.json")) if (BENCH_IN / algo).exists() else []:
            row: dict[str, Any] = {"algo": algo, "case": vec.stem, "by_lang": {}}
            for lang in langs:
                row["by_lang"][lang] = run(lang, algo, vec, args.repeat, args.warmup)
            best = min((v["median_ns"] for v in row["by_lang"].values()
                        if "median_ns" in v), default=None)
            if best:
                for v in row["by_lang"].values():
                    if "median_ns" in v:
                        v["relative"] = round(v["median_ns"] / best, 2)
            out["results"].append(row)
            summary = "  ".join(
                f"{l}={v.get('median_ns', 0)/1e6:.2f}ms" if "median_ns" in v else f"{l}=ERR"
                for l, v in row["by_lang"].items())
            print(f"{algo}/{vec.stem}: {summary}")

    RESULTS.mkdir(parents=True, exist_ok=True)
    dest = Path(args.out) if args.out else RESULTS / "latest.json"
    dest.write_text(json.dumps(out, indent=2), encoding="utf-8")
    print(f"\nwrote {dest.relative_to(REPO)}  ({len(out['results'])} cases)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
