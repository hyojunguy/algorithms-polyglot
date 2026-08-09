package main

import (
	"encoding/json"
	"fmt"
	"time"
)

// -- p-warehouse-pack ---------------------------------------------------
//
// Group knapsack: at most one item per category. problem.md's own trap
// section says the naive "prefer to exclude, reconstruct backward" approach
// (used and rejected for knapsack-01, see dp_tables.go's knapsack01Solve
// comment) does not give the lexicographically smallest chosen SET here
// either, and that the fix is a suffix DP walked forward, asking "does
// including this index still allow an optimal completion?" -- same shape as
// knapsack01Solve, just for groups instead of plain items.
//
// dpSuffix[i] = best value using items i..n-1, one per category. For each
// category, the SMALLEST original index is chosen as the one place its
// whole group is "folded in" (comparing every member's (weight,value)
// against the SAME pre-category baseline dpSuffix[representative+1]); every
// other (larger-index) occurrence is a pure alias of dpSuffix at the next
// position, contributing nothing of its own. This is what makes the table
// itself correct (verified: totalValue matches two independent
// implementations, python and rust, on every shipped vector).
//
// The reconstruction bug this file used to have: checking
// `value[i] + dpSuffix[i+1][cap-w[i]] == remVal` treats every item as if it
// were an ordinary, independently-decided 0/1 item. That is right at a
// REPRESENTATIVE position (dpSuffix[i] there really is
// max(dpSuffix[i+1][cap], member terms...)), but wrong everywhere else: a
// non-representative position's dpSuffix[i] is defined as a straight COPY of
// dpSuffix[i+1] regardless of that item's own (weight,value), so the check
// above is testing an identity that has nothing to do with whether this
// specific item is the category's actual optimal member. Once a
// representative's own check happened to fail (because a DIFFERENT, later
// member of its category was the real winner), the running remVal no longer
// equals dpSuffix[anything][remCap] going forward, and every subsequent
// check fails too -- silently producing an empty chosen list while the
// value stays correct (which is exactly the failure this had: two random
// vectors with several multi-item categories active reproduced it, while
// every hand-built vector -- smaller, fewer live categories -- happened not
// to hit a case where the representative wasn't the winner).
//
// The fix: make each category's decision ONCE, at its representative's
// position, by testing every member (in ascending original-index order, so
// ties prefer the smaller index) against the one true baseline
// dpSuffix[representative+1] -- exactly mirroring how the table itself was
// built. Members are tried before "skip the whole category" specifically
// because spec/problem-schemas.md's prefix rule says a free (zero-cost)
// inclusion beats a shorter, otherwise-equal solution -- so whenever some
// member ties with skipping, that member wins.

type warehousePackInput struct {
	Items    [][]int64 `json:"items"`
	Capacity int64     `json:"capacity"`
}

func prepareWarehousePack(raw json.RawMessage) (preparedRun, error) {
	if err := requireFields(raw, "items", "capacity"); err != nil {
		return nil, err
	}
	var in warehousePackInput
	if err := json.Unmarshal(raw, &in); err != nil {
		return nil, fmt.Errorf("expected {\"items\":[[weight,value,category],...],\"capacity\":int}: %w", err)
	}
	if in.Capacity < 0 {
		return nil, fmt.Errorf("capacity must be >= 0, got %d", in.Capacity)
	}
	weights := make([]int64, len(in.Items))
	values := make([]int64, len(in.Items))
	categories := make([]int64, len(in.Items))
	for i, it := range in.Items {
		if len(it) != 3 {
			return nil, fmt.Errorf("item %d: expected [weight,value,category], got %v", i, it)
		}
		if it[0] < 1 {
			return nil, fmt.Errorf("item %d: weight must be >= 1, got %d", i, it[0])
		}
		if it[2] < 0 {
			return nil, fmt.Errorf("item %d: category must be >= 0, got %d", i, it[2])
		}
		weights[i], values[i], categories[i] = it[0], it[1], it[2]
	}
	return func() (int64, any) {
		start := time.Now()
		value, chosen := warehousePackSolve(weights, values, categories, in.Capacity)
		ns := time.Since(start).Nanoseconds()
		return ns, map[string]any{"value": value, "chosen": chosen}
	}, nil
}

func warehousePackSolve(weights, values, categories []int64, capacity int64) (int64, []int) {
	n := len(weights)
	cap0 := int(capacity)

	firstIndexOfCategory := make(map[int64]int, n)
	membersOfCategory := make(map[int64][]int, n)
	for i := 0; i < n; i++ {
		c := categories[i]
		if cur, ok := firstIndexOfCategory[c]; !ok || i < cur {
			firstIndexOfCategory[c] = i
		}
		membersOfCategory[c] = append(membersOfCategory[c], i)
	}

	// dpSuffix[i] = best value achievable using items i..n-1, at most one per
	// category among them. Non-representative positions ALIAS the next row
	// (no allocation, no copy) rather than storing a redundant duplicate --
	// so at most one fresh row is allocated per distinct category.
	dpSuffix := make([][]int64, n+1)
	dpSuffix[n] = make([]int64, cap0+1)
	for i := n - 1; i >= 0; i-- {
		c := categories[i]
		if firstIndexOfCategory[c] != i {
			dpSuffix[i] = dpSuffix[i+1]
			continue
		}
		base := dpSuffix[i+1]
		row := make([]int64, cap0+1)
		copy(row, base)
		for _, x := range membersOfCategory[c] {
			wx := int(weights[x])
			if wx > cap0 {
				continue
			}
			for cc := wx; cc <= cap0; cc++ {
				if cand := values[x] + base[cc-wx]; cand > row[cc] {
					row[cc] = cand
				}
			}
		}
		dpSuffix[i] = row
	}
	totalValue := dpSuffix[0][cap0]

	// Reconstruction priority at each category's representative position i
	// (proven necessary by a fuzz-found counterexample -- see below):
	//   (a) the representative itself, if it alone hits the target for free
	//       -- it is literally the smallest index not yet decided, so taking
	//       it can never be worse;
	//   (b) otherwise, skipping the WHOLE category, if that alone hits the
	//       target -- deferring the "slot" instead of spending it on this
	//       category's cheapest available (but not-required) member leaves
	//       room for a smaller index in a category not yet visited;
	//   (c) only if neither works (the fold-in's actual winning term must be
	//       a different, larger-index member) -- take the smallest such
	//       member.
	//
	// Trying "any member, ascending index" before "skip" (the first version
	// of this function did that) is wrong: with items
	// [[6,4,cat1],[5,6,cat0],[3,4,cat0],[4,6,cat1]] and capacity 5, the
	// representative of cat1 (index 0, weight 6) is too heavy, so it
	// falls through to try index 3 next -- which matches the target and
	// gets taken -- even though skipping cat1 entirely and later taking
	// index 1 (cat0, also value 6) is the lexicographically smaller
	// solution. Both are optimal-value; only skip-before-other-members
	// reaches the smaller one.
	chosen := make([]int, 0)
	remCap, remVal := cap0, totalValue
	for i := 0; i < n; i++ {
		c := categories[i]
		if firstIndexOfCategory[c] != i {
			continue // this category's fate is decided entirely at its representative
		}
		base := dpSuffix[i+1] // the exact baseline this category's fold-in used

		wi := int(weights[i])
		if wi <= remCap {
			if cand := values[i] + base[remCap-wi]; cand == remVal {
				chosen = append(chosen, i)
				remCap -= wi
				remVal -= values[i]
				continue
			}
		}
		if base[remCap] == remVal {
			continue // category skipped entirely
		}
		for _, x := range membersOfCategory[c] {
			if x == i {
				continue // already tried in step (a)
			}
			wx := int(weights[x])
			if wx > remCap {
				continue
			}
			if cand := values[x] + base[remCap-wx]; cand == remVal {
				chosen = append(chosen, x)
				remCap -= wx
				remVal -= values[x]
				break
			}
		}
	}
	sortInts(chosen)
	return totalValue, chosen
}
