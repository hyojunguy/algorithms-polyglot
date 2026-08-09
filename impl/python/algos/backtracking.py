"""n-queens, subset-sum-backtracking, text-segmentation — spec/SCHEMAS.md '## backtracking'."""

from __future__ import annotations

from typing import Any

from .common import as_dict, as_int, as_list, as_str, int_list, require


def n_queens(payload: dict[str, Any]) -> dict[str, Any]:
    d = as_dict(payload, "input must be an object")
    n = as_int(d.get("n"), "input.n must be an int")
    require(n >= 0, "input.n must be >= 0")
    count, first = _solve_n_queens(n)
    return {"count": count, "first": first}


def _solve_n_queens(n: int) -> tuple[int, list[int]]:
    if n == 0:
        return 1, []  # the empty placement trivially satisfies zero queens
    count = 0
    first: list[int] | None = None
    placement = [-1] * n

    # Recursion depth is bounded by n (<= a few dozen in the benchmark ladder), so a
    # plain recursive backtrack is safe; trying columns in ascending order and taking
    # the first complete solution found gives exactly the lexicographically-smallest
    # column placement (CONTRACT's tie-break), since DFS explores that ordering first.
    def backtrack(row: int, cols: int, diag1: int, diag2: int) -> None:
        nonlocal count, first
        if row == n:
            count += 1
            if first is None:
                first = placement[:]
            return
        for col in range(n):
            bit = 1 << col
            d1 = 1 << (row + col)
            d2 = 1 << (row - col + n - 1)
            if cols & bit or diag1 & d1 or diag2 & d2:
                continue
            placement[row] = col
            backtrack(row + 1, cols | bit, diag1 | d1, diag2 | d2)

    backtrack(0, 0, 0, 0)
    return count, (first if first is not None else [])


def subset_sum_backtracking(payload: dict[str, Any]) -> dict[str, Any]:
    d = as_dict(payload, "input must be an object")
    a = int_list(d.get("a"), "input.a must be a list of ints")
    target = as_int(d.get("target"), "input.target must be an int")
    exists, subset = _subset_search(a, target)
    return {"exists": exists, "subset": subset}


def _subset_search(a: list[int], target: int) -> tuple[bool, list[int]]:
    n = len(a)
    suffix_sum = [0] * (n + 1)
    for i in range(n - 1, -1, -1):
        suffix_sum[i] = suffix_sum[i + 1] + a[i]
    chosen: list[int] = []

    def search(i: int, remaining: int) -> bool:
        if remaining == 0:
            return True
        if i == n or remaining < 0 or remaining > suffix_sum[i]:
            return False
        # Prefer including the smallest index first: any complete solution reachable
        # this way is lexicographically <= one that skips it, so the first success
        # found this way is the required tie-break (mirrors n-queens' argument).
        if a[i] <= remaining:
            chosen.append(i)
            if search(i + 1, remaining - a[i]):
                return True
            chosen.pop()
        return search(i + 1, remaining)

    if search(0, target):
        return True, chosen
    return False, []


def text_segmentation(payload: dict[str, Any]) -> dict[str, Any]:
    d = as_dict(payload, "input must be an object")
    text = as_str(d.get("text"), "input.text must be a string")
    raw_dict = as_list(d.get("dict"), "input.dict must be a list of strings")
    words = {as_str(w, "input.dict entries must be strings") for w in raw_dict}
    splittable, split = _segment(text, words)
    return {"splittable": splittable, "words": split}


def _segment(text: str, words: set[str]) -> tuple[bool, list[str]]:
    n = len(text)
    max_word_len = max((len(w) for w in words), default=0)
    # computable[i]: can text[i:] be fully split into dictionary words?
    computable = [False] * (n + 1)
    computable[n] = True
    for i in range(n - 1, -1, -1):
        limit = min(max_word_len, n - i)
        for length in range(1, limit + 1):
            if computable[i + length] and text[i:i + length] in words:
                computable[i] = True
                break
    if not computable[0]:
        return False, []
    # Greedy shortest-first reconstruction: at each position take the shortest word
    # whose remainder is still fully segmentable (the recursive "shortest next word"
    # tie-break from CONTRACT falls out directly from this).
    out: list[str] = []
    i = 0
    while i < n:
        limit = min(max_word_len, n - i)
        for length in range(1, limit + 1):
            if computable[i + length] and text[i:i + length] in words:
                out.append(text[i:i + length])
                i += length
                break
    return True, out
