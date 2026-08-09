"""Shared input-validation and graph-building helpers used by several groups.

Kept here instead of duplicated per group so the schema checks (and the exit-code-3
behaviour they drive) are consistent across all 26 algorithms.
"""

from __future__ import annotations

from typing import Any, cast

from .errors import InputSchemaError


def require(cond: bool, msg: str) -> None:
    if not cond:
        raise InputSchemaError(msg)


def as_dict(value: Any, msg: str) -> dict[str, Any]:
    require(isinstance(value, dict), msg)
    return cast(dict[str, Any], value)


def as_list(value: Any, msg: str) -> list[Any]:
    require(isinstance(value, list), msg)
    return cast(list[Any], value)


def as_int(value: Any, msg: str) -> int:
    # bool is a subclass of int in Python; JSON true/false must not pass as an int.
    require(isinstance(value, int) and not isinstance(value, bool), msg)
    return cast(int, value)


def as_str(value: Any, msg: str) -> str:
    require(isinstance(value, str), msg)
    return cast(str, value)


def as_bool(value: Any, msg: str) -> bool:
    require(isinstance(value, bool), msg)
    return cast(bool, value)


def int_list(value: Any, msg: str) -> list[int]:
    raw = as_list(value, msg)
    out: list[int] = []
    for item in raw:
        out.append(as_int(item, msg))
    return out


Edge = tuple[int, int, int]


def parse_graph(raw: Any) -> tuple[int, list[Edge]]:
    """`{"n": int, "edges": [[u,v,w], ...]}` -> (n, edges) with bounds checked."""
    g = as_dict(raw, "graph must be an object")
    n = as_int(g.get("n"), "graph.n must be an int")
    require(n >= 0, "graph.n must be non-negative")
    raw_edges = as_list(g.get("edges"), "graph.edges must be a list")
    edges: list[Edge] = []
    for e in raw_edges:
        edge = as_list(e, "each edge must be [u, v, w]")
        require(len(edge) == 3, "each edge must have exactly 3 elements")
        u = as_int(edge[0], "edge.u must be an int")
        v = as_int(edge[1], "edge.v must be an int")
        w = as_int(edge[2], "edge.w must be an int")
        require(0 <= u < n and 0 <= v < n, "edge endpoint out of range")
        edges.append((u, v, w))
    return n, edges


def build_adjacency(n: int, edges: list[Edge], directed: bool,
                     sort_neighbors: bool = True) -> list[list[tuple[int, int]]]:
    """Weighted adjacency list. Undirected graphs get both directions of each edge."""
    adj: list[list[tuple[int, int]]] = [[] for _ in range(n)]
    for u, v, w in edges:
        adj[u].append((v, w))
        if not directed:
            adj[v].append((u, w))
    if sort_neighbors:
        for neighbors in adj:
            neighbors.sort()
    return adj


def unweighted_adjacency(n: int, edges: list[Edge], directed: bool) -> list[list[int]]:
    """Plain neighbor lists, vertex-number ascending, for bfs/dfs (weight is unused)."""
    adj: list[list[int]] = [[] for _ in range(n)]
    for u, v, _w in edges:
        adj[u].append(v)
        if not directed:
            adj[v].append(u)
    for neighbors in adj:
        neighbors.sort()
    return adj
