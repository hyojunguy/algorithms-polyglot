#!/usr/bin/env python3
"""Cross-language conformance gate: do all six implementations agree, byte for byte?

There is no golden file. A golden file would just be one implementation promoted to
oracle, and an oracle that is itself under test is not an oracle — if the reference has
the tie-break backwards, every language gets "corrected" to the same wrong answer and
the suite goes green.

So the gate is mutual agreement instead. For each (algorithm, vector) the six outputs
are compared to each other; any split is reported with the languages on each side, and
a human decides which side matches spec/SCHEMAS.md. Unanimity is necessary, not
sufficient — six implementations CAN be wrong together, which is what the hand-written
degenerate vectors and the spec review are for.

  python3 tools/conformance.py                    # every language, every algorithm
  python3 tools/conformance.py --algo dijkstra    # one algorithm
  python3 tools/conformance.py --lang python go   # a subset (useful mid-build)
"""
from __future__ import annotations

import argparse
import glob
import json
import os
import re
import subprocess
import sys
from pathlib import Path
from typing import Any

REPO = Path(__file__).resolve().parents[1]
VECTORS = REPO / "vectors"
JAVA_MIN = 17          # spec/CONTRACT.md §7; the classes are compiled --release 17


def java_launcher() -> str:
    """Find a `java` that can actually run our classes, instead of assuming PATH has one.

    Bare `java` on this machine is 1.8, which loads a release-17 class file only far
    enough to throw UnsupportedClassVersionError — and it throws it 232 times, once per
    vector, so the gate reports a wall of failures that look like OUR bug. The JDK that
    compiled the classes was Homebrew's openjdk@21, unlinked and invisible to PATH.

    Order: explicit override, then JAVA_HOME, then the platform's own registry, then a
    Homebrew keg, then give up and return bare `java` so the error is at least the
    honest "no JDK found" one.
    """
    def ok(java: str) -> bool:
        try:
            out = subprocess.run([java, "-version"], capture_output=True, text=True,
                                 timeout=20).stderr
        except (OSError, subprocess.SubprocessError):
            return False
        m = re.search(r'version "(?:1\.)?(\d+)', out)
        return bool(m) and int(m.group(1)) >= JAVA_MIN

    if (env := os.environ.get("JAVA")) and ok(env):
        return env
    if (home := os.environ.get("JAVA_HOME")) and ok(f"{home}/bin/java"):
        return f"{home}/bin/java"
    try:                                        # macOS keeps its own JDK registry
        home = subprocess.run(["/usr/libexec/java_home", "-v", f"{JAVA_MIN}+"],
                              capture_output=True, text=True, timeout=20).stdout.strip()
        if home and ok(f"{home}/bin/java"):
            return f"{home}/bin/java"
    except (OSError, subprocess.SubprocessError):
        pass
    kegs = sorted(glob.glob("/opt/homebrew/opt/openjdk*/bin/java")
                  + glob.glob("/usr/local/opt/openjdk*/bin/java"), reverse=True)
    return next((k for k in kegs if ok(k)), "java")


# How to invoke each language. Kept here and nowhere else so adding a language is one
# entry, not a grep across the tooling.
RUNNERS: dict[str, list[str]] = {
    "python": [sys.executable, str(REPO / "impl/python/runner.py")],
    "go": [str(REPO / "impl/go/runner")],
    "c": [str(REPO / "impl/c/bin/runner")],
    "cpp": [str(REPO / "impl/cpp/runner")],
    "rust": [str(REPO / "impl/rust/target/release/runner")],
    "java": [java_launcher(), "-cp", str(REPO / "impl/java/classes"), "Runner"],
}
TIMEOUT_S = 120


def available(lang: str) -> bool:
    cmd = RUNNERS[lang]
    if lang == "java":
        return (REPO / "impl/java/classes/Runner.class").exists()
    if lang == "python":
        return Path(cmd[1]).exists()
    return Path(cmd[0]).exists()


def run_one(lang: str, algo: str, vec: Path) -> tuple[str | None, str]:
    """-> (normalized output JSON string, error). Timing is dropped: it differs by
    design and must not be part of the equality check."""
    cmd = RUNNERS[lang] + ["--algo", algo, "--input", str(vec)]
    try:
        p = subprocess.run(cmd, capture_output=True, text=True, timeout=TIMEOUT_S)
    except subprocess.TimeoutExpired:
        return None, f"timeout >{TIMEOUT_S}s"
    if p.returncode != 0:
        return None, f"exit {p.returncode}: {(p.stderr or '').strip()[:200]}"
    try:
        obj = json.loads(p.stdout)
    except json.JSONDecodeError as e:
        return None, f"bad json ({e}): {p.stdout[:160]!r}"
    if "output" not in obj:
        return None, f"no 'output' key: {sorted(obj)}"
    return json.dumps(obj["output"], sort_keys=True, separators=(",", ":")), ""


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--algo", nargs="*", help="algorithm ids (default: all with vectors)")
    ap.add_argument("--lang", nargs="*", default=list(RUNNERS),
                    help="languages to compare (default: all built)")
    ap.add_argument("--verbose", action="store_true")
    args = ap.parse_args()

    langs = [l for l in args.lang if available(l)]
    skipped = [l for l in args.lang if l not in langs]
    if skipped:
        print(f"not built, skipping: {', '.join(skipped)}")
    if len(langs) < 2:
        print(f"need at least 2 built implementations to compare (have {langs})")
        return 1
    print(f"comparing: {', '.join(langs)}\n")

    algos = args.algo or sorted(d.name for d in VECTORS.iterdir() if d.is_dir())
    agree = split = broke = 0
    failures: list[dict[str, Any]] = []

    for algo in algos:
        vecs = sorted((VECTORS / algo).glob("*.json"))
        a_ok = a_split = a_broke = 0
        for vec in vecs:
            outs: dict[str, str] = {}
            errs: dict[str, str] = {}
            for lang in langs:
                o, e = run_one(lang, algo, vec)
                (outs if o is not None else errs)[lang] = o if o is not None else e
            if errs:
                a_broke += 1
                failures.append({"algo": algo, "case": vec.stem, "kind": "error",
                                 "detail": errs})
                continue
            groups: dict[str, list[str]] = {}
            for lang, o in outs.items():
                groups.setdefault(o, []).append(lang)
            if len(groups) == 1:
                a_ok += 1
            else:
                a_split += 1
                failures.append({
                    "algo": algo, "case": vec.stem, "kind": "disagreement",
                    "detail": {",".join(v): (k[:220] + ("..." if len(k) > 220 else ""))
                               for k, v in groups.items()}})
        agree += a_ok
        split += a_split
        broke += a_broke
        mark = "ok " if (a_split or a_broke) == 0 else "FAIL"
        print(f"{mark} {algo:26s} agree={a_ok:3d} split={a_split:3d} error={a_broke:3d}")

    print(f"\nagree={agree} disagreement={split} error={broke}")
    if failures:
        print("\n--- failures ---")
        for f in failures if args.verbose else failures[:25]:
            print(f"\n[{f['kind']}] {f['algo']}/{f['case']}")
            for k, v in f["detail"].items():
                print(f"   {k}: {v}")
        if not args.verbose and len(failures) > 25:
            print(f"\n... {len(failures)-25} more (use --verbose)")

    # Reported as a count, not an inventory, so the verdict is the last thing on screen.
    print(f"\nVERDICT: {'GO' if not failures else 'NO-GO'} "
          f"({len(failures)} failing cases)")
    return 1 if failures else 0


if __name__ == "__main__":
    raise SystemExit(main())
