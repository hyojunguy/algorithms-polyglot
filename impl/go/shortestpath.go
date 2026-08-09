package main

import (
	"container/heap"
	"encoding/json"
	"fmt"
	"math"
	"time"
)

// -- dijkstra ---------------------------------------------------------------

type pqItem struct {
	dist int64
	v    int
}

type dijkstraHeap []pqItem

func (h dijkstraHeap) Len() int           { return len(h) }
func (h dijkstraHeap) Less(i, j int) bool { return h[i].dist < h[j].dist }
func (h dijkstraHeap) Swap(i, j int)      { h[i], h[j] = h[j], h[i] }
func (h *dijkstraHeap) Push(x any)        { *h = append(*h, x.(pqItem)) }
func (h *dijkstraHeap) Pop() any {
	old := *h
	n := len(old)
	it := old[n-1]
	*h = old[:n-1]
	return it
}

func prepareDijkstra(raw json.RawMessage) (preparedRun, error) {
	n, edges, source, directed, err := parseGraphSource(raw)
	if err != nil {
		return nil, err
	}
	return func() (int64, any) {
		start := time.Now()
		dist := dijkstraSolve(n, edges, source, directed)
		ns := time.Since(start).Nanoseconds()
		return ns, map[string]any{"dist": dist}
	}, nil
}

// dijkstraSolve: adjacency list + binary heap, as CONTRACT.md/SCHEMAS.md
// require ("인접행렬 O(V^2) 구현은 계약 위반"). Stale heap entries (a vertex
// popped after a cheaper path already settled it) are simply skipped.
func dijkstraSolve(n int, edges []edge, source int, directed bool) []int64 {
	adj := buildAdjacency(n, edges, directed)
	const inf = math.MaxInt64
	dist := make([]int64, n)
	for i := range dist {
		dist[i] = inf
	}
	dist[source] = 0
	h := &dijkstraHeap{{dist: 0, v: source}}
	for h.Len() > 0 {
		it := heap.Pop(h).(pqItem)
		if it.dist > dist[it.v] {
			continue
		}
		for _, nb := range adj[it.v] {
			nd := dist[it.v] + nb.w
			if nd < dist[nb.to] {
				dist[nb.to] = nd
				heap.Push(h, pqItem{dist: nd, v: nb.to})
			}
		}
	}
	out := make([]int64, n)
	for i, d := range dist {
		if d == inf {
			out[i] = -1
		} else {
			out[i] = d
		}
	}
	return out
}

// -- bellman-ford -------------------------------------------------------

func prepareBellmanFord(raw json.RawMessage) (preparedRun, error) {
	n, edges, source, directed, err := parseGraphSource(raw)
	if err != nil {
		return nil, err
	}
	return func() (int64, any) {
		start := time.Now()
		hasNegCycle, dist := bellmanFordSolve(n, edges, source, directed)
		ns := time.Since(start).Nanoseconds()
		return ns, map[string]any{"has_negative_cycle": hasNegCycle, "dist": dist}
	}, nil
}

// bellmanFordSolve relaxes the raw edge list directly (no adjacency list
// needed) for V-1 rounds, then one extra round to detect a negative cycle
// reachable from source. inf is kept well below math.MaxInt64 so
// dist[u]+w can never wrap around when dist[u] is still "unreached".
func bellmanFordSolve(n int, edges []edge, source int, directed bool) (bool, []int64) {
	const inf = int64(1) << 62
	dist := make([]int64, n)
	for i := range dist {
		dist[i] = inf
	}
	dist[source] = 0

	relax := func(u, v int, w int64) bool {
		if dist[u] == inf {
			return false
		}
		if nd := dist[u] + w; nd < dist[v] {
			dist[v] = nd
			return true
		}
		return false
	}

	for i := 0; i < n-1; i++ {
		changed := false
		for _, e := range edges {
			if relax(e.U, e.V, e.W) {
				changed = true
			}
			if !directed && relax(e.V, e.U, e.W) {
				changed = true
			}
		}
		if !changed {
			break
		}
	}

	hasNegCycle := false
	for _, e := range edges {
		if relax(e.U, e.V, e.W) || (!directed && relax(e.V, e.U, e.W)) {
			hasNegCycle = true
			break
		}
	}
	if hasNegCycle {
		return true, make([]int64, 0)
	}
	out := make([]int64, n)
	for i, d := range dist {
		if d == inf {
			out[i] = -1
		} else {
			out[i] = d
		}
	}
	return false, out
}

// -- floyd-warshall -------------------------------------------------------

func parseGraphOnlyWithDirected(raw json.RawMessage) (n int, edges []edge, directed bool, err error) {
	if err = requireFields(raw, "graph", "directed"); err != nil {
		return
	}
	var in graphOnlyInput
	if err = json.Unmarshal(raw, &in); err != nil {
		err = fmt.Errorf("expected {\"graph\":{...},\"directed\":bool}: %w", err)
		return
	}
	edges, err = in.Graph.toEdges()
	n, directed = in.Graph.N, in.Directed
	return
}

func prepareFloydWarshall(raw json.RawMessage) (preparedRun, error) {
	n, edges, directed, err := parseGraphOnlyWithDirected(raw)
	if err != nil {
		return nil, err
	}
	return func() (int64, any) {
		start := time.Now()
		hasNegCycle, dist := floydWarshallSolve(n, edges, directed)
		ns := time.Since(start).Nanoseconds()
		return ns, map[string]any{"has_negative_cycle": hasNegCycle, "dist": dist}
	}, nil
}

// floydWarshallSolve keeps inf well under 2^62 so two inf values summed
// during relaxation cannot overflow into a small (falsely "shorter") value;
// the explicit inf checks below skip such additions anyway.
func floydWarshallSolve(n int, edges []edge, directed bool) (bool, [][]int64) {
	const inf = int64(1) << 40
	dist := make([][]int64, n)
	for i := range dist {
		dist[i] = make([]int64, n)
		for j := range dist[i] {
			if i != j {
				dist[i][j] = inf
			}
		}
	}
	for _, e := range edges {
		if e.W < dist[e.U][e.V] {
			dist[e.U][e.V] = e.W
		}
		if !directed && e.W < dist[e.V][e.U] {
			dist[e.V][e.U] = e.W
		}
	}

	for k := 0; k < n; k++ {
		rowK := dist[k]
		for i := 0; i < n; i++ {
			rowI := dist[i]
			dik := rowI[k]
			if dik >= inf {
				continue
			}
			for j := 0; j < n; j++ {
				if rowK[j] >= inf {
					continue
				}
				if nd := dik + rowK[j]; nd < rowI[j] {
					rowI[j] = nd
				}
			}
		}
	}

	hasNegCycle := false
	for i := 0; i < n; i++ {
		if dist[i][i] < 0 {
			hasNegCycle = true
			break
		}
	}
	if hasNegCycle {
		return true, make([][]int64, 0)
	}
	out := make([][]int64, n)
	for i := 0; i < n; i++ {
		out[i] = make([]int64, n)
		for j := 0; j < n; j++ {
			if dist[i][j] >= inf {
				out[i][j] = -1
			} else {
				out[i][j] = dist[i][j]
			}
		}
	}
	return false, out
}
