"""lis, edit-distance, lcs, matrix-chain, knapsack-01, subset-sum-dp.

spec/SCHEMAS.md '## dp'.
"""

from __future__ import annotations

from array import array
from bisect import bisect_left
from typing import Any

from .common import as_dict, as_int, as_list, as_str, int_list


def lis(payload: dict[str, Any]) -> dict[str, Any]:
    d = as_dict(payload, "input must be an object")
    a = int_list(d.get("a"), "input.a must be a list of ints")
    length, seq = _lis(a)
    return {"length": length, "sequence": seq}


def _ending_lengths(vals: list[int]) -> list[int]:
    """lengths[i] = length of the longest strictly-increasing run of `vals` ending
    at i, via patience sorting (tails kept as values only, O(n log n))."""
    tails: list[int] = []
    lengths = [0] * len(vals)
    for i, v in enumerate(vals):
        pos = bisect_left(tails, v)
        if pos == len(tails):
            tails.append(v)
        else:
            tails[pos] = v
        lengths[i] = pos + 1
    return lengths


def _lis(a: list[int]) -> tuple[int, list[int]]:
    n = len(a)
    if n == 0:
        return 0, []
    # b[i] = length of the longest strictly-increasing run of `a` STARTING at i. Get it
    # by running the "ending length" routine on the reverse-negated array: a strictly
    # increasing run starting at i in `a`, read backwards and sign-flipped, becomes a
    # strictly increasing run ending at (n-1-i) in that transformed array.
    transformed = [-a[n - 1 - k] for k in range(n)]
    h = _ending_lengths(transformed)
    b = [h[n - 1 - i] for i in range(n)]
    total = max(b)
    chosen: list[int] = []
    pointer = 0
    last_val: int | None = None
    # The pointer only ever advances, so this reconstruction is O(n) total even though
    # it runs once per output element (amortized, not O(n) per element).
    for k in range(1, total + 1):
        need = total - k + 1
        while not (pointer < n and (last_val is None or a[pointer] > last_val)
                   and b[pointer] >= need):
            pointer += 1
        chosen.append(pointer)
        last_val = a[pointer]
        pointer += 1
    return total, [a[i] for i in chosen]


def edit_distance(payload: dict[str, Any]) -> dict[str, Any]:
    d = as_dict(payload, "input must be an object")
    s = as_str(d.get("s"), "input.s must be a string")
    t = as_str(d.get("t"), "input.t must be a string")
    return {"distance": _edit_distance(s, t)}


def _edit_distance(s: str, t: str) -> int:
    n, m = len(s), len(t)
    prev = array("q", range(m + 1))
    curr = array("q", [0] * (m + 1))
    for i in range(1, n + 1):
        curr[0] = i
        si = s[i - 1]
        for j in range(1, m + 1):
            cost = 0 if si == t[j - 1] else 1
            curr[j] = min(prev[j] + 1, curr[j - 1] + 1, prev[j - 1] + cost)
        prev, curr = curr, prev
    return int(prev[m])


def lcs(payload: dict[str, Any]) -> dict[str, Any]:
    d = as_dict(payload, "input must be an object")
    s = as_str(d.get("s"), "input.s must be a string")
    t = as_str(d.get("t"), "input.t must be a string")
    length, seq = _lcs(s, t)
    return {"length": length, "lcs": seq}


def _lcs(s: str, t: str) -> tuple[int, str]:
    n, m = len(s), len(t)
    # dp[i][j] = LCS length of s[i:], t[j:]; filled bottom-up (row-major flat array).
    stride = m + 1
    dp = array("H", bytes(2 * (n + 1) * stride))
    for i in range(n - 1, -1, -1):
        row = i * stride
        next_row = (i + 1) * stride
        si = s[i]
        for j in range(m - 1, -1, -1):
            if si == t[j]:
                dp[row + j] = dp[next_row + j + 1] + 1
            else:
                a = dp[next_row + j]
                b = dp[row + j + 1]
                dp[row + j] = a if a > b else b

    def at(i: int, j: int) -> int:
        return int(dp[i * stride + j]) if i <= n and j <= m else 0

    # smallest position >= start in `positions[c]`, or None.
    positions_s: dict[str, list[int]] = {}
    for i, ch in enumerate(s):
        positions_s.setdefault(ch, []).append(i)
    positions_t: dict[str, list[int]] = {}
    for j, ch in enumerate(t):
        positions_t.setdefault(ch, []).append(j)
    alphabet = sorted(set(s) & set(t))

    i = j = 0
    out: list[str] = []
    total = at(0, 0)
    while at(i, j) > 0:
        r = at(i, j)
        for c in alphabet:
            lst_s = positions_s[c]
            idx = bisect_left(lst_s, i)
            if idx == len(lst_s):
                continue
            i2 = lst_s[idx]
            if at(i2, j) != r:
                continue
            lst_t = positions_t[c]
            jdx = bisect_left(lst_t, j)
            if jdx == len(lst_t):
                continue
            j2 = lst_t[jdx]
            if at(i2, j2) != r:
                continue
            out.append(c)
            i, j = i2 + 1, j2 + 1
            break
    return total, "".join(out)


def matrix_chain(payload: dict[str, Any]) -> dict[str, Any]:
    d = as_dict(payload, "input must be an object")
    dims = int_list(d.get("dims"), "input.dims must be a list of ints")
    cost, split = _matrix_chain(dims)
    return {"cost": cost, "split": split}


def _matrix_chain(dims: list[int]) -> tuple[int, list[list[int]]]:
    n = len(dims) - 1
    if n <= 1:
        return 0, []
    dp = [[0] * n for _ in range(n)]
    split = [[0] * n for _ in range(n)]
    for length in range(2, n + 1):
        for i in range(0, n - length + 1):
            j = i + length - 1
            best_cost = -1
            best_k = i
            for k in range(i, j):
                c = dp[i][k] + dp[k + 1][j] + dims[i] * dims[k + 1] * dims[j + 1]
                if best_cost < 0 or c < best_cost:
                    best_cost = c
                    best_k = k
            dp[i][j] = best_cost
            split[i][j] = best_k
    result = [[i, j, split[i][j]] for i in range(n) for j in range(i + 1, n)]
    return dp[0][n - 1], result


def knapsack_01(payload: dict[str, Any]) -> dict[str, Any]:
    d = as_dict(payload, "input must be an object")
    raw_items = as_list(d.get("items"), "input.items must be a list")
    items: list[tuple[int, int]] = []
    for it in raw_items:
        pair = as_list(it, "each item must be [weight, value]")
        items.append((as_int(pair[0], "weight must be an int"),
                       as_int(pair[1], "value must be an int")))
    capacity = as_int(d.get("capacity"), "input.capacity must be an int")
    value, chosen = _knapsack_01(items, capacity)
    return {"value": value, "chosen": chosen}


def _knapsack_01(items: list[tuple[int, int]], capacity: int) -> tuple[int, list[int]]:
    n = len(items)
    # best[i] holds best[i][w] = max value achievable from items[i:] with capacity w,
    # for every i (not just the current one) because forward reconstruction below
    # needs to look up best[i+1][...] for every i in order.
    best: list[array[int]] = [array("q", bytes(8 * (capacity + 1))) for _ in range(n + 1)]
    for i in range(n - 1, -1, -1):
        w_i, v_i = items[i]
        row, next_row = best[i], best[i + 1]
        for w in range(capacity + 1):
            skip = next_row[w]
            if w_i <= w:
                take = v_i + next_row[w - w_i]
                row[w] = take if take > skip else skip
            else:
                row[w] = skip
    chosen: list[int] = []
    remaining = capacity
    for i in range(n):
        w_i, v_i = items[i]
        current = best[i][remaining]
        if w_i <= remaining and v_i + best[i + 1][remaining - w_i] == current:
            chosen.append(i)
            remaining -= w_i
    return int(best[0][capacity]), chosen


def subset_sum_dp(payload: dict[str, Any]) -> dict[str, Any]:
    d = as_dict(payload, "input must be an object")
    a = int_list(d.get("a"), "input.a must be a list of ints")
    target = as_int(d.get("target"), "input.target must be an int")
    exists, subset = _subset_sum_dp(a, target)
    return {"exists": exists, "subset": subset}


def _subset_sum_dp(a: list[int], target: int) -> tuple[bool, list[int]]:
    n = len(a)
    if target < 0:
        return False, []
    # reach[i] = set of sums achievable using a[i:], capped at target (anything larger
    # is useless and would blow up memory for no benefit). Built suffix-first so the
    # forward reconstruction below (same tie-break as subset_sum_backtracking) can
    # query "is `target` achievable from position i onward" in O(1).
    reach: list[set[int]] = [set() for _ in range(n + 1)]
    reach[n].add(0)
    for i in range(n - 1, -1, -1):
        nxt = reach[i + 1]
        cur = set(nxt)
        for s in nxt:
            s2 = s + a[i]
            if s2 <= target:
                cur.add(s2)
        reach[i] = cur
    if target not in reach[0]:
        return False, []
    chosen: list[int] = []
    remaining = target
    for i in range(n):
        if remaining == 0:
            break
        if a[i] <= remaining and (remaining - a[i]) in reach[i + 1]:
            chosen.append(i)
            remaining -= a[i]
    return True, chosen
