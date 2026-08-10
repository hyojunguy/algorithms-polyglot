#!/usr/bin/env python3
"""Pull the per-algorithm (and per-problem) source blocks out of the six languages.

The site shows real code, and real code lives in per-topic group files whose function
names follow six different naming conventions. This module finds, for one algorithm id,
the functions in each language that belong to it, and returns their verbatim text.

Nothing is duplicated by hand: if an implementation moves or is renamed, the coverage
check fails by name instead of a page silently going empty.

    python3 tools/extract_code.py --check     # 34 ids x 6 languages, exit 1 on any hole
    python3 tools/extract_code.py --id dijkstra

Standard library only, same as the other tools.
"""
from __future__ import annotations

import argparse
import json
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]

LANGS = ["go", "c", "cpp", "rust", "python", "java"]

# Files worth scanning per language. Runner/JSON plumbing is deliberately excluded:
# showing argument parsing on a learning page teaches nothing about the algorithm.
SCAN = {
    "go":     ["impl/go/*.go"],
    "c":      ["impl/c/src/*.c"],
    "cpp":    ["impl/cpp/*.cpp"],
    "rust":   ["impl/rust/src/*.rs"],
    "python": ["impl/python/algos/*.py"],
    "java":   ["impl/java/src/*.java"],
}
EXCLUDE = re.compile(r"(main|runner|json|common|prepared)\.[a-z]+$|/(Json|Runner|Prepared)\.java$", re.I)

# id -> extra name fragments. The default aliases (id with separators removed, plus
# each id token of length >= 4) cover most functions; these are the empirical rest.
ALIAS: dict[str, list[str]] = {
    "fast-exponentiation": ["fastexp", "powmod", "modpow", "modmul", "powbody",
                            "parsepow", "powinput", "serializepow", "powrun", "powemit"],
    "subset-sum-backtracking": ["subsetsumbt", "subsetbt"],
    "subset-sum-dp": ["subsetsumdp", "subsetdp"],
    "knapsack-01": ["knapsack01", "knapsackzeroone", "knapsack"],
    "scc-tarjan": ["tarjan", "sccrun", "sccparse", "sccemit", "sccbody", "sccinput",
                   "parsescc", "serializescc", "cmpsccperm", "strongconnect", "scc"],
    "edmonds-karp": ["edmondskarp", "maxflow", "augment"],
    "topological-sort": ["toposort", "topological"],
    "n-queens": ["nqueens", "queens"],
    "text-segmentation": ["textsegmentation", "segment", "splittable"],
    "interval-scheduling": ["intervalscheduling", "intervals"],
    "fractional-knapsack": ["fractionalknapsack", "fractional"],
    "matrix-chain": ["matrixchain"],
    "edit-distance": ["editdistance", "edit"],
    "bellman-ford": ["bellmanford", "bellman"],
    "floyd-warshall": ["floydwarshall", "floyd", "fwrun", "fwparse", "fwemit"],
    "mergesort": ["merge"],
    "quicksort": ["quick", "partition", "medianofthree", "median3"],
    "karatsuba": [],
    "huffman": [],
    "kruskal": ["unionfind", "union", "find"],
    "prim": [],
    "dijkstra": ["heap"],
    "bfs": [],
    "dfs": [],
    "lis": [],
    "lcs": [],
}

# Problem ids reuse the same machinery with their own alias roots.
PROBLEM_ALIAS: dict[str, list[str]] = {
    "p-kiln-schedule":  ["kiln"],
    "p-ledger-merge":   ["ledger"],
    "p-ribbon-cut":     ["ribbon"],
    "p-signal-decay":   ["signaldecay", "decay"],
    "p-tower-shadow":   ["tower", "shadow"],
    "p-transfer-fare":  ["transferfare", "fare"],
    "p-typeset-lines":  ["typeset"],
    "p-warehouse-pack": ["warehouse"],
}

# Function names so generic they may not attach to an algorithm on their own.
TOO_GENERIC = {"find", "union", "merge", "edit", "quick", "heap", "scc", "decay",
               "fare", "segment", "intervals", "augment"}

MAX_LINES = 260  # per language per id; beyond this a page stops being readable


def norm(s: str) -> str:
    return re.sub(r"[^a-z0-9]", "", s.lower())


def keys_for(ident: str) -> tuple[list[str], list[str]]:
    """(strong, weak) name fragments for an id. Weak ones only extend a match set
    that a strong fragment already opened -- they never select a file by themselves."""
    table = PROBLEM_ALIAS if ident.startswith("p-") else ALIAS
    root = ident[2:] if ident.startswith("p-") else ident
    strong = [norm(root)]
    strong += [norm(t) for t in root.split("-") if len(t) >= 4]
    weak: list[str] = []
    for a in table.get(ident, []):
        (weak if a in TOO_GENERIC else strong).append(norm(a))
    # dedupe, keep order
    seen: set[str] = set()
    strong = [k for k in strong if not (k in seen or seen.add(k))]
    weak = [k for k in weak if k not in seen and not seen.add(k)]
    return strong, weak


# ------------------------------------------------------------- code parsing --

def _strip_noise(text: str) -> str:
    """Blank out string/char literals and comments so brace counting can't be fooled."""
    out: list[str] = []
    i, n = 0, len(text)
    mode = ""  # '', '"', "'", "//", "/*", "#"
    while i < n:
        c = text[i]
        nxt = text[i + 1] if i + 1 < n else ""
        if mode == "":
            if c == '"':
                mode = '"'; out.append(" ")
            elif c == "'":
                mode = "'"; out.append(" ")
            elif c == "/" and nxt == "/":
                mode = "//"; out.append("  "); i += 1
            elif c == "/" and nxt == "*":
                mode = "/*"; out.append("  "); i += 1
            elif c == "#":
                mode = "//"; out.append(" ")  # python/shell comment to line end
            else:
                out.append(c)
        elif mode in ('"', "'"):
            if c == "\\":
                out.append("  "); i += 1
            elif c == mode:
                mode = ""; out.append(" ")
            elif c == "\n":
                mode = ""; out.append("\n")
            else:
                out.append(" ")
        elif mode == "//":
            if c == "\n":
                mode = ""; out.append("\n")
            else:
                out.append(" ")
        elif mode == "/*":
            if c == "*" and nxt == "/":
                mode = ""; out.append("  "); i += 1
            else:
                out.append("\n" if c == "\n" else " ")
        i += 1
    return "".join(out)


def _brace_block(lines: list[str], clean: list[str], start: int) -> int | None:
    """End line (inclusive) of the block whose opening brace is at/after `start`.
    Returns None for a prototype (`;` at depth 0 before any `{`)."""
    depth = 0
    opened = False
    for j in range(start, len(lines)):
        for ch in clean[j]:
            if ch == "{":
                depth += 1; opened = True
            elif ch == "}":
                depth -= 1
                if opened and depth == 0:
                    return j
            elif ch == ";" and not opened:
                return None
    return None


def functions(path: Path, lang: str) -> list[tuple[str, int, int]]:
    """(name, first_line, last_line) for every function definition in the file."""
    text = path.read_text("utf-8")
    lines = text.split("\n")
    clean = _strip_noise(text).split("\n")
    out: list[tuple[str, int, int]] = []

    if lang == "python":
        starts = [(i, m.group(1)) for i, ln in enumerate(lines)
                  if (m := re.match(r"def\s+(\w+)\s*\(", ln))]
        for k, (i, name) in enumerate(starts):
            j = starts[k + 1][0] - 1 if k + 1 < len(starts) else len(lines) - 1
            while j > i and not lines[j].strip():
                j -= 1
            out.append((name, i, j))
        return out

    if lang == "go":
        pat = re.compile(r"^func\s+(?:\([^)]*\)\s*)?(\w+)")
    elif lang == "rust":
        pat = re.compile(r"^\s*(?:pub\s+)?fn\s+(\w+)")
    elif lang == "java":
        pat = re.compile(
            r"^\s+(?:(?:public|private|protected|static|final|synchronized)\s+)+[\w<>\[\], .?]+\s+(\w+)\s*\(")
    else:  # c / cpp: a definition line starts at column 0 and is not a control keyword
        pat = re.compile(r"^(?!\s)(?:[\w:<>\*&,\s]+?[\s\*&])?([A-Za-z_]\w*)\s*\($")

    i = 0
    while i < len(lines):
        if lang in ("c", "cpp"):
            # signature may span lines; match "name(" on a top-level line
            m = re.match(r"^(?!\s)(?:[\w:<>\*&,\[\]\s]+?[\s\*&])?([A-Za-z_]\w*)\s*\(", clean[i])
            if m and not re.match(r"^\s*(if|for|while|switch|return|sizeof)\b", clean[i]):
                end = _brace_block(lines, clean, i)
                if end is not None:
                    out.append((m.group(1), i, end))
                    i = end + 1
                    continue
        else:
            m = pat.match(lines[i])
            if m:
                end = _brace_block(lines, clean, i)
                if end is not None:
                    out.append((m.group(1), i, end))
                    i = end + 1
                    continue
        i += 1
    return out


# --------------------------------------------------------------- extraction --

def extract(ident: str) -> dict[str, dict]:
    strong, weak = keys_for(ident)
    is_problem = ident.startswith("p-")
    result: dict[str, dict] = {}
    for lang in LANGS:
        picked: list[tuple[Path, str, int, int]] = []
        for patn in SCAN[lang]:
            for path in sorted(ROOT.glob(patn)):
                if EXCLUDE.search(str(path)):
                    continue
                # An algorithm id must never resolve into the re-authored problem
                # files (countAndMergeSort in the ledger-merge solution once won the
                # "mergesort" pick by sheer line count), and vice versa. Rust keeps
                # each problem in a file named after it with no "problem" prefix,
                # so the problem roots themselves are part of the test.
                fname = norm(path.stem)
                in_problem_file = bool(re.search(r"problem|reauthored", path.name, re.I)) \
                    or any(norm(p[2:]) in fname for p in PROBLEM_ALIAS)
                if in_problem_file != is_problem:
                    continue
                fns = functions(path, lang)
                hit_strong = [f for f in fns if any(k in norm(f[0]) for k in strong)]
                if not hit_strong:
                    continue
                hit = list(hit_strong)
                for f in fns:
                    if f in hit:
                        continue
                    fn = norm(f[0]).lstrip("_")
                    if any(k in norm(f[0]) for k in weak) or \
                       any(len(fn) >= 4 and fn in k for k in strong):
                        hit.append(f)
                hit.sort(key=lambda f: f[1])
                for name, a, b in hit:
                    picked.append((path, name, a, b))
        if not picked:
            continue
        # keep one file only -- the one holding the strongest match set
        by_file: dict[Path, list[tuple[str, int, int]]] = {}
        for path, name, a, b in picked:
            by_file.setdefault(path, []).append((name, a, b))
        path = max(by_file, key=lambda p: sum(b - a for _, a, b in by_file[p]))
        lines = path.read_text("utf-8").split("\n")
        chunks, total, names = [], 0, []
        for name, a, b in by_file[path]:
            block = lines[a:b + 1]
            if total + len(block) > MAX_LINES and chunks:
                break
            chunks.append("\n".join(block))
            total += len(block) + 1
            names.append(name)
        result[lang] = {
            "file": str(path.relative_to(ROOT)),
            "line": by_file[path][0][1] + 1,
            "fns": names,
            "code": "\n\n".join(chunks),
        }
    return result


def all_ids() -> list[str]:
    algos = [a["id"] for a in json.loads(
        (ROOT / "spec" / "algorithms.json").read_text("utf-8"))["algorithms"]]
    problems = sorted(d.name for d in (ROOT / "problems").iterdir() if d.is_dir())
    return algos + problems


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--check", action="store_true")
    ap.add_argument("--id")
    args = ap.parse_args()

    if args.id:
        r = extract(args.id)
        for lang in LANGS:
            if lang in r:
                d = r[lang]
                print(f"== {lang}: {d['file']}  fns={d['fns']}  {len(d['code'].splitlines())} lines")
            else:
                print(f"== {lang}: MISSING")
        return 0

    holes = []
    for ident in all_ids():
        r = extract(ident)
        # A 4-line wrapper is technically "coverage" and pedagogically nothing:
        # it means the aliases picked the dispatcher and missed the body.
        missing = [l for l in LANGS
                   if l not in r or len(r[l]["code"].splitlines()) < 8]
        mark = "OK " if not missing else "HOLE"
        if args.check:
            print(f"{mark} {ident:26s} " + " ".join(
                f"{l}:{len(r[l]['code'].splitlines())}" if l in r else f"{l}:-" for l in LANGS))
        if missing:
            holes.append((ident, missing))
    if holes:
        print(f"\n{len(holes)} id(s) with holes:", file=sys.stderr)
        for ident, missing in holes:
            print(f"  {ident}: {', '.join(missing)}", file=sys.stderr)
        return 1
    print(f"coverage: {len(all_ids())} ids x {len(LANGS)} languages, no holes")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
