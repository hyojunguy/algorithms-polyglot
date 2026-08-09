package main

import (
	"container/heap"
	"encoding/json"
	"fmt"
	"time"
)

// -- p-transfer-fare --------------------------------------------------------
//
// State-expanded Dijkstra: plain "cost to reach vertex v" is not sufficient
// state, because which LINE you arrived on changes the cost of leaving again
// (a same-line continuation is free, a different line costs `transfer`).
// problem.md's own trap example needs the vertex-only version to lose. The
// fix keeps Dijkstra itself unchanged and instead expands the state space to
// (vertex, last line ridden).
//
// problem.md's stated trap is to pick an unused sentinel line id for "no
// line yet" and hope it never collides with a real line id (real line ids
// are unrestricted integers, so no numeric sentinel is provably safe without
// scanning the input first). tfState sidesteps that by giving "no line yet"
// its own boolean field instead of overloading the line field with a magic
// value -- it's the same idea with the collision risk removed by
// construction rather than by validation.

type transferFareEdge struct {
	u, v int
	line int64
	cost int64
}

type transferFareInput struct {
	N        int       `json:"n"`
	Edges    [][]int64 `json:"edges"`
	Transfer int64     `json:"transfer"`
	Source   int       `json:"source"`
	Target   int       `json:"target"`
}

func prepareTransferFare(raw json.RawMessage) (preparedRun, error) {
	if err := requireFields(raw, "n", "edges", "transfer", "source", "target"); err != nil {
		return nil, err
	}
	var in transferFareInput
	if err := json.Unmarshal(raw, &in); err != nil {
		return nil, fmt.Errorf("expected {\"n\":int,\"edges\":[[u,v,line,cost],...],\"transfer\":int,\"source\":int,\"target\":int}: %w", err)
	}
	if in.N < 0 {
		return nil, fmt.Errorf("n must be >= 0, got %d", in.N)
	}
	if in.Source < 0 || in.Source >= in.N {
		return nil, fmt.Errorf("source %d out of range [0,%d)", in.Source, in.N)
	}
	if in.Target < 0 || in.Target >= in.N {
		return nil, fmt.Errorf("target %d out of range [0,%d)", in.Target, in.N)
	}
	edges := make([]transferFareEdge, len(in.Edges))
	for i, e := range in.Edges {
		if len(e) != 4 {
			return nil, fmt.Errorf("edge %d: expected [u,v,line,cost], got %v", i, e)
		}
		u, v := e[0], e[1]
		if u < 0 || u >= int64(in.N) || v < 0 || v >= int64(in.N) {
			return nil, fmt.Errorf("edge %d: vertex out of range [0,%d)", i, in.N)
		}
		edges[i] = transferFareEdge{u: int(u), v: int(v), line: e[2], cost: e[3]}
	}
	return func() (int64, any) {
		start := time.Now()
		cost := transferFareSolve(in.N, edges, in.Transfer, in.Source, in.Target)
		ns := time.Since(start).Nanoseconds()
		return ns, map[string]any{"cost": cost}
	}, nil
}

type transferFareArc struct {
	to   int
	line int64
	cost int64
}

// tfState: has==false means "no line ridden yet" (only ever true for the
// start state at source); has==true carries the actual line id, which may be
// any int64 (including negative or zero), so it can never collide with the
// "no line" sentinel because that sentinel isn't a line-space value at all.
type tfState struct {
	v    int
	line int64
	has  bool
}

type tfPQItem struct {
	dist  int64
	state tfState
}

type tfHeap []tfPQItem

func (h tfHeap) Len() int            { return len(h) }
func (h tfHeap) Less(i, j int) bool  { return h[i].dist < h[j].dist }
func (h tfHeap) Swap(i, j int)       { h[i], h[j] = h[j], h[i] }
func (h *tfHeap) Push(x any)         { *h = append(*h, x.(tfPQItem)) }
func (h *tfHeap) Pop() any {
	old := *h
	n := len(old)
	it := old[n-1]
	*h = old[:n-1]
	return it
}

// transferFareSolve runs Dijkstra over the expanded (vertex, last line)
// state space. State count is bounded by the number of directed arcs (each
// undirected edge contributes two), not vertices*lines, per problem.md's
// own complexity note -- so states are tracked in a map keyed by tfState
// rather than a dense vertex*line array.
func transferFareSolve(n int, edges []transferFareEdge, transfer int64, source, target int) int64 {
	if source == target {
		return 0
	}
	adj := make([][]transferFareArc, n)
	for _, e := range edges {
		adj[e.u] = append(adj[e.u], transferFareArc{to: e.v, line: e.line, cost: e.cost})
		adj[e.v] = append(adj[e.v], transferFareArc{to: e.u, line: e.line, cost: e.cost})
	}

	dist := make(map[tfState]int64)
	start := tfState{v: source, has: false}
	dist[start] = 0
	h := &tfHeap{{dist: 0, state: start}}

	for h.Len() > 0 {
		it := heap.Pop(h).(tfPQItem)
		if d, ok := dist[it.state]; !ok || it.dist > d {
			continue // stale heap entry, a cheaper path already settled this state
		}
		if it.state.v == target {
			// All edge/transfer costs are non-negative, so the first time
			// ANY state at the target vertex is popped, it is the minimum
			// over every (target, line) state -- Dijkstra's usual
			// optimality argument, just applied to the expanded state.
			return it.dist
		}
		for _, arc := range adj[it.state.v] {
			add := arc.cost
			if it.state.has && arc.line != it.state.line {
				add += transfer
			}
			nd := it.dist + add
			ns := tfState{v: arc.to, line: arc.line, has: true}
			if cur, ok := dist[ns]; !ok || nd < cur {
				dist[ns] = nd
				heap.Push(h, tfPQItem{dist: nd, state: ns})
			}
		}
	}
	return -1
}
