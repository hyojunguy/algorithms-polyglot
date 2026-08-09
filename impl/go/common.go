package main

import (
	"encoding/json"
	"fmt"
	"sort"
)

// requireFields rejects input silently missing a required top-level key.
// Plain json.Unmarshal into a struct leaves an absent field at its zero
// value instead of erroring, which would let e.g. {"target":9} through as
// a valid (but wrong) subset-sum-backtracking input with a=[]. This is the
// one gap a typed Unmarshal doesn't already close -- wrong types/shapes for
// present fields still fail Unmarshal itself with a schema error.
func requireFields(raw json.RawMessage, fields ...string) error {
	var m map[string]json.RawMessage
	if err := json.Unmarshal(raw, &m); err != nil {
		return fmt.Errorf("expected a JSON object: %w", err)
	}
	for _, f := range fields {
		if _, ok := m[f]; !ok {
			return fmt.Errorf("missing required field %q", f)
		}
	}
	return nil
}

// intArrayInput covers every algorithm whose schema is `{"a": [int, ...]}`
// (mergesort, quicksort, lis).
type intArrayInput struct {
	A []int64 `json:"a"`
}

func parseIntArray(raw json.RawMessage) (intArrayInput, error) {
	if err := requireFields(raw, "a"); err != nil {
		return intArrayInput{}, err
	}
	var in intArrayInput
	if err := json.Unmarshal(raw, &in); err != nil {
		return in, fmt.Errorf("expected {\"a\": [int, ...]}: %w", err)
	}
	return in, nil
}

// graphJSON mirrors the wire shape `{"n": int, "edges": [[u,v,w], ...]}`.
// Edges are decoded as [][]int64 rather than [][3]int64: a fixed-size Go
// array silently zero-pads/truncates on length mismatch instead of erroring,
// which would hide malformed input that must map to exit code 3.
type graphJSON struct {
	N     int       `json:"n"`
	Edges [][]int64 `json:"edges"`
}

type edge struct {
	U, V int
	W    int64
}

func (g graphJSON) toEdges() ([]edge, error) {
	if g.N < 0 {
		return nil, fmt.Errorf("graph.n must be >= 0, got %d", g.N)
	}
	edges := make([]edge, len(g.Edges))
	for i, e := range g.Edges {
		if len(e) != 3 {
			return nil, fmt.Errorf("edge %d: expected [u,v,w], got %v", i, e)
		}
		u, v := e[0], e[1]
		if u < 0 || u >= int64(g.N) || v < 0 || v >= int64(g.N) {
			return nil, fmt.Errorf("edge %d: vertex out of range [0,%d)", i, g.N)
		}
		edges[i] = edge{U: int(u), V: int(v), W: e[2]}
	}
	return edges, nil
}

type neighbor struct {
	to int
	w  int64
}

type byNeighborID []neighbor

func (s byNeighborID) Len() int           { return len(s) }
func (s byNeighborID) Less(i, j int) bool { return s[i].to < s[j].to }
func (s byNeighborID) Swap(i, j int)      { s[i], s[j] = s[j], s[i] }

// buildAdjacency builds a fresh adjacency list from a raw edge list, with
// each vertex's neighbors sorted by id ascending. The sort is required, not
// cosmetic: bfs/dfs/topo-sort/scc order are defined in terms of "visit
// neighbors in ascending vertex order", and six independent implementations
// only agree on that order if every one of them imposes it explicitly.
func buildAdjacency(n int, edges []edge, directed bool) [][]neighbor {
	adj := make([][]neighbor, n)
	for _, e := range edges {
		adj[e.U] = append(adj[e.U], neighbor{to: e.V, w: e.W})
		if !directed {
			adj[e.V] = append(adj[e.V], neighbor{to: e.U, w: e.W})
		}
	}
	for i := range adj {
		sort.Sort(byNeighborID(adj[i]))
	}
	return adj
}

func minInt64(a, b int64) int64 {
	if a < b {
		return a
	}
	return b
}

func maxInt64(a, b int64) int64 {
	if a > b {
		return a
	}
	return b
}

func minInt(a, b int) int {
	if a < b {
		return a
	}
	return b
}

func maxInt(a, b int) int {
	if a > b {
		return a
	}
	return b
}

// int64Slice / intSlice give sort.Sort a non-reflective path for the plain
// numeric slices these algorithms sort most often.
type int64Slice []int64

func (s int64Slice) Len() int           { return len(s) }
func (s int64Slice) Less(i, j int) bool { return s[i] < s[j] }
func (s int64Slice) Swap(i, j int)      { s[i], s[j] = s[j], s[i] }

type intSlice []int

func (s intSlice) Len() int           { return len(s) }
func (s intSlice) Less(i, j int) bool { return s[i] < s[j] }
func (s intSlice) Swap(i, j int)      { s[i], s[j] = s[j], s[i] }

func sortInts(s []int)     { sort.Sort(intSlice(s)) }
func sortInt64s(s []int64) { sort.Sort(int64Slice(s)) }
