"""Re-authored problems (p-signal-decay .. p-ledger-merge) — spec/problem-schemas.md.

Each function follows the same shape as the 26-algorithm modules: validate `payload`
into plain tuples/lists, call a private `_snake_case` implementation, return the
normalized output dict. See spec/PROBLEMS.md for the technique/twist behind each.
"""

from __future__ import annotations

import heapq
from typing import Any

from .common import as_dict, as_int, as_list, as_str, int_list, require

# ---------------------------------------------------------------------------
# p-signal-decay — divide & conquer counting (mergesort base)
# ---------------------------------------------------------------------------


def p_signal_decay(payload: dict[str, Any]) -> dict[str, Any]:
    d = as_dict(payload, "input must be an object")
    strength = int_list(d.get("strength"), "input.strength must be a list of ints")
    for s in strength:
        require(s >= 0, "input.strength values must be >= 0")
    return {"pairs": _signal_decay(strength)}


def _signal_decay(a: list[int]) -> int:
    n = len(a)
    if n <= 1:
        return 0
    a = a[:]  # the buffer-swap loop below writes back into `a` on odd levels;
    # copy first so the caller's list is never mutated (mirrors sorting._mergesort).
    buf = a[:]
    total = 0
    width = 1
    while width < n:
        for start in range(0, n, 2 * width):
            mid = min(start + width, n)
            end = min(start + 2 * width, n)
            if mid < end:
                total += _count_decay_pairs(a, start, mid, end)
            _merge_ascending(a, buf, start, mid, end)
        a, buf = buf, a
        width *= 2
    return total


def _count_decay_pairs(a: list[int], start: int, mid: int, end: int) -> int:
    """a[start:mid) and a[mid:end) are each already sorted ascending (from the
    previous merge level). Counts pairs (i, j) with start<=i<mid<=j<end and
    a[i] >= 2*a[j]. Done as its own pass BEFORE merging (see problem.md's trap:
    the comparison a merge needs, L[a] > R[b], cannot double as this test).

    `pos` only ever advances: as j increases, a[j] is non-decreasing, so the
    threshold 2*a[j] is non-decreasing, so the first left index >= threshold is
    non-decreasing too — the same monotonic two-pointer shape as counting
    inversions, just with a different comparison.
    """
    count = 0
    pos = start
    for j in range(mid, end):
        threshold = 2 * a[j]
        while pos < mid and a[pos] < threshold:
            pos += 1
        count += mid - pos
    return count


def _merge_ascending(src: list[int], dst: list[int], start: int, mid: int, end: int) -> None:
    i, j, k = start, mid, start
    while i < mid and j < end:
        if src[i] <= src[j]:
            dst[k] = src[i]
            i += 1
        else:
            dst[k] = src[j]
            j += 1
        k += 1
    while i < mid:
        dst[k] = src[i]
        i += 1
        k += 1
    while j < end:
        dst[k] = src[j]
        j += 1
        k += 1


# ---------------------------------------------------------------------------
# p-kiln-schedule — interval greedy with a per-transition cooldown
# ---------------------------------------------------------------------------


def p_kiln_schedule(payload: dict[str, Any]) -> dict[str, Any]:
    d = as_dict(payload, "input must be an object")
    raw = as_list(d.get("jobs"), "input.jobs must be a list")
    jobs: list[tuple[int, int]] = []
    for item in raw:
        pair = as_list(item, "each job must be [start, end]")
        require(len(pair) == 2, "each job must have exactly 2 elements")
        s = as_int(pair[0], "start must be an int")
        e = as_int(pair[1], "end must be an int")
        require(s < e, "job start must be < end")
        jobs.append((s, e))
    cooldown = as_int(d.get("cooldown"), "input.cooldown must be an int")
    require(cooldown >= 0, "input.cooldown must be >= 0")
    count, chosen = _kiln_schedule(jobs, cooldown)
    return {"count": count, "chosen": chosen}


def _kiln_schedule(jobs: list[tuple[int, int]], cooldown: int) -> tuple[int, list[int]]:
    # End ascending, then start ascending, then index ascending: the exchange
    # argument in problem.md only goes through with this exact ordering — sorting
    # by end alone leaves same-end jobs in language-dependent order.
    order = sorted(range(len(jobs)), key=lambda i: (jobs[i][1], jobs[i][0], i))
    chosen: list[int] = []
    last_end: int | None = None
    for i in order:
        start, end = jobs[i]
        if last_end is None or start >= last_end + cooldown:
            chosen.append(i)
            last_end = end
    chosen.sort()
    return len(chosen), chosen


# ---------------------------------------------------------------------------
# p-transfer-fare — Dijkstra over (vertex, last-line-ridden) states
# ---------------------------------------------------------------------------


def p_transfer_fare(payload: dict[str, Any]) -> dict[str, Any]:
    d = as_dict(payload, "input must be an object")
    n = as_int(d.get("n"), "input.n must be an int")
    require(n >= 2, "input.n must be >= 2")
    raw_edges = as_list(d.get("edges"), "input.edges must be a list")
    edges: list[tuple[int, int, int, int]] = []
    for item in raw_edges:
        e = as_list(item, "each edge must be [u, v, line, cost]")
        require(len(e) == 4, "each edge must have exactly 4 elements")
        u = as_int(e[0], "edge.u must be an int")
        v = as_int(e[1], "edge.v must be an int")
        line = as_int(e[2], "edge.line must be an int")
        cost = as_int(e[3], "edge.cost must be an int")
        require(0 <= u < n and 0 <= v < n, "edge endpoint out of range")
        require(cost >= 0, "edge.cost must be >= 0")
        edges.append((u, v, line, cost))
    transfer = as_int(d.get("transfer"), "input.transfer must be an int")
    require(transfer >= 0, "input.transfer must be >= 0")
    source = as_int(d.get("source"), "input.source must be an int")
    target = as_int(d.get("target"), "input.target must be an int")
    require(0 <= source < n and 0 <= target < n, "source/target out of range")
    return {"cost": _transfer_fare(n, edges, transfer, source, target)}


def _transfer_fare(n: int, edges: list[tuple[int, int, int, int]], transfer: int,
                    source: int, target: int) -> int:
    # adjacency keyed by vertex; each entry is (neighbor, line, cost). Undirected,
    # so both directions of every edge are added.
    adj: list[list[tuple[int, int, int]]] = [[] for _ in range(n)]
    for u, v, line, cost in edges:
        adj[u].append((v, line, cost))
        adj[v].append((u, line, cost))

    # State = (vertex, last line ridden). `None` is the "no line yet" sentinel —
    # it is a Python object distinct from every int line id by construction, so
    # unlike an in-band sentinel value it can never collide with a real line
    # (problem.md's named trap).
    best: dict[tuple[int, int | None], int] = {(source, None): 0}
    heap: list[tuple[int, int, int | None]] = [(0, source, None)]
    while heap:
        popped: tuple[int, int, int | None] = heapq.heappop(heap)
        dist, u, cur_line = popped
        if best.get((u, cur_line)) != dist:
            continue  # stale heap entry, a cheaper one was already finalized
        if u == target:
            # Dijkstra pops states in non-decreasing distance order, so the first
            # popped state at `target` — regardless of which line it arrived on —
            # is the minimum over ALL of target's states.
            return dist
        for v, edge_line, cost in adj[u]:
            extra = 0 if (cur_line is None or edge_line == cur_line) else transfer
            nd = dist + cost + extra
            key = (v, edge_line)
            if nd < best.get(key, nd + 1):
                best[key] = nd
                heapq.heappush(heap, (nd, v, edge_line))
    return -1


# ---------------------------------------------------------------------------
# p-typeset-lines — partition DP, last line free
# ---------------------------------------------------------------------------


def p_typeset_lines(payload: dict[str, Any]) -> dict[str, Any]:
    d = as_dict(payload, "input must be an object")
    widths = int_list(d.get("widths"), "input.widths must be a list of ints")
    line_width = as_int(d.get("line_width"), "input.line_width must be an int")
    require(line_width > 0, "input.line_width must be > 0")
    for w in widths:
        require(0 < w <= line_width, "each width must be in (0, line_width]")
    cost, breaks = _typeset_lines(widths, line_width)
    return {"cost": cost, "breaks": breaks}


def _typeset_lines(widths: list[int], line_width: int) -> tuple[int, list[int]]:
    n = len(widths)
    if n == 0:
        return 0, []
    best = [0] * (n + 1)
    nxt = [-1] * (n + 1)
    for i in range(n - 1, -1, -1):
        total_width = 0
        best_here: int | None = None
        best_j = -1
        for j in range(i + 1, n + 1):
            total_width += widths[j - 1]
            used = total_width + (j - i - 1)  # words plus the spaces between them
            if used > line_width:
                break
            slack = line_width - used
            line_cost = 0 if j == n else slack * slack * slack
            candidate = line_cost + best[j]
            # Strict `<`, scanning j ascending: the FIRST (smallest) j reaching the
            # minimum wins and is never displaced by an equally-good larger j. This
            # is what makes `breaks` lexicographically smallest (problem.md's trap:
            # `<=` would let the largest tied j win instead).
            if best_here is None or candidate < best_here:
                best_here = candidate
                best_j = j
        # A word never exceeds line_width on its own (input constraint), so a
        # solution from i always exists; best_here is never None here.
        best[i] = best_here if best_here is not None else 0
        nxt[i] = best_j
    breaks: list[int] = []
    i = 0
    while i < n:
        breaks.append(i)
        i = nxt[i]
    return best[0], breaks


# ---------------------------------------------------------------------------
# p-warehouse-pack — group knapsack, one item per category
# ---------------------------------------------------------------------------


def p_warehouse_pack(payload: dict[str, Any]) -> dict[str, Any]:
    d = as_dict(payload, "input must be an object")
    raw_items = as_list(d.get("items"), "input.items must be a list")
    items: list[tuple[int, int, int]] = []
    for item in raw_items:
        triple = as_list(item, "each item must be [weight, value, category]")
        require(len(triple) == 3, "each item must have exactly 3 elements")
        w = as_int(triple[0], "weight must be an int")
        v = as_int(triple[1], "value must be an int")
        c = as_int(triple[2], "category must be an int")
        require(w >= 1, "weight must be >= 1")
        require(v >= 0, "value must be >= 0")
        require(c >= 0, "category must be >= 0")
        items.append((w, v, c))
    capacity = as_int(d.get("capacity"), "input.capacity must be an int")
    require(capacity >= 0, "input.capacity must be >= 0")
    value, chosen = _warehouse_pack(items, capacity)
    return {"value": value, "chosen": chosen}


def _group_knapsack_value(items: list[tuple[int, int, int]], capacity: int) -> int:
    """Max value for a group-knapsack subproblem (arbitrary items, category order
    does not matter for the VALUE — only for reconstruction, see below). Groups
    items by category and processes each category as one block, reading updates
    from the snapshot of `row` *before* this category was folded in — the exact
    "prev" technique from problem.md. This is the part a plain per-item 0/1
    recurrence gets wrong: two items sharing a category could otherwise both end
    up counted (verified false — see verification notes in the final report).
    """
    by_category: dict[int, list[tuple[int, int]]] = {}
    for w, v, cat in items:
        by_category.setdefault(cat, []).append((w, v))
    row = [0] * (capacity + 1)
    for members in by_category.values():
        prev = row
        row = list(prev)
        for wt, val in members:
            for w in range(wt, capacity + 1):
                cand = prev[w - wt] + val
                if cand > row[w]:
                    row[w] = cand
    return row[capacity]


def _fold_category(members: list[tuple[int, int]], base: list[int], capacity: int) -> list[int]:
    """One "prev" step: `result[w] = max(base[w], best single member fitting w
    combined with base[w-weight])`. This is `f_t` from the module docstring's
    algebra — folding exactly one category's block on top of an existing array,
    reusable both for building the full suffix chain and for the leave-one-out
    recomposition below."""
    row = list(base)
    for w in range(capacity + 1):
        top = row[w]
        for wt, val in members:
            if wt <= w:
                cand = val + base[w - wt]
                if cand > top:
                    top = cand
        row[w] = top
    return row


def _restricted_suffix_by_category(
    items: list[tuple[int, int, int]], start: int, capacity: int, used_categories: set[int]
) -> tuple[list[list[int]], dict[int, int], list[int], dict[int, list[int]]]:
    """Suffix DP `best[t][w]` = max value using items[start:] whose category is
    not already in `used_categories` (permanently spent by an earlier
    inclusion), restricted further to categories at canonical positions >= t,
    canonical order = ascending LAST occurrence *within this slice*. Also
    returns {category: canonical index}, the canonical category list, and the
    category -> member-index map, so a caller can compute "value excluding
    exactly one more category" (see `_value_excluding_category` — NOT simply
    `best[idx+1]`, which excludes every category canonically at-or-before idx
    too, not just the one at idx).

    Rebuilt fresh (`start` grows, or `used_categories` grows) each time
    reconstruction commits to an inclusion; see `_warehouse_pack` for why a
    single global category order cannot serve every raw-index decision point (a
    category ordered "before" the one just used, by whatever fixed canonical
    order, might still have occurrences strictly after the current position and
    must remain visible). `used_categories` must be excluded here too — a
    freshly rebuilt table that only knows about the *current* item's own
    category would still let an EARLIER, already-spent category resurface via
    one of its own later occurrences within this slice.
    """
    by_category: dict[int, list[int]] = {}
    last_occurrence: dict[int, int] = {}
    for idx in range(start, len(items)):
        cat = items[idx][2]
        if cat in used_categories:
            continue
        by_category.setdefault(cat, []).append(idx)
        last_occurrence[cat] = idx
    categories = sorted(last_occurrence, key=lambda c: last_occurrence[c])
    cat_index = {c: t for t, c in enumerate(categories)}
    k = len(categories)
    best: list[list[int]] = [[0] * (capacity + 1) for _ in range(k + 1)]
    for t in range(k - 1, -1, -1):
        members = [(items[i][0], items[i][1]) for i in by_category[categories[t]]]
        best[t] = _fold_category(members, best[t + 1], capacity)
    return best, cat_index, categories, by_category


def _value_excluding_category(
    items: list[tuple[int, int, int]],
    table: list[list[int]],
    categories: list[int],
    by_category: dict[int, list[int]],
    idx: int,
    capacity: int,
) -> list[int]:
    """Value achievable using every category in `categories` EXCEPT the one at
    canonical position `idx` — i.e. `f_0(f_1(...f_{idx-1}(table[idx+1])...))`,
    recomposing only the categories canonically before `idx` back on top of
    `table[idx+1]` (which already excludes idx and everything canonically after
    it). `table[idx]` itself is NOT what we want: by construction it *includes*
    category idx, and jumping straight to `table[idx+1]` would incorrectly drop
    every canonically-earlier category too, not just idx (the bug this function
    replaces — confirmed by brute force, see the final report)."""
    arr = table[idx + 1]
    for t in range(idx - 1, -1, -1):
        members = [(items[i][0], items[i][1]) for i in by_category[categories[t]]]
        arr = _fold_category(members, arr, capacity)
    return arr


def _warehouse_pack(items: list[tuple[int, int, int]], capacity: int) -> tuple[int, list[int]]:
    n = len(items)
    if n == 0:
        return 0, []
    value = _group_knapsack_value(items, capacity)

    # Forward reconstruction over RAW index order (the tie-break this problem
    # actually needs: prefer the smallest original index whenever including it
    # still leaves an optimal completion). A single category-block canonical
    # order applied once is NOT sufficient here — unlike plain 0/1 knapsack,
    # "categories before the current one in canonical order" can still have
    # undecided occurrences strictly after the current raw position, so the
    # suffix relevant to a raw-index decision must be recomputed, restricted to
    # "items after the current position", every time an inclusion changes what's
    # available.
    chosen: list[int] = []
    remaining = capacity
    target = value
    used_categories: set[int] = set()
    table, cat_index, categories, by_category = _restricted_suffix_by_category(
        items, 0, capacity, used_categories)
    table_start = 0
    for i in range(n):
        wt, val, cat = items[i]
        if cat in used_categories or wt > remaining:
            continue
        if table_start != i:
            table, cat_index, categories, by_category = _restricted_suffix_by_category(
                items, i, capacity, used_categories)
            table_start = i
        idx = cat_index[cat]  # item i itself is in items[i:], so cat is always present
        rest = _value_excluding_category(items, table, categories, by_category, idx,
                                          capacity)[remaining - wt]
        if val + rest == target:
            chosen.append(i)
            used_categories.add(cat)
            remaining -= wt
            target = rest
    chosen.sort()
    return value, chosen


# ---------------------------------------------------------------------------
# p-ribbon-cut — binary search on the answer
# ---------------------------------------------------------------------------


def p_ribbon_cut(payload: dict[str, Any]) -> dict[str, Any]:
    d = as_dict(payload, "input must be an object")
    ribbons = int_list(d.get("ribbons"), "input.ribbons must be a list of ints")
    require(len(ribbons) >= 1, "input.ribbons must be non-empty")
    for r in ribbons:
        require(r >= 1, "each ribbon length must be >= 1")
    pieces = as_int(d.get("pieces"), "input.pieces must be an int")
    require(pieces >= 1, "input.pieces must be >= 1")
    return {"length": _ribbon_cut(ribbons, pieces)}


def _feasible_piece_count(ribbons: list[int], length: int, pieces: int) -> bool:
    total = 0
    for r in ribbons:
        total += r // length
        if total >= pieces:  # early exit — the exact sum can reach ~1e14
            return True
    return total >= pieces


def _ribbon_cut(ribbons: list[int], pieces: int) -> int:
    lo, hi = 1, max(ribbons)
    if not _feasible_piece_count(ribbons, lo, pieces):
        return 0
    best = 0
    while lo <= hi:
        mid = (lo + hi) // 2
        if _feasible_piece_count(ribbons, mid, pieces):
            best = mid
            lo = mid + 1
        else:
            hi = mid - 1
    return best


# ---------------------------------------------------------------------------
# p-tower-shadow — monotonic stack, strict "taller" only
# ---------------------------------------------------------------------------


def p_tower_shadow(payload: dict[str, Any]) -> dict[str, Any]:
    d = as_dict(payload, "input must be an object")
    heights = int_list(d.get("heights"), "input.heights must be a list of ints")
    for h in heights:
        require(h >= 0, "input.heights values must be >= 0")
    return {"blocked": _tower_shadow(heights)}


def _tower_shadow(heights: list[int]) -> list[int]:
    n = len(heights)
    blocked = [0] * n
    stack: list[int] = []  # indices, heights strictly increasing bottom-to-top
    for i in range(n - 1, -1, -1):
        # Pop everything <= current height: an equal height must NOT count as a
        # blocker (problem.md's trap), so it is discarded here just like anything
        # shorter, leaving only a strictly taller candidate on top (if any).
        while stack and heights[stack[-1]] <= heights[i]:
            stack.pop()
        blocked[i] = (stack[-1] - i) if stack else 0
        stack.append(i)
    return blocked


# ---------------------------------------------------------------------------
# p-ledger-merge — union-find, iterative `find`
# ---------------------------------------------------------------------------


def p_ledger_merge(payload: dict[str, Any]) -> dict[str, Any]:
    d = as_dict(payload, "input must be an object")
    raw_aliases = as_list(d.get("aliases"), "input.aliases must be a list")
    aliases = [as_str(a, "each alias must be a string") for a in raw_aliases]
    require(len(set(aliases)) == len(aliases), "aliases must be unique")
    raw_links = as_list(d.get("links"), "input.links must be a list")
    links: list[tuple[int, int]] = []
    for item in raw_links:
        pair = as_list(item, "each link must be [a, b]")
        require(len(pair) == 2, "each link must have exactly 2 elements")
        a = as_int(pair[0], "link.a must be an int")
        b = as_int(pair[1], "link.b must be an int")
        require(0 <= a < len(aliases) and 0 <= b < len(aliases), "link index out of range")
        links.append((a, b))
    return {"groups": _ledger_merge(aliases, links)}


def _ledger_merge(aliases: list[str], links: list[tuple[int, int]]) -> list[list[str]]:
    n = len(aliases)
    parent = list(range(n))
    rank = [0] * n

    def find(x: int) -> int:
        # Iterative with path halving: a 50000-long chain of links (0-1, 1-2, ...)
        # would blow the recursion stack (problem.md's named trap) if this were
        # written recursively without an accompanying rank/size union.
        root = x
        while parent[root] != root:
            root = parent[root]
        while parent[x] != root:
            parent[x], x = root, parent[x]
        return root

    def union(a: int, b: int) -> None:
        ra, rb = find(a), find(b)
        if ra == rb:
            return
        if rank[ra] < rank[rb]:
            ra, rb = rb, ra
        parent[rb] = ra
        if rank[ra] == rank[rb]:
            rank[ra] += 1

    for a, b in links:
        union(a, b)

    groups_by_root: dict[int, list[str]] = {}
    for i in range(n):
        groups_by_root.setdefault(find(i), []).append(aliases[i])

    groups = list(groups_by_root.values())
    for members in groups:
        members.sort()
    # Output order is a presentation concern, not something the union-find
    # structure should dictate (problem.md: "대표는 알고리즘이 정하게 두고, 출력
    # 단계에서 정렬하라") — sort groups by their own smallest alias afterward.
    groups.sort(key=lambda g: g[0])
    return groups
