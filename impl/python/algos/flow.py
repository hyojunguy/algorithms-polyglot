"""edmonds-karp — spec/SCHEMAS.md '## flow'."""

from __future__ import annotations

from collections import deque
from typing import Any

from .common import as_dict, as_int, parse_graph, require


def edmonds_karp(payload: dict[str, Any]) -> dict[str, Any]:
    d = as_dict(payload, "input must be an object")
    n, edges = parse_graph(d.get("graph"))
    source = as_int(d.get("source"), "input.source must be an int")
    sink = as_int(d.get("sink"), "input.sink must be an int")
    for _u, _v, w in edges:
        require(w >= 0, "edmonds-karp requires non-negative capacities")
    max_flow, min_cut = _edmonds_karp(n, edges, source, sink)
    return {"max_flow": max_flow, "min_cut": min_cut}


def _edmonds_karp(n: int, edges: list[tuple[int, int, int]], source: int,
                   sink: int) -> tuple[int, list[int]]:
    # Adjacency-list residual graph: edges are stored in forward/reverse pairs at
    # indices (2k, 2k+1), so `eid ^ 1` is always the paired reverse edge. This keeps
    # each BFS at O(V+E) (an adjacency-matrix scan would be O(V) per node visited,
    # pushing the whole algorithm past the O(V E^2) the contract requires).
    edge_to: list[int] = []
    edge_cap: list[int] = []
    adj: list[list[int]] = [[] for _ in range(n)]

    def add_edge(u: int, v: int, cap: int) -> None:
        adj[u].append(len(edge_to))
        edge_to.append(v)
        edge_cap.append(cap)
        adj[v].append(len(edge_to))
        edge_to.append(u)
        edge_cap.append(0)

    for u, v, w in edges:
        add_edge(u, v, w)

    total_flow = 0
    while True:
        parent_edge = [-1] * n
        visited = [False] * n
        visited[source] = True
        queue: deque[int] = deque([source])
        while queue:
            u = queue.popleft()
            if u == sink:
                break
            for eid in adj[u]:
                v = edge_to[eid]
                if not visited[v] and edge_cap[eid] > 0:
                    visited[v] = True
                    parent_edge[v] = eid
                    queue.append(v)
        if not visited[sink]:
            break

        bottleneck = -1
        v = sink
        while v != source:
            eid = parent_edge[v]
            c = edge_cap[eid]
            bottleneck = c if bottleneck < 0 else min(bottleneck, c)
            v = edge_to[eid ^ 1]
        v = sink
        while v != source:
            eid = parent_edge[v]
            edge_cap[eid] -= bottleneck
            edge_cap[eid ^ 1] += bottleneck
            v = edge_to[eid ^ 1]
        total_flow += bottleneck

    reach = [False] * n
    reach[source] = True
    queue = deque([source])
    while queue:
        u = queue.popleft()
        for eid in adj[u]:
            v = edge_to[eid]
            if not reach[v] and edge_cap[eid] > 0:
                reach[v] = True
                queue.append(v)
    min_cut = [i for i in range(n) if reach[i]]
    return total_flow, min_cut
