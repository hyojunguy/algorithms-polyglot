"""bfs, dfs, topological-sort, scc-tarjan — spec/SCHEMAS.md '## graph'."""

from __future__ import annotations

import heapq
from collections import deque
from typing import Any

from .common import as_bool, as_dict, as_int, parse_graph, unweighted_adjacency


def bfs(payload: dict[str, Any]) -> dict[str, Any]:
    d = as_dict(payload, "input must be an object")
    n, edges = parse_graph(d.get("graph"))
    source = as_int(d.get("source"), "input.source must be an int")
    directed = as_bool(d.get("directed"), "input.directed must be a bool")
    order, dist = _bfs(n, unweighted_adjacency(n, edges, directed), source)
    return {"order": order, "dist": dist}


def _bfs(n: int, adj: list[list[int]], source: int) -> tuple[list[int], list[int]]:
    dist = [-1] * n
    dist[source] = 0
    order: list[int] = []
    queue: deque[int] = deque([source])
    while queue:
        u = queue.popleft()
        order.append(u)
        for v in adj[u]:
            if dist[v] == -1:
                dist[v] = dist[u] + 1
                queue.append(v)
    return order, dist


def dfs(payload: dict[str, Any]) -> dict[str, Any]:
    d = as_dict(payload, "input must be an object")
    n, edges = parse_graph(d.get("graph"))
    source = as_int(d.get("source"), "input.source must be an int")
    directed = as_bool(d.get("directed"), "input.directed must be a bool")
    order, dist = _dfs(n, unweighted_adjacency(n, edges, directed), source)
    return {"order": order, "dist": dist}


def _dfs(n: int, adj: list[list[int]], source: int) -> tuple[list[int], list[int]]:
    # Explicit stack, preorder, per CONTRACT (recursion would risk stack overflow at
    # n=500000). Neighbors are pushed in reverse-sorted order so the smallest pops
    # first, matching a recursive DFS that visits neighbors ascending.
    visited = [False] * n
    dist = [-1] * n
    order: list[int] = []
    stack: list[tuple[int, int]] = [(source, 0)]
    while stack:
        node, depth = stack.pop()
        if visited[node]:
            continue
        visited[node] = True
        order.append(node)
        dist[node] = depth
        for nb in reversed(adj[node]):
            if not visited[nb]:
                stack.append((nb, depth + 1))
    return order, dist


def topological_sort(payload: dict[str, Any]) -> dict[str, Any]:
    d = as_dict(payload, "input must be an object")
    n, edges = parse_graph(d.get("graph"))
    acyclic, order = _topological_sort(n, edges)
    return {"acyclic": acyclic, "order": order}


def _topological_sort(n: int, edges: list[tuple[int, int, int]]) -> tuple[bool, list[int]]:
    adj: list[list[int]] = [[] for _ in range(n)]
    indeg = [0] * n
    for u, v, _w in edges:
        adj[u].append(v)
        indeg[v] += 1
    heap = [v for v in range(n) if indeg[v] == 0]
    heapq.heapify(heap)
    order: list[int] = []
    while heap:
        u = heapq.heappop(heap)
        order.append(u)
        for v in adj[u]:
            indeg[v] -= 1
            if indeg[v] == 0:
                heapq.heappush(heap, v)
    if len(order) != n:
        return False, []
    return True, order


def scc_tarjan(payload: dict[str, Any]) -> dict[str, Any]:
    d = as_dict(payload, "input must be an object")
    n, edges = parse_graph(d.get("graph"))
    count, components = _scc_tarjan(n, edges)
    return {"count": count, "components": components}


def _scc_tarjan(n: int, edges: list[tuple[int, int, int]]) -> tuple[int, list[list[int]]]:
    adj: list[list[int]] = [[] for _ in range(n)]
    for u, v, _w in edges:
        adj[u].append(v)

    idx = [-1] * n
    low = [0] * n
    on_stack = [False] * n
    path: list[int] = []
    components: list[list[int]] = []
    counter = 0

    for start in range(n):
        if idx[start] != -1:
            continue
        # Iterative Tarjan: work stack holds (node, next-child-index-to-visit) so the
        # low-link update on "return from a child" can happen without recursion —
        # required at n=500000, well past any safe Python recursion depth.
        work: list[list[int]] = [[start, 0]]
        while work:
            v, pi = work[-1]
            if pi == 0:
                idx[v] = low[v] = counter
                counter += 1
                path.append(v)
                on_stack[v] = True
            if pi < len(adj[v]):
                w = adj[v][pi]
                work[-1][1] = pi + 1
                if idx[w] == -1:
                    work.append([w, 0])
                elif on_stack[w]:
                    low[v] = min(low[v], idx[w])
            else:
                work.pop()
                if work:
                    parent = work[-1][0]
                    low[parent] = min(low[parent], low[v])
                if low[v] == idx[v]:
                    comp: list[int] = []
                    while True:
                        w = path.pop()
                        on_stack[w] = False
                        comp.append(w)
                        if w == v:
                            break
                    comp.sort()
                    components.append(comp)
    components.sort(key=lambda c: c[0])
    return len(components), components
