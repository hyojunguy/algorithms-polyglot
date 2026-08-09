#!/usr/bin/env python3
"""Cross-algorithm invariants: pairs that must produce identical output.

`conformance.py` asks "do the six languages agree with each other". This asks a
different and stronger question: **do two different algorithms that solve the same
problem agree**. It catches what cross-language comparison structurally cannot —
a bug present in one algorithm in every language, or a spec tie-break that one of
the two implementations never actually applied.

It earned its place immediately. On the first reference implementation, kruskal and
prim disagreed on three graphs (including on the number of components), and
subset-sum-backtracking claimed no solution existed on an input where the DP version
found one. Both algorithms had been reported as verified. Six languages agreeing with
each other would have hidden both forever, because each language would have been
faithfully reproducing the same wrong algorithm.

  python3 tools/invariants.py [--lang python]
"""
from __future__ import annotations

import argparse
import json
import subprocess
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(REPO / "tools"))
from conformance import RUNNERS, available  # noqa: E402

# (algo_a, algo_b, why). Both are run on algo_a's vector set; a vector of the same
# name must exist for algo_b.
PAIRS: list[tuple[str, str, str]] = [
    ("kruskal", "prim",
     "different MST algorithms, same minimum spanning forest — weight and component "
     "count are both determined by the graph, not by the method"),
    ("subset-sum-backtracking", "subset-sum-dp",
     "same problem, same tie-break (lexicographically smallest index sequence); "
     "only the search strategy differs"),
]


def run(lang: str, algo: str, vec: Path) -> tuple[dict | None, str]:
    p = subprocess.run(RUNNERS[lang] + ["--algo", algo, "--input", str(vec)],
                       capture_output=True, text=True, timeout=300)
    if p.returncode != 0:
        return None, f"exit {p.returncode}: {(p.stderr or '')[:160]}"
    try:
        return json.loads(p.stdout)["output"], ""
    except Exception as e:
        return None, f"bad output: {e}"


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--lang", nargs="*", default=list(RUNNERS))
    args = ap.parse_args()
    langs = [l for l in args.lang if available(l)]
    if not langs:
        print("no implementation built")
        return 1

    failures = 0
    for lang in langs:
        print(f"\n=== {lang} ===")
        for a, b, why in PAIRS:
            bad = []
            for va in sorted((REPO / "vectors" / a).glob("*.json")):
                vb = REPO / "vectors" / b / va.name
                if not vb.exists():
                    continue
                oa, ea = run(lang, a, va)
                ob, eb = run(lang, b, vb)
                if ea or eb:
                    bad.append((va.stem, ea or "ok", eb or "ok"))
                elif oa != ob:
                    bad.append((va.stem, json.dumps(oa, sort_keys=True),
                                json.dumps(ob, sort_keys=True)))
            failures += len(bad)
            mark = "ok " if not bad else "FAIL"
            print(f"{mark} {a} == {b}   ({len(bad)} mismatches)")
            if bad:
                print(f"     invariant: {why}")
                for name, x, y in bad[:5]:
                    print(f"     {name}\n       {a}: {x}\n       {b}: {y}")

    print(f"\nVERDICT: {'GO' if not failures else 'NO-GO'} ({failures} mismatches)")
    return 1 if failures else 0


if __name__ == "__main__":
    raise SystemExit(main())
