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
// The fix that was here (deciding each category ONCE at its representative,
// trying representative-then-skip-then-other-members) is ALSO wrong: skip
// vs. a free member is not a fixed priority. Counterexample
// (vectors/p-warehouse-pack/trap-free-item-earlier.json):
// items=[[6,1,cat0],[2,0,cat0],[5,0,cat0],[1,5,cat2],[2,0,cat0]], capacity 5.
// cat0's representative (index 0, weight 6) is too heavy; skipping cat0
// ties with taking free index 1 (weight 2, value 0) for reaching the
// target. Skipping defers to cat2's index 3, giving chosen=[3]; taking the
// free item now gives chosen=[1,3], which is smaller (element 0: 1 < 3).
// Whether skip or a free member wins depends on what a not-yet-visited
// category can offer -- not decidable by a fixed per-category priority.
//
// The actual fix: don't decide a category as a whole. Test every item i in
// strict ascending original-index order (the same forward-greedy shape
// knapsack01Solve uses), asking "does including i still leave an optimal
// completion?" via `groupSuffixValueAt`, freshly computed over EXACTLY the
// range [i+1, n) with category(i) and every already-committed category
// excluded. "Freshly computed over exactly that range" matters: a single
// shared table's fold-in point for some OTHER category d is only valid as
// the value AT POSITION 0 of whatever range it was built over. Sharing it
// across queries at different positions (which is what both this file's
// previous version and an earlier attempt at this exact fix did) drops any
// occurrence of d that is >= the query position but comes after d's
// global-smallest occurrence, whenever that smallest occurrence is < the
// query position -- which is common once several categories interleave (it
// passed all ten original vectors, which happen not to interleave enough to
// expose it, but failed immediately on two independently-generated random
// vectors with this fix's first attempt). Rebuilding fresh, scoped to
// [i+1, n) every time, sidesteps this: the representative computed within
// that fresh call is always valid for a query at exactly that call's own
// start.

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

	used := make(map[int64]bool, len(membersOfCategory))
	chosen := make([]int, 0)
	remCap, remVal := cap0, totalValue
	for i := 0; i < n; i++ {
		c := categories[i]
		if used[c] {
			continue
		}
		wi := int(weights[i])
		if wi > remCap {
			continue
		}
		excluded := make(map[int64]bool, len(used)+1)
		for k := range used {
			excluded[k] = true
		}
		excluded[c] = true
		rest := groupSuffixValueAt(weights, values, categories, cap0, i+1, n, excluded)
		if cand := values[i] + rest[remCap-wi]; cand == remVal {
			chosen = append(chosen, i)
			remCap -= wi
			remVal -= values[i]
			used[c] = true
		}
		// No match: move on with remCap/remVal unchanged. Safe because
		// `rest` excludes c at every position within [i+1,n) -- taking a
		// different item there can't change what item i itself could have
		// contributed, and c's fate is retried at its next occurrence, if any.
	}
	sortInts(chosen)
	return totalValue, chosen
}

// groupSuffixValueAt returns the best-value row (indexed by capacity)
// achievable using items lo..n-1, at most one per category among them, with
// every category in `excluded` treated as entirely absent. The
// representative (fold-in point) for each surviving category is its
// smallest index WITHIN [lo, n) -- recomputed fresh for this specific call,
// which is what makes the result valid for a query at exactly position lo
// (see the file-level comment for why a table built once and queried at
// multiple positions is not sound here).
//
// Implemented as a single array walked backward from n-1 to lo (not a full
// table) since only the value at lo is ever needed: `base` is snapshotted
// right before a fold-in and read from, while `dp` accumulates the max in
// place -- the same recurrence as the main table above, just scoped to a
// sub-range and returning only its start value.
func groupSuffixValueAt(weights, values, categories []int64, cap0, lo, n int, excluded map[int64]bool) []int64 {
	firstIdx := make(map[int64]int)
	members := make(map[int64][]int)
	for i := lo; i < n; i++ {
		c := categories[i]
		if excluded[c] {
			continue
		}
		if cur, ok := firstIdx[c]; !ok || i < cur {
			firstIdx[c] = i
		}
		members[c] = append(members[c], i)
	}

	dp := make([]int64, cap0+1)
	for i := n - 1; i >= lo; i-- {
		c := categories[i]
		if excluded[c] || firstIdx[c] != i {
			continue // pure pass-through: dp unchanged
		}
		base := make([]int64, cap0+1)
		copy(base, dp)
		for _, x := range members[c] {
			wx := int(weights[x])
			if wx > cap0 {
				continue
			}
			for cc := wx; cc <= cap0; cc++ {
				if cand := values[x] + base[cc-wx]; cand > dp[cc] {
					dp[cc] = cand
				}
			}
		}
	}
	return dp
}
