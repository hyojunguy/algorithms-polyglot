#!/usr/bin/env python3
"""Gate for book/algo-notes/*.md — the per-algorithm Korean notes the site renders.

The notes are model-written prose; everything checkable about them is checked here
in code, per file, by name. A missing file, a renamed heading, an em dash, or a
smuggled code fence each fail loudly instead of rendering as a half-empty page.

    python3 tools/check_notes.py          # exit 1 on any violation
"""
from __future__ import annotations

import json
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
NOTES = ROOT / "book" / "algo-notes"

HEADINGS = ["## 무엇을 푸나", "## 어떻게 동작하나", "## 왜 이 복잡도인가",
            "## 구현에서 밟기 쉬운 함정"]
MIN_CHARS, MAX_CHARS = 1100, 4200
BANNED = [("—", "em dash"), ("–", "en dash"), ("```", "code fence"),
          ("ThakiCloud", "company name"), ("타키클라우드", "company name")]


def main() -> int:
    ids = [a["id"] for a in json.loads(
        (ROOT / "spec" / "algorithms.json").read_text("utf-8"))["algorithms"]]
    bad: list[str] = []
    for ident in ids:
        f = NOTES / f"{ident}.md"
        if not f.exists():
            bad.append(f"{ident}: file missing")
            continue
        text = f.read_text("utf-8")
        if not re.match(r"^# \S", text):
            bad.append(f"{ident}: no H1 title on first line")
        for h in HEADINGS:
            if h + "\n" not in text and not text.rstrip().endswith(h):
                bad.append(f"{ident}: heading missing {h!r}")
        extra = [h for h in re.findall(r"^##+ .+$", text, re.M)
                 if h not in HEADINGS and not h.startswith("# ")]
        extra = [h for h in extra if h.strip() not in HEADINGS]
        if extra:
            bad.append(f"{ident}: unexpected heading(s) {extra[:2]}")
        for token, label in BANNED:
            if token in text:
                bad.append(f"{ident}: {label} ({token!r})")
        n = len(text)
        if not (MIN_CHARS <= n <= MAX_CHARS):
            bad.append(f"{ident}: length {n} outside [{MIN_CHARS}, {MAX_CHARS}]")
        # 합니다체 spot check: the prose body should end sentences in 다.
        body = re.sub(r"^#.*$|^- ", "", text, flags=re.M)
        sentences = [s for s in re.split(r"(?<=[.?!])\s", body) if s.strip()]
        informal = [s for s in sentences
                    if re.search(r"[가-힣]\.$", s.strip()) and not re.search(r"다\.$|요\.$", s.strip())]
        if len(informal) > max(2, len(sentences) // 5):
            bad.append(f"{ident}: too many non-합니다체 sentence endings ({len(informal)})")

    strays = [p.name for p in NOTES.glob("*.md") if p.stem not in ids]
    for s in strays:
        bad.append(f"stray file not in spec: {s}")

    if bad:
        print(f"{len(bad)} violation(s):", file=sys.stderr)
        for b in bad:
            print(f"  {b}", file=sys.stderr)
        return 1
    print(f"notes: {len(ids)}/{len(ids)} present, all constraints hold")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
