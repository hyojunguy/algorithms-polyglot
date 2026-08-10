#!/usr/bin/env python3
"""Generate the learning site into `site/` from the repository's own sources.

Nothing here is written by hand twice. Every page is derived from a file that already
has to be correct for the test gates to pass -- `spec/algorithms.json`, `spec/*.md`,
`problems/*/*.md`, `docs/*.md`, `bench/results/latest.json`. If the site and the repo
ever disagree, the site is stale, not wrong, and one rebuild fixes it.

    python3 tools/build_site.py            # -> site/
    python3 tools/build_site.py --check    # build to a temp dir and verify, write nothing

Standard library only, same as the other tools.
"""
from __future__ import annotations

import argparse
import html
import json
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from mdlite import render as md, _slugify  # noqa: E402
from extract_code import extract as extract_code, LANGS as CODE_LANGS  # noqa: E402

ROOT = Path(__file__).resolve().parents[1]
ASSETS = Path(__file__).resolve().parent / "site_assets"
REPO_URL = "https://github.com/sylvanus4/algorithms-polyglot"

LANGS = ["go", "c", "cpp", "rust", "python", "java"]
LANG_LABEL = {"go": "Go", "c": "C", "cpp": "C++", "rust": "Rust",
              "python": "Python", "java": "Java"}

NAV = [
    ("index.html", "개요"),
    ("algorithms.html", "알고리즘 26"),
    ("problems.html", "문제 8"),
    ("book.html", "이북"),
    ("bench.html", "벤치마크"),
    ("what-broke.html", "무엇이 깨졌나"),
    ("spec.html", "계약"),
]


# ----------------------------------------------------------------- loaders --

def load_algorithms() -> list[dict]:
    return json.loads((ROOT / "spec" / "algorithms.json").read_text("utf-8"))["algorithms"]


def load_tiers() -> dict[str, dict]:
    """The tier table in interview-frequency.md is the only place tiers live."""
    out: dict[str, dict] = {}
    text = (ROOT / "docs" / "interview-frequency.md").read_text("utf-8")
    for line in text.split("\n"):
        m = re.match(r"^\|\s*`([a-z0-9-]+)`\s*\|([^|]*)\|([^|]*)\|(.*)\|\s*$", line)
        if m:
            out[m.group(1)] = {
                "chapter": m.group(2).strip(),
                "tier": re.sub(r"\*", "", m.group(3)).strip(),
                "why": m.group(4).strip(),
            }
    return out


def load_schemas() -> dict[str, str]:
    """Split SCHEMAS.md on `### \\`id\\`` headings into per-algorithm markdown."""
    text = (ROOT / "spec" / "SCHEMAS.md").read_text("utf-8")
    out: dict[str, str] = {}
    parts = re.split(r"^### +(.+)$", text, flags=re.MULTILINE)
    for i in range(1, len(parts), 2):
        head, body = parts[i].strip(), parts[i + 1]
        body = re.split(r"^## ", body, flags=re.MULTILINE)[0].strip()
        # A heading can name more than one id: "`mergesort` / `quicksort`".
        for ident in re.findall(r"`([a-z0-9-]+)`", head):
            out[ident] = body
    return out


def load_bench() -> dict:
    p = ROOT / "bench" / "results" / "latest.json"
    return json.loads(p.read_text("utf-8")) if p.exists() else {}


def load_problems() -> list[dict]:
    out = []
    for d in sorted((ROOT / "problems").iterdir()):
        if not d.is_dir():
            continue
        entry = {"id": d.name}
        for name in ("problem", "editorial", "origin"):
            f = d / f"{name}.md"
            entry[name] = f.read_text("utf-8") if f.exists() else ""
        m = re.search(r"^#\s+(.+)$", entry["problem"], re.MULTILINE)
        entry["title"] = m.group(1).strip() if m else d.name
        out.append(entry)
    return out


def load_problem_meta() -> dict[str, dict]:
    """The one-line summary table in spec/PROBLEMS.md."""
    out: dict[str, dict] = {}
    text = (ROOT / "spec" / "PROBLEMS.md").read_text("utf-8")
    for line in text.split("\n"):
        m = re.match(r"^\|\s*`(p-[a-z-]+)`\s*\|([^|]*)\|([^|]*)\|([^|]*)\|([^|]*)\|", line)
        if m:
            out[m.group(1)] = {
                "title": m.group(2).strip(),
                "technique": m.group(3).strip(),
                "twist": m.group(4).strip(),
                "basis": m.group(5).strip(),
            }
    return out


def load_notes(algos) -> dict[str, dict]:
    """book/algo-notes/<id>.md -> {"title": str, "body": markdown-without-H1}.

    A missing note is a build failure by name, not an empty page: the whole point
    of the redesign is that every algorithm page carries its own explanation.
    """
    out: dict[str, dict] = {}
    missing = []
    for a in algos:
        f = ROOT / "book" / "algo-notes" / f"{a['id']}.md"
        if not f.exists():
            missing.append(a["id"])
            continue
        text = f.read_text("utf-8")
        m = re.match(r"^#\s+(.+)$", text, re.MULTILINE)
        out[a["id"]] = {
            "title": m.group(1).strip() if m else a["id"],
            "body": re.sub(r"^#\s+.*$", "", text, count=1, flags=re.MULTILINE).strip(),
        }
    if missing:
        raise SystemExit(f"algo-notes missing for: {', '.join(missing)}")
    return out


def load_chapters() -> list[tuple[int, str, str]]:
    out = []
    for f in sorted((ROOT / "book" / "chapters").glob("ch*.md")):
        num = int(re.sub(r"\D", "", f.stem))
        text = f.read_text("utf-8")
        m = re.match(r"^#\s+(.+)$", text, re.MULTILINE)
        out.append((num, m.group(1).strip() if m else f.stem, text))
    return out


def pick_example(ident: str) -> dict | None:
    """Smallest checked-in vector, run through the Python implementation at build
    time. The output is real, not typed in: if an implementation regresses, the
    site build fails before the page can show a stale answer."""
    vdir = ROOT / "vectors" / ident
    if not vdir.is_dir():
        return None
    vecs = sorted(vdir.glob("*.json"), key=lambda p: p.stat().st_size)
    # Degenerate cases (empty input, single vertex) verify boundaries but teach
    # nothing; prefer the smallest case that is not one of those.
    pick = next((v for v in vecs
                 if not re.search(r"empty|single|no-edges|self-loop", v.name)), None) or (vecs[0] if vecs else None)
    if pick is None:
        return None
    proc = subprocess.run(
        [sys.executable, str(ROOT / "impl" / "python" / "runner.py"),
         "--algo", ident, "--input", str(pick)],
        capture_output=True, text=True, timeout=60)
    if proc.returncode != 0:
        raise SystemExit(f"example run failed for {ident}: {proc.stderr[:200]}")
    payload = json.loads(pick.read_text("utf-8"))
    result = json.loads(proc.stdout)
    return {
        "case": payload.get("case_id", pick.stem),
        "input": json.dumps(payload["input"], ensure_ascii=False, indent=1),
        "output": json.dumps(result["output"], ensure_ascii=False, indent=1),
    }


def code_tabs(ident: str, heading_note: str = "") -> str:
    """The six-language tab block. Without JS all six panels render stacked, so
    the code is reachable on a text browser; site.js turns them into real tabs."""
    ex = extract_code(ident)
    missing = [l for l in CODE_LANGS if l not in ex]
    if missing:
        raise SystemExit(f"code extraction hole for {ident}: {', '.join(missing)}")
    tabs, panels = [], []
    for i, lang in enumerate(CODE_LANGS):
        d = ex[lang]
        sel = "true" if i == 0 else "false"
        tabs.append(
            f'<button role="tab" id="tab-{ident}-{lang}" aria-controls="panel-{ident}-{lang}" '
            f'aria-selected="{sel}">{LANG_LABEL[lang]}</button>')
        gh = f"{REPO_URL}/blob/main/{d['file']}#L{d['line']}"
        panels.append(
            f'<div role="tabpanel" id="panel-{ident}-{lang}" aria-labelledby="tab-{ident}-{lang}" tabindex="0">'
            f'<p class="meta codesrc"><code>{html.escape(d["file"])}</code> &middot; '
            f'{html.escape(", ".join(d["fns"]))} &middot; <a href="{gh}">GitHub 원본</a></p>'
            f'<pre><code>{html.escape(d["code"])}</code></pre></div>')
    note = f'<p class="meta">{html.escape(heading_note)}</p>' if heading_note else ""
    return (f'{note}<div class="codetabs" data-codetabs>'
            f'<div role="tablist" aria-label="구현 언어">{"".join(tabs)}</div>'
            f'{"".join(panels)}</div>')


def broke_links(ident: str) -> list[tuple[str, str]]:
    """what-broke.md sections whose heading names this id, as (anchor, title)."""
    text = (ROOT / "docs" / "what-broke.md").read_text("utf-8")
    out = []
    for m in re.finditer(r"^### +(.*)$", text, re.MULTILINE):
        title = m.group(1).strip()
        if f"`{ident}`" in title:
            out.append((_slugify(re.sub(r"[`*]", "", title)), re.sub(r"[`]", "", title)))
    return out


def impl_links(ident: str) -> list[tuple[str, str]]:
    """Source links, and only ones that resolve.

    Several languages keep many algorithms in one group file, so a per-algorithm
    file exists for the problems and not for the 26. Guessing a path that 404s is
    worse than showing fewer links, so each candidate is checked on disk.
    """
    under = ident.replace("-", "_")
    cands = {
        "go": [f"impl/go/problem_{under}.go"],
        "c": [f"impl/c/src/problem_{under}.c", f"impl/c/src/{under}.c"],
        "cpp": [f"impl/cpp/problems.cpp"],
        "rust": [f"impl/rust/src/problem_{under}.rs", f"impl/rust/src/{under}.rs"],
        "python": [f"impl/python/algos/{under}.py"],
        "java": [f"impl/java/src/Problem{''.join(w.title() for w in under.split('_'))}.java"],
    }
    out = []
    for lang in LANGS:
        for rel in cands.get(lang, []):
            if (ROOT / rel).exists():
                out.append((LANG_LABEL[lang], f"{REPO_URL}/blob/main/{rel}"))
                break
    return out


# ------------------------------------------------------------------ layout --

def page(title: str, body: str, *, active: str, description: str) -> str:
    cur = ' aria-current="page"'
    nav = "".join(
        f'<a href="{href}"{cur if href == active else ""}>{label}</a>'
        for href, label in NAV
    )
    return f"""<!doctype html>
<html lang="ko" data-theme="">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>{html.escape(title)}</title>
<meta name="description" content="{html.escape(description)}">
<meta property="og:title" content="{html.escape(title)}">
<meta property="og:description" content="{html.escape(description)}">
<meta property="og:type" content="website">
<link rel="stylesheet" href="assets/site.css">
<script>
// Applied before first paint so a dark-mode reader never sees a white flash.
(function(){{try{{var t=localStorage.getItem('apg-theme');if(t)document.documentElement.dataset.theme=t;}}catch(e){{}}}})();
</script>
</head>
<body>
<a class="skip" href="#main">본문으로 건너뛰기</a>
<header class="masthead">
  <div class="masthead-in">
    <a class="wordmark" href="index.html">algorithms-polyglot</a>
    <nav aria-label="주요 메뉴">{nav}</nav>
    <button class="themetoggle" type="button" data-theme-toggle aria-label="밝기 전환">◐</button>
  </div>
</header>
<main id="main">
{body}
</main>
<footer>
  <div class="in">
    <p>Jeff Erickson, <em>Algorithms</em> (1st ed., 2019) 을 바탕으로 합니다.
       원저작권 &copy; 2019 Jeff Erickson,
       <a href="https://creativecommons.org/licenses/by/4.0/">CC BY 4.0</a>.
       원서 본문은 재수록하지 않았고 해설과 구현은 전부 새로 만든 것입니다.
       저자가 이 프로젝트를 검토하거나 승인한 바 없습니다.</p>
    <p>저장소 코드는 MIT. <a href="{REPO_URL}">GitHub</a></p>
  </div>
</footer>
<script src="assets/site.js" defer></script>
</body>
</html>
"""


# ------------------------------------------------------------------- pages --

def build_index(algos, problems, bench, broke_counts) -> str:
    env = bench.get("environment", {})
    # The class is computed outside the f-string on purpose. Nesting the same quote
    # character inside a placeholder dropped the closing quote, and the browser then
    # swallowed the rest of the tag as part of the attribute value: four stat blocks
    # rendered as two runs of unstyled text and the page still validated.
    def _stat(label: str, value: int) -> str:
        cls = "stat zero" if value == 0 else "stat"
        return f'<div class="{cls}"><b>{value}</b><span>{html.escape(label)}</span></div>'

    tally = "".join(_stat(k, v) for k, v in broke_counts)
    entries = [
        ("알고리즘 26개: 해설 · 코드 · 풀어보기", "algorithms.html",
         "알고리즘마다 상세 페이지가 있습니다. 한국어 해설, 여섯 언어의 실제 구현 코드, 손으로 풀어 보는 검증 벡터 예제까지 한 페이지에서 읽힙니다."),
        ("재출제 문제 8개: 지문 · 해설 · 정답 코드", "problems.html",
         "지문을 처음부터 새로 썼습니다. 각 문제에 표준 해법이 그대로는 안 통하는 비틀기가 하나씩 있고, 해설과 여섯 언어 정답 코드가 같은 페이지에 있습니다."),
        ("해설 이북: 여덟 장 전문", "book.html",
         "이 프로젝트의 방법론과 실패 기록을 여덟 장으로 엮은 한국어 해설서. 전 장을 브라우저에서 읽을 수 있고 PDF 로도 내려받을 수 있습니다."),
        ("벤치마크", "bench.html",
         "언어 순위표가 아닙니다. 점근 복잡도가 같으니 갈리는 것은 상수이고, 그 상수가 어디서 오는지가 관찰 대상입니다."),
        ("무엇이 깨졌나", "what-broke.html",
         "여섯 구현이 갈린 지점 전부의 기록입니다. 성공담이 아니라 실패의 목록이고, 게이트에 실제로 걸린 것만 적었습니다."),
        ("실행 계약", "spec.html",
         "여섯 구현이 같은 문제를 풀게 만드는 규약. 계약이 없으면 벤치마크는 알고리즘이 아니라 각자의 I/O 를 잽니다."),
    ]
    entry_html = "".join(
        f'<a class="entry" href="{href}"><span class="n">{i:02d}</span>'
        f'<span><h3>{html.escape(t)}</h3><p>{html.escape(d)}</p></span></a>'
        for i, (t, href, d) in enumerate(entries, 1)
    )
    return page(
        "algorithms-polyglot — 여섯 언어가 서로를 검증한다",
        f"""
<div class="hero">
  <p class="eyebrow">Go &middot; C &middot; C++ &middot; Rust &middot; Python &middot; Java</p>
  <h1>여섯 언어가 서로를 검증한다</h1>
  <p class="lede">알고리즘 {len(algos)}개를 여섯 언어로 독립 구현하고, 같은 입력으로 교차 검증하고,
  같은 조건에서 성능을 쟀습니다. 기준 구현을 정답으로 삼지 않습니다. 기준 구현도 검사 대상이기 때문입니다.</p>
</div>

<section class="section">
  <h2>발견 경로별 집계</h2>
  <div class="stats">{tally}</div>
  <div class="callout">
    <strong>마지막 줄이 이 프로젝트의 논지입니다.</strong>
    여기 실린 버그 중 컴파일러나 타입 검사기, 린터가 잡은 것은 하나도 없습니다.
    전부 통과한 코드가 틀린 답을 낸 경우입니다.
  </div>
</section>

<section class="section">
  <h2>무엇을 보시겠습니까</h2>
  <div class="entries">{entry_html}</div>
</section>

<section class="section">
  <h2>측정 환경</h2>
  <div class="prose">
    <p>환경 없는 벤치마크는 주장입니다. 아래 값은 결과 파일에 그대로 박혀 있습니다.</p>
  </div>
  <div class="tablewrap"><table><tbody>
    {"".join(f"<tr><td>{html.escape(k)}</td><td><code>{html.escape(str(v))}</code></td></tr>" for k, v in env.items())}
  </tbody></table></div>
</section>
""",
        active="index.html",
        description="알고리즘 26개를 여섯 언어로 독립 구현하고 교차 검증한 학습 프로젝트. 컴파일러가 잡지 못한 버그들의 기록.",
    )


def build_algorithms(algos, tiers, schemas, bench) -> str:
    by_algo: dict[str, dict] = {}
    for row in bench.get("results", []):
        by_algo.setdefault(row["algo"], row)  # smallest case, deterministic order

    rows = []
    for a in algos:
        t = tiers.get(a["id"], {})
        tier = t.get("tier", "")
        cls = tier.lower() if tier.lower() in ("high", "medium", "low") else ""
        sch = schemas.get(a["id"], "")
        m = re.search(r"^- output: (.+)$", sch, re.MULTILINE)
        out = m.group(1) if m else ""
        has_video = (ROOT / "assets_edu_stage" / f'{a["id"]}-kids.mp4').exists()
        vid_mark = ' <span class="meta" title="교육 영상 2편">▶</span>' if has_video else ""
        rows.append(
            f'<tr data-search="{html.escape((a["id"] + " " + a["chapter"] + " " + a["group"] + " " + tier).lower())}">'
            f'<td><a href="algo-{a["id"]}.html"><code>{html.escape(a["id"])}</code></a>{vid_mark}</td>'
            f'<td>{html.escape(a["chapter"])}</td>'
            f'<td><code>{html.escape(a["complexity"])}</code></td>'
            f'<td><span class="tag {cls}">{html.escape(tier or "-")}</span></td>'
            f'<td>{md(out) if out else ""}</td></tr>'
        )
    return page(
        "알고리즘 26개 — algorithms-polyglot",
        f"""
<div class="hero">
  <p class="eyebrow">spec/algorithms.json</p>
  <h1>알고리즘 26개</h1>
  <p class="lede">교재의 챕터 구조를 그대로 따르는 축입니다. 하나를 빼면 그 챕터의 논지가 사라지는,
  가장 작은 집합을 골랐습니다. <strong>id 를 누르면 해설과 여섯 언어 구현 코드, 풀어보기 예제가 있는
  상세 페이지로 갑니다.</strong> tier 는 인터뷰 출제 빈도에 대한 정성적 판단이며 공식 통계가 아닙니다.</p>
</div>
<section class="section">
  <h2>목록</h2>
  <div class="filterbar">
    <label class="visually-hidden" for="q">검색</label>
    <input id="q" type="search" placeholder="이름 · 챕터 · tier 로 거르기" data-filter="#algotable">
    <span class="count" data-count-for="#algotable"></span>
  </div>
  <div class="tablewrap"><table id="algotable">
    <thead><tr><th>id</th><th>chapter</th><th>complexity</th><th>tier</th><th>output</th></tr></thead>
    <tbody>{"".join(rows)}</tbody>
  </table></div>
</section>
""",
        active="algorithms.html",
        description="Erickson 교재 기반 알고리즘 26개의 스키마, 복잡도, 인터뷰 출제 빈도 판단.",
    )


def build_algo_page(a: dict, note: dict, tiers, schemas, problems, pmeta) -> str:
    ident = a["id"]
    t = tiers.get(ident, {})
    tier = t.get("tier", "")

    # 영상 -- two tracks rendered on the demo platform's generators (Qwen-Image
    # boundary stills + LTX-2.3 first/last-frame conditioning + Sohee narration).
    # Optional per algorithm: the section renders only for staged files, and
    # --check counts pages against the staged dir so a missing pair fails by name.
    stage = ROOT / "assets_edu_stage"
    tracks = [
        ("kids", "쉽게 보기", "일상 비유 하나로 처음부터 끝까지, 초등학생 눈높이."),
        ("uni", "깊게 보기", "정의와 불변식, 복잡도 논증과 구현 함정까지."),
    ]
    staged = [(t, l, b) for t, l, b in tracks if (stage / f"{ident}-{t}.mp4").exists()]
    video_html = ""
    if staged:
        cards = "".join(
            f'<figure class="eduvid"><figcaption><strong>{l}</strong> · {b}</figcaption>'
            f'<video controls preload="none" playsinline poster="assets/edu/{ident}-{t}.jpg" '
            f'aria-label="{html.escape(note["title"])} {l} 영상">'
            f'<source src="assets/edu/{ident}-{t}.mp4" type="video/mp4"></video></figure>'
            for t, l, b in staged)
        video_html = (f'<section class="section"><h2>영상으로 보기</h2>'
                      f'<div class="prose"><p>같은 알고리즘을 두 눈높이로 만든 교육 영상입니다. '
                      f'화면은 생성 모델이 그렸고, 내레이션과 자막의 사실은 코드와 감수를 거쳤습니다.</p></div>'
                      f'<div class="eduvids">{cards}</div></section>')

    # 해설 -- the note markdown, headings one level down under the page H1.
    explain = f'<section class="section"><h2>해설</h2><div class="prose wide">{md(note["body"], heading_offset=1)}</div></section>'

    # 코드 -- all six implementations, verbatim from the repository.
    code = (f'<section class="section"><h2>여섯 벌의 구현</h2>'
            f'<div class="prose"><p>아래 코드는 문서용 발췌가 아니라 저장소에서 실제로 추출한 원본입니다. '
            f'여섯 벌 모두 같은 입출력 계약을 지키고, 같은 검증 벡터로 상호일치 검사를 통과합니다.</p></div>'
            f'{code_tabs(ident)}</section>')

    # 풀어보기 -- a real vector, and the output produced by running the code.
    ex = pick_example(ident)
    example = ""
    if ex:
        example = (
            f'<section class="section"><h2>직접 풀어보기</h2>'
            f'<div class="prose"><p>저장소의 검증 벡터 <code>{html.escape(ex["case"])}</code> 입니다. '
            f'먼저 손으로 답을 내 보고 아래 출력과 맞춰 보세요. '
            f'출력은 빌드 시점에 Python 구현을 실제로 실행해 얻은 값입니다.</p></div>'
            f'<div class="example"><div><p class="meta">입력</p><pre><code>{html.escape(ex["input"])}</code></pre></div>'
            f'<details><summary>출력 보기</summary><pre><code>{html.escape(ex["output"])}</code></pre></details>'
            f'</div></section>')

    # 스키마 -- the exact I/O contract with its tiebreaks.
    sch = schemas.get(ident, "")
    schema_html = (f'<section class="section"><h2>입출력 계약</h2>'
                   f'<div class="prose wide">{md(sch, heading_offset=1)}</div></section>') if sch else ""

    # 이 알고리즘에서 실제로 깨진 것.
    broke = broke_links(ident)
    broke_html = ""
    if broke:
        items = "".join(f'<li><a href="what-broke.html#{anch}">{html.escape(title)}</a></li>'
                        for anch, title in broke)
        broke_html = (f'<section class="section"><h2>여기서 실제로 깨진 것</h2>'
                      f'<div class="prose"><p>여섯 구현이 이 알고리즘에서 실제로 갈렸던 기록입니다.</p>'
                      f'<ul>{items}</ul></div></section>')

    # 이 기법을 쓰는 재출제 문제.
    rel = [(p["id"], pmeta.get(p["id"], {})) for p in problems
           if ident in pmeta.get(p["id"], {}).get("basis", "")]
    rel_html = ""
    if rel:
        items = "".join(
            f'<li><a href="problem-{pid}.html">{html.escape(m.get("title", pid))}</a> '
            f'<span class="meta">{html.escape(m.get("twist", ""))}</span></li>' for pid, m in rel)
        rel_html = (f'<section class="section"><h2>이 기법으로 푸는 재출제 문제</h2>'
                    f'<div class="prose"><ul>{items}</ul></div></section>')

    cls = tier.lower() if tier.lower() in ("high", "medium", "low") else ""
    tier_tag = f' <span class="tag {cls}">{html.escape(tier)}</span>' if tier else ""
    return page(
        f'{note["title"]} — algorithms-polyglot',
        f"""
<div class="hero">
  <p class="eyebrow">{html.escape(a["chapter"])} &middot; <code>{html.escape(ident)}</code></p>
  <h1>{html.escape(note["title"])}</h1>
  <p class="lede"><code>{html.escape(a["complexity"])}</code>{tier_tag}
  {(" &middot; " + html.escape(t.get("why", ""))) if t.get("why") else ""}</p>
</div>
{video_html}
{explain}
{code}
{example}
{schema_html}
{broke_html}
{rel_html}
<a class="backlink" href="algorithms.html">← 알고리즘 목록</a>
""",
        active="algorithms.html",
        description=f'{note["title"]}({ident}) 해설, 여섯 언어 구현 코드, 검증 벡터 예제, 입출력 계약.',
    )


def build_book(chapters) -> str:
    entries = "".join(
        f'<a class="entry" href="book-ch{num:02d}.html"><span class="n">{num:02d}</span>'
        f'<span><h3>{html.escape(title)}</h3></span></a>'
        for num, title, _ in chapters)
    pdf = ""
    if (ROOT / "book" / "ebook.pdf").exists():
        pdf = ('<section class="section"><h2>PDF 로 읽기</h2><div class="prose">'
               '<p>같은 내용을 조판해 묶은 51쪽 PDF 입니다. 오프라인에서 읽거나 태블릿에 담기 좋습니다.</p>'
               '<p><a href="assets/algorithms-polyglot.pdf">algorithms-polyglot.pdf 내려받기</a></p>'
               '</div></section>')
    return page(
        "해설 이북 — algorithms-polyglot",
        f"""
<div class="hero">
  <p class="eyebrow">book/chapters</p>
  <h1>해설 이북</h1>
  <p class="lede">이 프로젝트가 왜 이렇게 만들어졌는지를 여덟 장으로 엮은 한국어 해설서입니다.
  검증 방법론, 실제로 깨진 지점, 측정의 함정을 순서대로 다룹니다. 각 장은 브라우저에서 바로 읽힙니다.</p>
</div>
<section class="section">
  <h2>차례</h2>
  <div class="entries">{entries}</div>
</section>
{pdf}
""",
        active="book.html",
        description="여섯 언어 교차 검증 프로젝트의 방법론과 실패 기록을 여덟 장으로 엮은 한국어 이북. 전 장 웹에서 열람 가능.",
    )


def build_chapter(num, title, text, chapters) -> str:
    body = re.sub(r"^#\s+.*$", "", text, count=1, flags=re.MULTILINE)
    prev_html = next_html = ""
    for i, (n, t2, _) in enumerate(chapters):
        if n == num:
            if i > 0:
                p = chapters[i - 1]
                prev_html = f'<a href="book-ch{p[0]:02d}.html">← {p[0]:02d} {html.escape(p[1])}</a>'
            if i + 1 < len(chapters):
                nx = chapters[i + 1]
                next_html = f'<a href="book-ch{nx[0]:02d}.html">{nx[0]:02d} {html.escape(nx[1])} →</a>'
    return page(
        f"{num:02d} {title} — algorithms-polyglot",
        f"""
<div class="hero">
  <p class="eyebrow">해설 이북 &middot; {num:02d} / {len(chapters):02d}</p>
  <h1>{html.escape(title)}</h1>
</div>
<section class="section"><div class="prose wide">{md(body, heading_offset=1)}</div></section>
<nav class="booknav" aria-label="장 이동">{prev_html}<a href="book.html">차례</a>{next_html}</nav>
""",
        active="book.html",
        description=f"해설 이북 {num}장, {title}.",
    )


def build_problems(problems, meta) -> str:
    cards = []
    for i, p in enumerate(problems, 1):
        m = meta.get(p["id"], {})
        cards.append(
            f'<a class="entry" href="problem-{p["id"]}.html"><span class="n">{i:02d}</span>'
            f'<span><h3>{html.escape(m.get("title") or p["title"])} '
            f'<span class="tag">{html.escape(p["id"])}</span></h3>'
            f'<p><strong>{html.escape(m.get("technique", ""))}</strong> &mdash; '
            f'{html.escape(m.get("twist", ""))}</p></span></a>'
        )
    return page(
        "재출제 문제 8개 — algorithms-polyglot",
        f"""
<div class="hero">
  <p class="eyebrow">spec/PROBLEMS.md</p>
  <h1>재출제 문제 8개</h1>
  <p class="lede">기존 문제의 변수 이름과 배경만 갈아끼운 것은 재출제가 아닙니다.
  설정이 새롭고, 제약이 풀이를 바꾸고, 왜 여전히 통하는지 설명할 수 있어야 합니다.
  정답 코드가 교과서 버전과 한 줄도 다르지 않다면 비틀기가 실패한 것입니다.</p>
</div>
<section class="section">
  <h2>문제</h2>
  <div class="entries">{"".join(cards)}</div>
</section>
""",
        active="problems.html",
        description="코딩테스트 기법을 익히되 남의 지문을 베끼지 않고 새로 쓴 문제 8개.",
    )


def build_problem_page(p: dict, meta: dict) -> str:
    m = meta.get(p["id"], {})
    links = impl_links(p["id"])
    link_html = (
        '<p class="meta">구현: '
        + " · ".join(f'<a href="{u}">{html.escape(n)}</a>' for n, u in links)
        + "</p>"
        if links else ""
    )
    sections = [("문제", p["problem"]), ("해설", p["editorial"]), ("기법 계보", p["origin"])]
    body = []
    for title, text in sections:
        if not text.strip():
            continue
        # The source files each open with their own H1; the page already has one.
        text = re.sub(r"^#\s+.*$", "", text, count=1, flags=re.MULTILINE)
        body.append(
            f'<section class="section"><h2>{title}</h2>'
            f'<div class="prose wide">{md(text, heading_offset=1)}</div></section>'
        )
        if title == "해설":
            # The full solutions, right where the editorial ends. Reading prose
            # about an approach and reading the code that embodies it are two
            # different acts of understanding; the page carries both.
            body.append(
                f'<section class="section"><h2>정답 코드</h2>'
                f'<div class="prose"><p>여섯 언어의 실제 정답 구현입니다. 해설을 읽고 직접 짜 본 뒤 대조해 보세요.</p></div>'
                f'{code_tabs(p["id"])}</section>')
    return page(
        f'{m.get("title") or p["title"]} — algorithms-polyglot',
        f"""
<div class="hero">
  <p class="eyebrow">{html.escape(p["id"])} &middot; {html.escape(m.get("technique", ""))}</p>
  <h1>{html.escape(m.get("title") or p["title"])}</h1>
  <p class="lede">{html.escape(m.get("twist", ""))}</p>
  {link_html}
</div>
{"".join(body)}
<a class="backlink" href="problems.html">← 문제 목록</a>
""",
        active="problems.html",
        description=f'{m.get("title", p["id"])} - {m.get("technique", "")}. {m.get("twist", "")}',
    )


def build_bench(bench) -> str:
    if not bench:
        return page("벤치마크 — algorithms-polyglot",
                    '<div class="hero"><h1>벤치마크</h1><p class="lede">아직 결과 파일이 없습니다.</p></div>',
                    active="bench.html", description="벤치마크 결과")

    env = bench.get("environment", {})
    blocks = []
    seen: set[str] = set()
    for row in bench.get("results", []):
        algo = row["algo"]
        if algo in seen:
            continue
        seen.add(algo)
        # Largest case for this algorithm: constants show up once n stops being noise.
        cases = [r for r in bench["results"] if r["algo"] == algo]
        row = max(cases, key=lambda r: r["case"])
        pairs = [(l, d.get("relative")) for l, d in row["by_lang"].items() if d.get("relative")]
        if not pairs:
            continue
        worst = max(p[1] for p in pairs)
        bars = []
        for lang, rel in sorted(pairs, key=lambda x: x[1]):
            cls = "best" if rel == min(p[1] for p in pairs) else ("worst" if rel == worst else "")
            pct = max(1.0, rel / worst * 100)
            bars.append(
                f'<div class="bar {cls}"><span class="lang">{html.escape(LANG_LABEL.get(lang, lang))}</span>'
                f'<span class="track"><span class="fill" style="width:{pct:.1f}%"></span></span>'
                f'<span class="val">{rel:.2f}&times;</span></div>'
            )
        blocks.append(
            f'<div><h3><code>{html.escape(algo)}</code> '
            f'<span class="meta">{html.escape(row["case"])}</span></h3>{"".join(bars)}</div>'
        )

    startup = bench.get("startup_ns", {})
    su = "".join(
        f'<tr><td>{html.escape(LANG_LABEL.get(k, k))}</td>'
        f'<td class="num">{v / 1e6:.1f} ms</td></tr>'
        for k, v in sorted(startup.items(), key=lambda x: x[1])
    )
    return page(
        "벤치마크 — algorithms-polyglot",
        f"""
<div class="hero">
  <p class="eyebrow">bench/results/latest.json &middot; repeat {bench.get("repeat", "?")} &middot; warmup {bench.get("warmup", "?")}</p>
  <h1>상수를 잽니다</h1>
  <p class="lede">모든 구현이 같은 점근 복잡도를 지키므로 곡선의 모양은 설계상 같습니다.
  갈리는 것은 상수 - 할당, 경계 검사, 캐시 지역성, GC, JIT 워밍업 - 이고 그게 관찰 대상입니다.
  아래 막대는 알고리즘마다 가장 큰 입력에서 잰 상대값이며, 가장 빠른 언어가 1.00 입니다.</p>
</div>

<section class="section">
  <h2>읽는 법</h2>
  <div class="prose">
    <p>중앙값을 씁니다. 평균이 아닙니다. GC 일시정지 한 번이 평균은 흔들고 중앙값은 흔들지 않습니다.</p>
    <p>워밍업 라운드를 실행한 뒤 버립니다. 없으면 JVM 이 JIT 중간 상태로 측정돼 실제보다 몇 배 느리게
    보이고, 그것은 측정 오류를 언어 특성으로 발표하는 일이 됩니다.</p>
    <p>프로세스 기동 시간은 따로 잽니다. 실재하는 비용이지만 알고리즘의 비용은 아닙니다.</p>
  </div>
</section>

<section class="section">
  <h2>알고리즘별 상대 실행시간</h2>
  <div class="cols">{"".join(blocks)}</div>
</section>

<section class="section">
  <h2>프로세스 기동 시간</h2>
  <div class="tablewrap"><table>
    <thead><tr><th>언어</th><th class="num">기동</th></tr></thead>
    <tbody>{su}</tbody>
  </table></div>
</section>

<section class="section">
  <h2>측정 환경</h2>
  <div class="tablewrap"><table><tbody>
  {"".join(f"<tr><td>{html.escape(k)}</td><td><code>{html.escape(str(v))}</code></td></tr>" for k, v in env.items())}
  </tbody></table></div>
</section>
""",
        active="bench.html",
        description="여섯 언어의 상대 실행시간, 프로세스 기동 시간, 측정 환경. 언어 순위표가 아니라 상수의 기록.",
    )


def build_doc_page(title, eyebrow, lede, source_md, active, description) -> str:
    body = re.sub(r"^#\s+.*$", "", source_md, count=1, flags=re.MULTILINE)
    return page(
        f"{title} — algorithms-polyglot",
        f"""
<div class="hero">
  <p class="eyebrow">{html.escape(eyebrow)}</p>
  <h1>{html.escape(title)}</h1>
  <p class="lede">{html.escape(lede)}</p>
</div>
<section class="section"><div class="prose wide">{md(body)}</div></section>
""",
        active=active,
        description=description,
    )


def count_broke() -> list[tuple[str, int]]:
    """Read the tally table at the end of what-broke.md rather than restating it."""
    text = (ROOT / "docs" / "what-broke.md").read_text("utf-8")
    out = []
    for line in text.split("\n"):
        m = re.match(r"^\|\s*([^|]+?)\s*\|\s*\*{0,2}(\d+)\*{0,2}\s*\|\s*$", line)
        if m and "발견 경로" not in m.group(1) and "---" not in m.group(1):
            out.append((m.group(1), int(m.group(2))))
    return out


# -------------------------------------------------------------------- main --

def build(dest: Path) -> list[str]:
    algos = load_algorithms()
    tiers = load_tiers()
    schemas = load_schemas()
    bench = load_bench()
    problems = load_problems()
    pmeta = load_problem_meta()
    broke = count_broke()
    notes = load_notes(algos)
    chapters = load_chapters()

    dest.mkdir(parents=True, exist_ok=True)
    (dest / "assets").mkdir(exist_ok=True)
    for f in ASSETS.iterdir():
        shutil.copy2(f, dest / "assets" / f.name)
    book = ROOT / "book" / "ebook.pdf"
    if book.exists():
        shutil.copy2(book, dest / "assets" / "algorithms-polyglot.pdf")
    stage = ROOT / "assets_edu_stage"
    if stage.is_dir():
        (dest / "assets" / "edu").mkdir(exist_ok=True)
        for f in stage.iterdir():
            shutil.copy2(f, dest / "assets" / "edu" / f.name)

    written = []

    def w(name: str, content: str) -> None:
        (dest / name).write_text(content, encoding="utf-8")
        written.append(name)

    w("index.html", build_index(algos, problems, bench, broke))
    w("algorithms.html", build_algorithms(algos, tiers, schemas, bench))
    for a in algos:
        w(f"algo-{a['id']}.html", build_algo_page(a, notes[a["id"]], tiers, schemas, problems, pmeta))
    w("problems.html", build_problems(problems, pmeta))
    for p in problems:
        w(f"problem-{p['id']}.html", build_problem_page(p, pmeta))
    w("book.html", build_book(chapters))
    for num, title, text in chapters:
        w(f"book-ch{num:02d}.html", build_chapter(num, title, text, chapters))
    w("bench.html", build_bench(bench))
    w("what-broke.html", build_doc_page(
        "무엇이 실제로 깨졌는가", "docs/what-broke.md",
        "성공담이 아니라 실패의 목록입니다. 각 항목은 실제로 게이트에 걸린 것만 적었습니다.",
        (ROOT / "docs" / "what-broke.md").read_text("utf-8"),
        "what-broke.html",
        "여섯 구현이 갈린 지점 전부의 기록. 컴파일러가 잡은 것은 하나도 없습니다."))
    w("spec.html", build_doc_page(
        "실행 계약", "spec/CONTRACT.md",
        "계약이 없으면 여섯 구현은 조금씩 다른 문제를 풀기 시작하고, 그때 나온 벤치마크 숫자는 알고리즘이 아니라 각자의 I/O 를 잰 것이 됩니다.",
        (ROOT / "spec" / "CONTRACT.md").read_text("utf-8"),
        "spec.html",
        "여섯 구현이 동일한 CLI 와 입출력, 계측 구간을 갖게 하는 규약."))
    w("interview.html", build_doc_page(
        "인터뷰 출제 빈도와 갭", "docs/interview-frequency.md",
        "26개가 커버하지 못하는 고빈도 기법 목록이 매핑만큼 중요합니다.",
        (ROOT / "docs" / "interview-frequency.md").read_text("utf-8"),
        "algorithms.html",
        "26개 알고리즘과 실제 코딩 인터뷰 출제 빈도의 대응, 그리고 빠져 있는 기법들."))
    w("schemas.html", build_doc_page(
        "알고리즘별 스키마", "spec/SCHEMAS.md",
        "애매하게 남겨두면 여섯 개가 여섯 가지로 풉니다. 애매한 자리는 전부 타이브레이크를 명시했습니다.",
        (ROOT / "spec" / "SCHEMAS.md").read_text("utf-8"),
        "spec.html",
        "26개 알고리즘 각각의 입출력 스키마와 타이브레이크 규칙."))
    return written


def check(dest: Path, written: list[str]) -> int:
    """The failures this generator can plausibly introduce, checked here."""
    problems = 0
    hrefs: set[str] = set()
    for name in written:
        text = (dest / name).read_text("utf-8")
        if "<h1" not in text:
            print(f"NO H1  {name}", file=sys.stderr); problems += 1
        if text.count("<h1") > 1:
            print(f"MULTI H1  {name}", file=sys.stderr); problems += 1
        # An unrendered table pipe or heading marker means mdlite silently gave up.
        body = text.split('<main id="main">')[-1]
        for marker in ("\n| ", "\n### ", "\n## "):
            if marker in body:
                print(f"UNRENDERED MARKDOWN {marker!r} in {name}", file=sys.stderr)
                problems += 1
                break
        # An attribute value that swallowed a tag. This is the exact failure that got
        # past the first version of this checker: the page still parsed, still had one
        # H1, still linked correctly, and four stat blocks silently became plain text.
        for bad in re.findall(r'\s(?:class|id|href|src)="[^"\n]*[<>][^"\n]*"', text):
            print(f"UNCLOSED ATTRIBUTE {bad[:60]!r} in {name}", file=sys.stderr)
            problems += 1
        hrefs |= set(re.findall(r'href="([^"#:]+\.html)"', text))
    for h in sorted(hrefs):
        if not (dest / h).exists():
            print(f"DEAD LINK -> {h}", file=sys.stderr); problems += 1

    # The redesign's promise: every algorithm page carries all three of
    # explanation, code, and practice. Counted here so a regression in any one
    # loader turns into a named failure instead of a quietly thinner page.
    algo_ids = [a["id"] for a in load_algorithms()]
    for ident in algo_ids:
        name = f"algo-{ident}.html"
        if name not in written:
            print(f"MISSING ALGO PAGE {name}", file=sys.stderr); problems += 1
            continue
        text = (dest / name).read_text("utf-8")
        for needle, label in [(">해설<", "해설"), ('role="tab"', "코드 탭"),
                              (">직접 풀어보기<", "풀어보기"), (">입출력 계약<", "스키마")]:
            if needle not in text:
                print(f"{name}: {label} section missing", file=sys.stderr); problems += 1
        ntabs = text.count('role="tab" ')
        if ntabs != 6:
            print(f"{name}: {ntabs} language tabs (want 6)", file=sys.stderr); problems += 1
    for name in written:
        if name.startswith("problem-p-"):
            text = (dest / name).read_text("utf-8")
            if ">정답 코드<" not in text or text.count('role="tab" ') != 6:
                print(f"{name}: solution code tabs missing/short", file=sys.stderr); problems += 1
    stage = ROOT / "assets_edu_stage"
    if stage.is_dir():
        for f in sorted(stage.glob("*-kids.mp4")):
            ident = f.name[: -len("-kids.mp4")]
            page_name = f"algo-{ident}.html"
            if page_name in written:
                text2 = (dest / page_name).read_text("utf-8")
                if ">영상으로 보기<" not in text2 or f"assets/edu/{ident}-kids.mp4" not in text2:
                    print(f"{page_name}: edu video staged but not rendered", file=sys.stderr)
                    problems += 1

    nch = sum(1 for n in written if re.match(r"book-ch\d+\.html$", n))
    if nch != 8:
        print(f"book chapters rendered: {nch} (want 8)", file=sys.stderr); problems += 1

    print(f"pages: {len(written)}, internal links: {len(hrefs)}, problems: {problems}")
    return problems


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--check", action="store_true",
                    help="build into a temp dir and verify; write nothing to site/")
    ap.add_argument("--out", default=str(ROOT / "site"))
    args = ap.parse_args()

    if args.check:
        with tempfile.TemporaryDirectory() as tmp:
            d = Path(tmp)
            return 1 if check(d, build(d)) else 0

    dest = Path(args.out)
    written = build(dest)
    rc = check(dest, written)
    print(f"wrote {dest}")
    return 1 if rc else 0


if __name__ == "__main__":
    raise SystemExit(main())
