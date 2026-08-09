"""kruskal, prim — spec/SCHEMAS.md '## mst'.

Both compute a minimum spanning FOREST (the graph need not be connected) and must
agree on {total_weight, components} for every vector; only the edge set used to get
there differs, and that is deliberately not part of the output.
"""

from __future__ import annotations

import heapq
from typing import Any

from .common import Edge, as_dict, build_adjacency, parse_graph


def kruskal(payload: dict[str, Any]) -> dict[str, Any]:
    d = as_dict(payload, "input must be an object")
    n, edges = parse_graph(d.get("graph"))
    total, components = _kruskal(n, edges)
    return {"total_weight": total, "components": components}


def _kruskal(n: int, edges: list[Edge]) -> tuple[int, int]:
    parent = list(range(n))
    rank = [0] * n

    def find(x: int) -> int:
        root = x
        while parent[root] != root:
            root = parent[root]
        while parent[x] != root:
            parent[x], x = root, parent[x]
        return root

    def union(a: int, b: int) -> bool:
        ra, rb = find(a), find(b)
        if ra == rb:
            return False
        if rank[ra] < rank[rb]:
            ra, rb = rb, ra
        parent[rb] = ra
        if rank[ra] == rank[rb]:
            rank[ra] += 1
        return True

    total = 0
    components = n
    for u, v, w in sorted(edges, key=lambda e: e[2]):
        if union(u, v):
            total += w
            components -= 1
    return total, components


def prim(payload: dict[str, Any]) -> dict[str, Any]:
    d = as_dict(payload, "input must be an object")
    n, edges = parse_graph(d.get("graph"))
    total, components = _prim(n, build_adjacency(n, edges, directed=False,
                                                   sort_neighbors=False))
    return {"total_weight": total, "components": components}


def _prim(n: int, adj: list[list[tuple[int, int]]]) -> tuple[int, int]:
    visited = [False] * n
    total = 0
    components = 0
    for start in range(n):
        if visited[start]:
            continue
        components += 1
        visited[start] = True
        heap = [(w, v) for v, w in adj[start]]
        heapq.heapify(heap)
        while heap:
            w, v = heapq.heappop(heap)
            if visited[v]:
                continue
            visited[v] = True
            total += w
            for nb, w2 in adj[v]:
                if not visited[nb]:
                    heapq.heappush(heap, (w2, nb))
    return total, components
