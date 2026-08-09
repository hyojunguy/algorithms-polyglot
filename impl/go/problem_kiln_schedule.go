package main

import (
	"encoding/json"
	"fmt"
	"sort"
	"time"
)

// -- p-kiln-schedule ------------------------------------------------------
//
// Interval scheduling with a fixed cooldown added between consecutive jobs:
// job b may follow job a only if b.start >= a.end + cooldown. problem.md's
// exchange argument shows the classic "earliest end time first" greedy still
// finds the maximum COUNT, because cooldown is a constant added identically
// to every job.
//
// The tie-break is defined PROCEDURALLY, not as "globally lexicographically
// smallest chosen set" (spec/problem-schemas.md is explicit that those two
// are NOT the same thing here, with a counterexample: jobs=[[7,12],[6,9],
// [7,12]], cooldown=3 -- all three mutually exclusive, so any single one is
// optimal; the true lex-smallest choice is index 0, but sorting by
// (end,start,index) and picking greedily yields index 1 first). The
// procedure below -- not its result's lex-minimality -- is the contract.

type kilnScheduleInput struct {
	Jobs     [][]int64 `json:"jobs"`
	Cooldown int64     `json:"cooldown"`
}

func prepareKilnSchedule(raw json.RawMessage) (preparedRun, error) {
	if err := requireFields(raw, "jobs", "cooldown"); err != nil {
		return nil, err
	}
	var in kilnScheduleInput
	if err := json.Unmarshal(raw, &in); err != nil {
		return nil, fmt.Errorf("expected {\"jobs\":[[start,end],...],\"cooldown\":int}: %w", err)
	}
	if in.Cooldown < 0 {
		return nil, fmt.Errorf("cooldown must be >= 0, got %d", in.Cooldown)
	}
	starts := make([]int64, len(in.Jobs))
	ends := make([]int64, len(in.Jobs))
	for i, j := range in.Jobs {
		if len(j) != 2 {
			return nil, fmt.Errorf("job %d: expected [start,end], got %v", i, j)
		}
		if j[0] >= j[1] {
			return nil, fmt.Errorf("job %d: start must be < end", i)
		}
		starts[i], ends[i] = j[0], j[1]
	}
	return func() (int64, any) {
		start := time.Now()
		count, chosen := kilnScheduleSolve(starts, ends, in.Cooldown)
		ns := time.Since(start).Nanoseconds()
		return ns, map[string]any{"count": count, "chosen": chosen}
	}, nil
}

// kilnScheduleSolve reuses greedy.go's byEndStartIndex ordering (end asc,
// then start asc, then original index asc): the exact 3-level sort the
// procedure requires, and unrelated to sort.Sort's stability since it is
// handed a total order (ties never reach the "which sort is stable" question
// the spec warns other languages' `std::sort`/Go `sort.Slice` would raise).
//
// end+cooldown is computed in int64 throughout (both are already int64
// fields): with end and cooldown each up to 1e12, the sum reaches 2e12,
// nowhere near overflowing int64 but well past 32-bit range.
func kilnScheduleSolve(starts, ends []int64, cooldown int64) (int, []int) {
	n := len(starts)
	order := make([]int, n)
	for i := range order {
		order[i] = i
	}
	sort.Sort(byEndStartIndex{starts: starts, ends: ends, order: order})

	chosen := make([]int, 0)
	var lastEnd int64 // unread while first==true short-circuits below
	first := true
	for _, idx := range order {
		if first || starts[idx] >= lastEnd+cooldown {
			chosen = append(chosen, idx)
			lastEnd = ends[idx]
			first = false
		}
	}
	sortInts(chosen)
	return len(chosen), chosen
}
