package main

import (
	"encoding/json"
	"fmt"
	"sort"
	"time"
)

// -- p-ledger-merge -------------------------------------------------------
//
// Union-find over connected aliases. Reuses mst.go's unionFind: its find()
// is already iterative with path halving (no recursion), which is exactly
// what problem.md's trap vector (a 50000-long link chain) needs -- a
// recursive path-compressing find on that input would blow the stack.
//
// Output ordering is a pure presentation concern, not something the union-
// find data structure should decide (problem.md is explicit about this):
// root identity is whatever the algorithm produces, and both required sort
// orders (aliases within a group; groups by their group's smallest alias)
// are applied only when building the output. Go's string "<" is a byte-wise
// comparison, matching the spec's "바이트 단위 사전순" requirement directly --
// no locale-aware collation involved.

type ledgerMergeInput struct {
	Aliases []string  `json:"aliases"`
	Links   [][]int64 `json:"links"`
}

func prepareLedgerMerge(raw json.RawMessage) (preparedRun, error) {
	if err := requireFields(raw, "aliases", "links"); err != nil {
		return nil, err
	}
	var in ledgerMergeInput
	if err := json.Unmarshal(raw, &in); err != nil {
		return nil, fmt.Errorf("expected {\"aliases\":[string,...],\"links\":[[int,int],...]}: %w", err)
	}
	n := len(in.Aliases)
	links := make([][2]int, len(in.Links))
	for i, l := range in.Links {
		if len(l) != 2 {
			return nil, fmt.Errorf("links %d: expected [a,b], got %v", i, l)
		}
		a, b := l[0], l[1]
		if a < 0 || a >= int64(n) || b < 0 || b >= int64(n) {
			return nil, fmt.Errorf("links %d: alias index out of range [0,%d)", i, n)
		}
		links[i] = [2]int{int(a), int(b)}
	}
	return func() (int64, any) {
		start := time.Now()
		groups := ledgerMergeSolve(in.Aliases, links)
		ns := time.Since(start).Nanoseconds()
		return ns, map[string]any{"groups": groups}
	}, nil
}

func ledgerMergeSolve(aliases []string, links [][2]int) [][]string {
	n := len(aliases)
	uf := newUnionFind(n)
	for _, l := range links {
		uf.union(l[0], l[1])
	}

	byRoot := make(map[int][]int, n)
	for i := 0; i < n; i++ {
		r := uf.find(i)
		byRoot[r] = append(byRoot[r], i)
	}

	groups := make([][]string, 0, len(byRoot))
	for _, idxs := range byRoot {
		names := make([]string, len(idxs))
		for k, idx := range idxs {
			names[k] = aliases[idx]
		}
		sort.Strings(names)
		groups = append(groups, names)
	}
	// Aliases are guaranteed unique (spec), so no two groups can share a
	// smallest alias -- this comparator is a strict total order and
	// sort.Slice's lack of stability guarantee never matters here.
	sort.Slice(groups, func(i, j int) bool { return groups[i][0] < groups[j][0] })
	return groups
}
