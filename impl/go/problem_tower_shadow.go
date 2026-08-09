package main

import (
	"encoding/json"
	"fmt"
	"time"
)

// -- p-tower-shadow -------------------------------------------------------
//
// Monotonic (strictly decreasing) stack for "distance to next strictly
// greater element". problem.md's whole trap is one character: popping on
// `<` (strict) leaves equal heights on the stack, so a same-height tower
// never counts as blocking; popping on `<=` would let it, which is the
// documented wrong answer. This uses `<` deliberately.

type towerShadowInput struct {
	Heights []int64 `json:"heights"`
}

func prepareTowerShadow(raw json.RawMessage) (preparedRun, error) {
	if err := requireFields(raw, "heights"); err != nil {
		return nil, err
	}
	var in towerShadowInput
	if err := json.Unmarshal(raw, &in); err != nil {
		return nil, fmt.Errorf("expected {\"heights\":[int,...]}: %w", err)
	}
	return func() (int64, any) {
		start := time.Now()
		blocked := towerShadowSolve(in.Heights)
		ns := time.Since(start).Nanoseconds()
		return ns, map[string]any{"blocked": blocked}
	}, nil
}

// towerShadowSolve: indices still on the stack are exactly the towers with
// no answer yet, and the stack is always height-descending -- when a new
// tower j is strictly taller than the stack's top, every tower popped by it
// has j as its nearest blocker (each index pushed and popped at most once,
// so this is O(n) total). Anything left on the stack at the end has no
// taller tower to its right, matching the spec's "없으면 0" via blocked's
// int64 zero value (never overwritten for those indices).
func towerShadowSolve(heights []int64) []int64 {
	n := len(heights)
	blocked := make([]int64, n)
	stack := make([]int, 0, n)
	for i := 0; i < n; i++ {
		for len(stack) > 0 && heights[stack[len(stack)-1]] < heights[i] {
			top := stack[len(stack)-1]
			stack = stack[:len(stack)-1]
			blocked[top] = int64(i - top)
		}
		stack = append(stack, i)
	}
	return blocked
}
