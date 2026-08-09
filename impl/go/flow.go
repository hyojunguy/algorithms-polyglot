package main

import (
	"encoding/json"
	"fmt"
	"math"
	"time"
)

type flowInput struct {
	Graph  graphJSON `json:"graph"`
	Source int       `json:"source"`
	Sink   int       `json:"sink"`
}

func prepareEdmondsKarp(raw json.RawMessage) (preparedRun, error) {
	if err := requireFields(raw, "graph", "source", "sink"); err != nil {
		return nil, err
	}
	var in flowInput
	if err := json.Unmarshal(raw, &in); err != nil {
		return nil, fmt.Errorf("expected {\"graph\":{...},\"source\":int,\"sink\":int}: %w", err)
	}
	edges, err := in.Graph.toEdges()
	if err != nil {
		return nil, err
	}
	n := in.Graph.N
	if in.Source < 0 || in.Source >= n || in.Sink < 0 || in.Sink >= n {
		return nil, fmt.Errorf("source/sink out of range [0,%d)", n)
	}
	return func() (int64, any) {
		start := time.Now()
		maxFlow, minCut := edmondsKarpSolve(n, edges, in.Source, in.Sink)
		ns := time.Since(start).Nanoseconds()
		return ns, map[string]any{"max_flow": maxFlow, "min_cut": minCut}
	}, nil
}

// residualGraph stores forward/backward edges as consecutive pairs (index
// 2k, 2k+1), so the reverse of edge e is e^1 -- the standard trick that
// avoids a separate lookup table.
type residualGraph struct {
	to       []int
	capacity []int64
	adj      [][]int
}

func newResidualGraph(n int) *residualGraph {
	return &residualGraph{adj: make([][]int, n)}
}

func (g *residualGraph) addEdge(u, v int, cap int64) {
	g.to = append(g.to, v)
	g.capacity = append(g.capacity, cap)
	g.adj[u] = append(g.adj[u], len(g.to)-1)

	g.to = append(g.to, u)
	g.capacity = append(g.capacity, 0)
	g.adj[v] = append(g.adj[v], len(g.to)-1)
}

// edmondsKarpSolve builds the residual graph, repeatedly finds a shortest
// (BFS) augmenting path and pushes its bottleneck capacity, and once no
// path remains reads the min cut off the final residual reachability from
// source -- exactly the max-flow min-cut theorem.
func edmondsKarpSolve(n int, edges []edge, source, sink int) (int64, []int) {
	g := newResidualGraph(n)
	for _, e := range edges {
		g.addEdge(e.U, e.V, e.W)
	}

	var maxFlow int64
	if source != sink {
		for {
			parentEdge := make([]int, n)
			for i := range parentEdge {
				parentEdge[i] = -1
			}
			visited := make([]bool, n)
			visited[source] = true
			queue := []int{source}
			for head := 0; head < len(queue) && !visited[sink]; head++ {
				u := queue[head]
				for _, ei := range g.adj[u] {
					v := g.to[ei]
					if !visited[v] && g.capacity[ei] > 0 {
						visited[v] = true
						parentEdge[v] = ei
						queue = append(queue, v)
					}
				}
			}
			if !visited[sink] {
				break
			}

			bottleneck := int64(math.MaxInt64)
			for v := sink; v != source; {
				ei := parentEdge[v]
				if g.capacity[ei] < bottleneck {
					bottleneck = g.capacity[ei]
				}
				v = g.to[ei^1]
			}
			for v := sink; v != source; {
				ei := parentEdge[v]
				g.capacity[ei] -= bottleneck
				g.capacity[ei^1] += bottleneck
				v = g.to[ei^1]
			}
			maxFlow += bottleneck
		}
	}

	visited := make([]bool, n)
	visited[source] = true
	queue := []int{source}
	for head := 0; head < len(queue); head++ {
		u := queue[head]
		for _, ei := range g.adj[u] {
			v := g.to[ei]
			if !visited[v] && g.capacity[ei] > 0 {
				visited[v] = true
				queue = append(queue, v)
			}
		}
	}
	minCut := make([]int, 0)
	for v := 0; v < n; v++ {
		if visited[v] {
			minCut = append(minCut, v)
		}
	}
	return maxFlow, minCut
}
