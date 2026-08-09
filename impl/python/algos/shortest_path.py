"""dijkstra, bellman-ford, floyd-warshall — spec/SCHEMAS.md '## shortest-path'."""

from __future__ import annotations

import heapq
from typing import Any

from .common import Edge, as_bool, as_dict, as_int, build_adjacency, parse_graph, require

INF = 1 << 62  # bigger than any distance the input constraints allow


def dijkstra(payload: dict[str, Any]) -> dict[str, Any]:
    d = as_dict(payload, "input must be an object")
    n, edges = parse_graph(d.get("graph"))
    source = as_int(d.get("source"), "input.source must be an int")
    directed = as_bool(d.get("directed"), "input.directed must be a bool")
    for _u, _v, w in edges:
        require(w >= 0, "dijkstra requires non-negative weights")
    dist = _dijkstra(n, build_adjacency(n, edges, directed, sort_neighbors=False), source)
    return {"dist": dist}


def _dijkstra(n: int, adj: list[list[tuple[int, int]]], source: int) -> list[int]:
    dist = [-1] * n
    dist[source] = 0
    visited = [False] * n
    heap: list[tuple[int, int]] = [(0, source)]
    while heap:
        d, u = heapq.heappop(heap)
        if visited[u]:
            continue
        visited[u] = True
        for v, w in adj[u]:
            nd = d + w
            if not visited[v] and (dist[v] == -1 or nd < dist[v]):
                dist[v] = nd
                heapq.heappush(heap, (nd, v))
    return dist


def bellman_ford(payload: dict[str, Any]) -> dict[str, Any]:
    d = as_dict(payload, "input must be an object")
    n, edges = parse_graph(d.get("graph"))
    source = as_int(d.get("source"), "input.source must be an int")
    require(as_bool(d.get("directed"), "input.directed must be a bool"),
            "bellman-ford input.directed must be true")
    has_neg, dist = _bellman_ford(n, edges, source)
    return {"has_negative_cycle": has_neg, "dist": dist}


def _bellman_ford(n: int, edges: list[Edge], source: int) -> tuple[bool, list[int]]:
    dist = [INF] * n
    dist[source] = 0
    for _ in range(n - 1):
        changed = False
        for u, v, w in edges:
            if dist[u] != INF and dist[u] + w < dist[v]:
                dist[v] = dist[u] + w
                changed = True
        if not changed:
            break
    for u, v, w in edges:
        if dist[u] != INF and dist[u] + w < dist[v]:
            return True, []
    return False, [x if x != INF else -1 for x in dist]


def floyd_warshall(payload: dict[str, Any]) -> dict[str, Any]:
    d = as_dict(payload, "input must be an object")
    n, edges = parse_graph(d.get("graph"))
    require(as_bool(d.get("directed"), "input.directed must be a bool"),
            "floyd-warshall input.directed must be true")
    has_neg, dist = _floyd_warshall(n, edges)
    return {"has_negative_cycle": has_neg, "dist": dist}


def _floyd_warshall(n: int, edges: list[Edge]) -> tuple[bool, list[list[int]]]:
    dist = [[INF] * n for _ in range(n)]
    for i in range(n):
        dist[i][i] = 0
    for u, v, w in edges:
        if w < dist[u][v]:
            dist[u][v] = w
    for k in range(n):
        dk = dist[k]
        for i in range(n):
            dik = dist[i][k]
            if dik == INF:
                continue
            row_i = dist[i]
            for j in range(n):
                dkj = dk[j]
                if dkj == INF:
                    continue
                nd = dik + dkj
                if nd < row_i[j]:
                    row_i[j] = nd
    if any(dist[i][i] < 0 for i in range(n)):
        return True, []
    return False, [[x if x != INF else -1 for x in row] for row in dist]
