"""mergesort, quicksort — spec/SCHEMAS.md '## sorting'.

Both are timed as "the whole call, including copying the input array" (CONTRACT §3),
so the public functions copy `a` themselves rather than relying on the caller to.
"""

from __future__ import annotations

from typing import Any

from .common import as_dict, int_list

INSERTION_CUTOFF = 16


def mergesort(payload: dict[str, Any]) -> dict[str, Any]:
    d = as_dict(payload, "input must be an object")
    a = int_list(d.get("a"), "input.a must be a list of ints")
    return {"sorted": _mergesort(list(a))}


def _mergesort(a: list[int]) -> list[int]:
    n = len(a)
    if n <= 1:
        return a
    buf = a[:]  # scratch buffer, reused across merge levels (bottom-up, no recursion)
    width = 1
    while width < n:
        for start in range(0, n, 2 * width):
            mid = min(start + width, n)
            end = min(start + 2 * width, n)
            _merge(a, buf, start, mid, end)
        a, buf = buf, a
        width *= 2
    return a


def _merge(src: list[int], dst: list[int], start: int, mid: int, end: int) -> None:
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


def quicksort(payload: dict[str, Any]) -> dict[str, Any]:
    d = as_dict(payload, "input must be an object")
    a = int_list(d.get("a"), "input.a must be a list of ints")
    return {"sorted": _quicksort(list(a))}


def _quicksort(a: list[int]) -> list[int]:
    # Explicit stack, always recursing into the smaller partition first and pushing
    # the larger one, bounds the stack at O(log n) even on adversarial input (the
    # classic guard against the recursive version's O(n) worst-case stack depth).
    stack: list[tuple[int, int]] = [(0, len(a) - 1)]
    while stack:
        lo, hi = stack.pop()
        while hi - lo + 1 > INSERTION_CUTOFF:
            p = _partition(a, lo, hi)
            left_size, right_size = p - lo, hi - p
            if left_size < right_size:
                stack.append((p + 1, hi))
                hi = p - 1
            else:
                stack.append((lo, p - 1))
                lo = p + 1
        _insertion_sort(a, lo, hi)
    return a


def _partition(a: list[int], lo: int, hi: int) -> int:
    mid = (lo + hi) // 2
    # median-of-3 pivot selection, moved to `lo`, to avoid O(n^2) on sorted/reverse input
    if a[mid] < a[lo]:
        a[mid], a[lo] = a[lo], a[mid]
    if a[hi] < a[lo]:
        a[hi], a[lo] = a[lo], a[hi]
    if a[hi] < a[mid]:
        a[hi], a[mid] = a[mid], a[hi]
    a[mid], a[lo] = a[lo], a[mid]
    pivot = a[lo]
    i, j = lo + 1, hi
    while True:
        while i <= j and a[i] < pivot:
            i += 1
        while i <= j and a[j] > pivot:
            j -= 1
        if i > j:
            break
        a[i], a[j] = a[j], a[i]
        i += 1
        j -= 1
    a[lo], a[j] = a[j], a[lo]
    return j


def _insertion_sort(a: list[int], lo: int, hi: int) -> None:
    for i in range(lo + 1, hi + 1):
        key = a[i]
        j = i - 1
        while j >= lo and a[j] > key:
            a[j + 1] = a[j]
            j -= 1
        a[j + 1] = key
