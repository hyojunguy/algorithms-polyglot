"""A small Markdown subset renderer, vendored on purpose.

The site has to build from a clean checkout with nothing but the standard library,
the same way `gen_vectors.py` and `conformance.py` do. Pulling in a Markdown package
for six documents would make the site the only part of the repo that needs pip, and
the documents use a narrow subset anyway: headings, fenced code, tables, lists,
blockquotes, rules, and inline emphasis/code/links.

What it deliberately does NOT do: nested lists, reference links, HTML passthrough,
footnotes. If a document starts needing those, the honest fix is to change the
document, not to grow this into a Markdown engine.
"""
from __future__ import annotations

import html
import re

_INLINE_CODE = re.compile(r"`([^`]+)`")
_BOLD = re.compile(r"\*\*([^*]+)\*\*")
_LINK = re.compile(r"\[([^\]]+)\]\(([^)]+)\)")
# Italic last and only between word boundaries, so `O(n*log n)` and `a * b` survive.
_ITALIC = re.compile(r"(?<![\w*])\*([^*\n]+)\*(?![\w*])")


def inline(text: str) -> str:
    """Escape first, then re-introduce markup. Never the other way round."""
    out = html.escape(text, quote=False)
    # Code spans are protected from the other rules by being swapped for a sentinel:
    # `**` inside a code span is literal, and a link inside one is not a link.
    spans: list[str] = []

    def _stash(m: re.Match[str]) -> str:
        spans.append(m.group(1))
        return f"\x00{len(spans) - 1}\x00"

    out = _INLINE_CODE.sub(_stash, out)
    out = _LINK.sub(lambda m: f'<a href="{m.group(2)}">{m.group(1)}</a>', out)
    out = _BOLD.sub(r"<strong>\1</strong>", out)
    out = _ITALIC.sub(r"<em>\1</em>", out)
    for i, code in enumerate(spans):
        out = out.replace(f"\x00{i}\x00", f"<code>{code}</code>")
    return out


def _slugify(text: str) -> str:
    s = re.sub(r"[`*_\[\]()]", "", text).strip().lower()
    s = re.sub(r"[^\w가-힣-]+", "-", s)
    return s.strip("-") or "section"


def render(md: str, *, heading_offset: int = 0, collect: list | None = None) -> str:
    """Markdown subset -> HTML. `collect` receives (level, text, anchor) for a TOC."""
    lines = md.replace("\r\n", "\n").split("\n")
    out: list[str] = []
    i = 0
    n = len(lines)

    while i < n:
        line = lines[i]

        # fenced code
        if line.startswith("```"):
            lang = line[3:].strip()
            body: list[str] = []
            i += 1
            while i < n and not lines[i].startswith("```"):
                body.append(lines[i])
                i += 1
            i += 1
            cls = f' class="lang-{html.escape(lang)}"' if lang else ""
            out.append(
                f"<pre{cls}><code>{html.escape(chr(10).join(body))}</code></pre>"
            )
            continue

        if not line.strip():
            i += 1
            continue

        if re.fullmatch(r"-{3,}|\*{3,}", line.strip()):
            out.append("<hr>")
            i += 1
            continue

        m = re.match(r"^(#{1,6})\s+(.*)$", line)
        if m:
            level = min(6, len(m.group(1)) + heading_offset)
            text = m.group(2).strip()
            anchor = _slugify(text)
            if collect is not None:
                collect.append((len(m.group(1)), text, anchor))
            out.append(f'<h{level} id="{anchor}">{inline(text)}</h{level}>')
            i += 1
            continue

        # table: a header row followed by a separator row
        if line.lstrip().startswith("|") and i + 1 < n and re.match(
            r"^\s*\|[\s:|-]+\|\s*$", lines[i + 1]
        ):
            head = _cells(line)
            i += 2
            rows = []
            while i < n and lines[i].lstrip().startswith("|"):
                rows.append(_cells(lines[i]))
                i += 1
            out.append(_table(head, rows))
            continue

        if line.lstrip().startswith(">"):
            body = []
            while i < n and lines[i].lstrip().startswith(">"):
                body.append(lines[i].lstrip()[1:].lstrip())
                i += 1
            out.append(f"<blockquote><p>{inline(' '.join(body))}</p></blockquote>")
            continue

        m = re.match(r"^\s*([-*+])\s+(.*)$", line)
        if m:
            items = []
            while i < n:
                mm = re.match(r"^\s*([-*+])\s+(.*)$", lines[i])
                if not mm:
                    break
                items.append(mm.group(2))
                i += 1
            out.append(
                "<ul>" + "".join(f"<li>{inline(x)}</li>" for x in items) + "</ul>"
            )
            continue

        m = re.match(r"^\s*\d+[.)]\s+(.*)$", line)
        if m:
            items = []
            while i < n:
                mm = re.match(r"^\s*\d+[.)]\s+(.*)$", lines[i])
                if not mm:
                    break
                items.append(mm.group(1))
                i += 1
            out.append(
                "<ol>" + "".join(f"<li>{inline(x)}</li>" for x in items) + "</ol>"
            )
            continue

        # paragraph: consume until a blank line or a line that starts a new block
        para = []
        while i < n and lines[i].strip() and not _starts_block(lines[i]):
            para.append(lines[i].strip())
            i += 1
        if para:
            out.append(f"<p>{inline(' '.join(para))}</p>")
        else:  # a block starter we did not consume; avoid an infinite loop
            i += 1

    return "\n".join(out)


def _starts_block(line: str) -> bool:
    s = line.lstrip()
    return (
        s.startswith(("```", "#", ">", "|"))
        or re.match(r"^([-*+])\s+", s) is not None
        or re.match(r"^\d+[.)]\s+", s) is not None
        or re.fullmatch(r"-{3,}|\*{3,}", line.strip()) is not None
    )


def _cells(row: str) -> list[str]:
    return [c.strip() for c in row.strip().strip("|").split("|")]


def _table(head: list[str], rows: list[list[str]]) -> str:
    th = "".join(f"<th>{inline(c)}</th>" for c in head)
    body = []
    for r in rows:
        # Pad or trim so a ragged row cannot shift every following column.
        r = (r + [""] * len(head))[: len(head)]
        body.append("<tr>" + "".join(f"<td>{inline(c)}</td>" for c in r) + "</tr>")
    return (
        '<div class="tablewrap"><table><thead><tr>'
        + th
        + "</tr></thead><tbody>"
        + "".join(body)
        + "</tbody></table></div>"
    )
