package main

import (
	"container/heap"
	"encoding/json"
	"sort"
	"time"
)

// Both kruskal and prim take just {"graph": {...}} -- always undirected, per
// SCHEMAS.md -- so graph.go's parseGraphOnly (which discards any absent
// "directed" key) is reused directly.

func prepareKruskal(raw json.RawMessage) (preparedRun, error) {
	n, edges, err := parseGraphOnly(raw)
	if err != nil {
		return nil, err
	}
	return func() (int64, any) {
		start := time.Now()
		total, components := kruskalSolve(n, edges)
		ns := time.Since(start).Nanoseconds()
		return ns, map[string]any{"total_weight": total, "components": components}
	}, nil
}

type unionFind struct {
	parent []int
	rank   []int
}

func newUnionFind(n int) *unionFind {
	p := make([]int, n)
	for i := range p {
		p[i] = i
	}
	return &unionFind{parent: p, rank: make([]int, n)}
}

func (u *unionFind) find(x int) int {
	for u.parent[x] != x {
		u.parent[x] = u.parent[u.parent[x]] // path halving
		x = u.parent[x]
	}
	return x
}

func (u *unionFind) union(a, b int) bool {
	ra, rb := u.find(a), u.find(b)
	if ra == rb {
		return false
	}
	if u.rank[ra] < u.rank[rb] {
		ra, rb = rb, ra
	}
	u.parent[rb] = ra
	if u.rank[ra] == u.rank[rb] {
		u.rank[ra]++
	}
	return true
}

type edgeByWeight struct {
	edges []edge
	order []int
}

func (o edgeByWeight) Len() int { return len(o.order) }
func (o edgeByWeight) Less(i, j int) bool {
	return o.edges[o.order[i]].W < o.edges[o.order[j]].W
}
func (o edgeByWeight) Swap(i, j int) { o.order[i], o.order[j] = o.order[j], o.order[i] }

// kruskalSolve: sort + union-find over a possibly-disconnected graph, giving
// the total weight of the minimum spanning FOREST and how many components
// it spans. Ties in edge weight are left unordered -- the MST total weight
// and component count are invariant to how ties are broken.
func kruskalSolve(n int, edges []edge) (int64, int) {
	order := make([]int, len(edges))
	for i := range order {
		order[i] = i
	}
	sort.Sort(edgeByWeight{edges: edges, order: order})

	uf := newUnionFind(n)
	var total int64
	components := n
	for _, i := range order {
		e := edges[i]
		if uf.union(e.U, e.V) {
			total += e.W
			components--
		}
	}
	return total, components
}

func preparePrim(raw json.RawMessage) (preparedRun, error) {
	n, edges, err := parseGraphOnly(raw)
	if err != nil {
		return nil, err
	}
	return func() (int64, any) {
		start := time.Now()
		total, components := primSolve(n, edges)
		ns := time.Since(start).Nanoseconds()
		return ns, map[string]any{"total_weight": total, "components": components}
	}, nil
}

// primSolve runs Prim's algorithm from every not-yet-visited vertex, which
// naturally covers a disconnected graph one component at a time; each
// restart both grows total_weight by that component's MST and increments
// the component count. Reuses pqItem/dijkstraHeap from shortestpath.go --
// same (weight, vertex) min-heap shape, just relabeled by usage here.
func primSolve(n int, edges []edge) (int64, int) {
	adj := buildAdjacency(n, edges, false)
	visited := make([]bool, n)
	var total int64
	components := 0

	for s := 0; s < n; s++ {
		if visited[s] {
			continue
		}
		components++
		visited[s] = true
		h := &dijkstraHeap{}
		for _, nb := range adj[s] {
			heap.Push(h, pqItem{dist: nb.w, v: nb.to})
		}
		for h.Len() > 0 {
			it := heap.Pop(h).(pqItem)
			if visited[it.v] {
				continue
			}
			visited[it.v] = true
			total += it.dist
			for _, nb := range adj[it.v] {
				if !visited[nb.to] {
					heap.Push(h, pqItem{dist: nb.w, v: nb.to})
				}
			}
		}
	}
	return total, components
}
