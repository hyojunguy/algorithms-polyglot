"""huffman, interval-scheduling, fractional-knapsack — spec/SCHEMAS.md '## greedy'."""

from __future__ import annotations

import heapq
from functools import cmp_to_key
from typing import Any

from .common import as_dict, as_int, as_list, require


def huffman(payload: dict[str, Any]) -> dict[str, Any]:
    d = as_dict(payload, "input must be an object")
    raw_freq = as_list(d.get("freq"), "input.freq must be a list")
    freq: list[tuple[int, int]] = []
    for item in raw_freq:
        pair = as_list(item, "each freq entry must be [symbol, count]")
        freq.append((as_int(pair[0], "symbol must be an int"),
                     as_int(pair[1], "count must be an int")))
    total_bits, lengths = _huffman(freq)
    return {"total_bits": total_bits, "lengths": lengths}


def _huffman(freq: list[tuple[int, int]]) -> tuple[int, list[list[int]]]:
    if not freq:
        return 0, []
    if len(freq) == 1:
        symbol, count = freq[0]
        return count, [[symbol, 1]]
    # Node arrays instead of objects: node_left/node_right index into these parallel
    # lists; leaves have node_leaf[id] = their symbol, internal nodes have -1.
    # Heap key is (count, min_symbol_in_subtree). Every active node's min_symbol is
    # distinct (each symbol belongs to exactly one node in the current forest), so
    # this tuple totally orders the heap without a tie-breaking third field — and
    # fixing that tie-break is what makes per-symbol code length deterministic.
    node_count: list[int] = []
    node_min: list[int] = []
    node_left: list[int] = []
    node_right: list[int] = []
    node_leaf: list[int] = []
    heap: list[tuple[int, int, int]] = []
    for symbol, count in freq:
        nid = len(node_count)
        node_count.append(count)
        node_min.append(symbol)
        node_left.append(-1)
        node_right.append(-1)
        node_leaf.append(symbol)
        heapq.heappush(heap, (count, symbol, nid))
    total_bits = 0
    while len(heap) > 1:
        c1, m1, id1 = heapq.heappop(heap)
        c2, m2, id2 = heapq.heappop(heap)
        new_count = c1 + c2
        total_bits += new_count
        nid = len(node_count)
        node_count.append(new_count)
        node_min.append(m1 if m1 < m2 else m2)
        node_left.append(id1)
        node_right.append(id2)
        node_leaf.append(-1)
        heapq.heappush(heap, (new_count, node_min[nid], nid))
    root = heap[0][2]
    lengths: dict[int, int] = {}
    # Iterative traversal: a skewed Huffman tree (e.g. Fibonacci-shaped frequencies)
    # can reach depth O(n), which recursion would risk overflowing at n=500000.
    stack: list[tuple[int, int]] = [(root, 0)]
    while stack:
        nid, depth = stack.pop()
        if node_leaf[nid] != -1:
            lengths[node_leaf[nid]] = depth
        else:
            stack.append((node_left[nid], depth + 1))
            stack.append((node_right[nid], depth + 1))
    return total_bits, [[s, ln] for s, ln in sorted(lengths.items())]


def interval_scheduling(payload: dict[str, Any]) -> dict[str, Any]:
    d = as_dict(payload, "input must be an object")
    raw = as_list(d.get("intervals"), "input.intervals must be a list")
    intervals: list[tuple[int, int]] = []
    for item in raw:
        pair = as_list(item, "each interval must be [start, end]")
        s = as_int(pair[0], "start must be an int")
        e = as_int(pair[1], "end must be an int")
        require(s < e, "interval start must be < end")
        intervals.append((s, e))
    count, chosen = _interval_scheduling(intervals)
    return {"count": count, "chosen": chosen}


def _interval_scheduling(intervals: list[tuple[int, int]]) -> tuple[int, list[int]]:
    order = sorted(range(len(intervals)),
                    key=lambda i: (intervals[i][1], intervals[i][0], i))
    chosen: list[int] = []
    last_end: int | None = None
    for i in order:
        start, end = intervals[i]
        if last_end is None or start >= last_end:
            chosen.append(i)
            last_end = end
    chosen.sort()
    return len(chosen), chosen


def fractional_knapsack(payload: dict[str, Any]) -> dict[str, Any]:
    d = as_dict(payload, "input must be an object")
    raw_items = as_list(d.get("items"), "input.items must be a list")
    items: list[tuple[int, int]] = []
    for item in raw_items:
        pair = as_list(item, "each item must be [weight, value]")
        items.append((as_int(pair[0], "weight must be an int"),
                       as_int(pair[1], "value must be an int")))
    capacity = as_int(d.get("capacity"), "input.capacity must be an int")
    return {"value_x1000": _fractional_knapsack(items, capacity)}


def _ratio_cmp(x: tuple[int, int], y: tuple[int, int]) -> int:
    """Descending value-density order, via cross-multiplication (no floats)."""
    lhs = x[1] * y[0]
    rhs = y[1] * x[0]
    if lhs > rhs:
        return -1
    if lhs < rhs:
        return 1
    return 0


def _fractional_knapsack(items: list[tuple[int, int]], capacity: int) -> int:
    zero_weight_value = sum(v for w, v in items if w == 0)
    positive = sorted((it for it in items if it[0] > 0), key=cmp_to_key(_ratio_cmp))
    full_value = zero_weight_value
    remaining = capacity
    partial_scaled = 0
    for w, v in positive:
        if remaining <= 0:
            break
        if w <= remaining:
            full_value += v
            remaining -= w
        else:
            partial_scaled = (v * remaining * 1000) // w
            remaining = 0
            break
    return full_value * 1000 + partial_scaled
