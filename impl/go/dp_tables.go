package main

import (
	"encoding/json"
	"fmt"
	"math"
	"time"
)

// matrix-chain, knapsack-01, subset-sum-dp: split out of dp.go to stay under
// the 400-line-per-file budget. lis/edit-distance/lcs remain in dp.go.

// -- matrix-chain ---------------------------------------------------------

type matrixChainInput struct {
	Dims []int64 `json:"dims"`
}

func prepareMatrixChain(raw json.RawMessage) (preparedRun, error) {
	if err := requireFields(raw, "dims"); err != nil {
		return nil, err
	}
	var in matrixChainInput
	if err := json.Unmarshal(raw, &in); err != nil {
		return nil, fmt.Errorf("expected {\"dims\":[int,...]}: %w", err)
	}
	if len(in.Dims) < 1 {
		return nil, fmt.Errorf("dims must have length n+1 for n>=0 matrices")
	}
	return func() (int64, any) {
		start := time.Now()
		cost, split := matrixChainSolve(in.Dims)
		ns := time.Since(start).Nanoseconds()
		return ns, map[string]any{"cost": cost, "split": split}
	}, nil
}

// matrixChainSolve fills dp[i][j] = min cost to multiply matrices i..j and
// records the optimal split k[i][j]. Iterating k ascending and only
// replacing on strict improvement automatically keeps the smallest k on
// ties, matching SCHEMAS.md without a separate tie-break branch.
func matrixChainSolve(dims []int64) (int64, [][]int) {
	n := len(dims) - 1
	split := make([][]int, 0)
	if n <= 1 {
		return 0, split
	}
	dp := make([][]int64, n)
	kOpt := make([][]int, n)
	for i := range dp {
		dp[i] = make([]int64, n)
		kOpt[i] = make([]int, n)
	}
	for length := 2; length <= n; length++ {
		for i := 0; i+length-1 < n; i++ {
			j := i + length - 1
			dp[i][j] = math.MaxInt64
			for k := i; k < j; k++ {
				cost := dp[i][k] + dp[k+1][j] + dims[i]*dims[k+1]*dims[j+1]
				if cost < dp[i][j] {
					dp[i][j] = cost
					kOpt[i][j] = k
				}
			}
		}
	}
	for i := 0; i < n; i++ {
		for j := i + 1; j < n; j++ {
			split = append(split, []int{i, j, kOpt[i][j]})
		}
	}
	return dp[0][n-1], split
}

// -- knapsack-01 ----------------------------------------------------------

type weightValueInput struct {
	Items    [][]int64 `json:"items"`
	Capacity int64     `json:"capacity"`
}

func parseWeightValue(raw json.RawMessage) (weights, values []int64, capacity int64, err error) {
	if err = requireFields(raw, "items", "capacity"); err != nil {
		return nil, nil, 0, err
	}
	var in weightValueInput
	if err = json.Unmarshal(raw, &in); err != nil {
		return nil, nil, 0, fmt.Errorf("expected {\"items\":[[w,v],...],\"capacity\":int}: %w", err)
	}
	if in.Capacity < 0 {
		return nil, nil, 0, fmt.Errorf("capacity must be >= 0, got %d", in.Capacity)
	}
	weights = make([]int64, len(in.Items))
	values = make([]int64, len(in.Items))
	for i, it := range in.Items {
		if len(it) != 2 {
			return nil, nil, 0, fmt.Errorf("item %d: expected [weight,value], got %v", i, it)
		}
		weights[i], values[i] = it[0], it[1]
	}
	return weights, values, in.Capacity, nil
}

func prepareKnapsack01(raw json.RawMessage) (preparedRun, error) {
	w, v, capacity, err := parseWeightValue(raw)
	if err != nil {
		return nil, err
	}
	return func() (int64, any) {
		start := time.Now()
		value, chosen := knapsack01Solve(w, v, capacity)
		ns := time.Since(start).Nanoseconds()
		return ns, map[string]any{"value": value, "chosen": chosen}
	}, nil
}

// knapsack01Solve builds a suffix DP (dpSuffix[i][w] = best value using
// items i..n-1 at capacity w) so the forward reconstruction below can ask,
// for each index in ascending order, "does including it still hit the exact
// optimum?" -- greedily preferring to include the smaller index whenever
// that holds is exactly what makes the chosen SET the lexicographically
// smallest ascending sequence among all optimal sets.
func knapsack01Solve(w, v []int64, capacity int64) (int64, []int) {
	n := len(w)
	cap0 := int(capacity)
	dpSuffix := make([][]int64, n+1)
	for i := range dpSuffix {
		dpSuffix[i] = make([]int64, cap0+1)
	}
	for i := n - 1; i >= 0; i-- {
		wi := int(w[i])
		for c := 0; c <= cap0; c++ {
			best := dpSuffix[i+1][c]
			if wi <= c {
				if cand := v[i] + dpSuffix[i+1][c-wi]; cand > best {
					best = cand
				}
			}
			dpSuffix[i][c] = best
		}
	}
	totalValue := dpSuffix[0][cap0]

	chosen := make([]int, 0)
	remCap, remVal := cap0, totalValue
	for i := 0; i < n; i++ {
		wi := int(w[i])
		if wi <= remCap && v[i]+dpSuffix[i+1][remCap-wi] == remVal {
			chosen = append(chosen, i)
			remCap -= wi
			remVal -= v[i]
		}
	}
	return totalValue, chosen
}

// -- subset-sum-dp ------------------------------------------------------

func prepareSubsetSumDP(raw json.RawMessage) (preparedRun, error) {
	in, err := parseSubsetSum(raw)
	if err != nil {
		return nil, err
	}
	return func() (int64, any) {
		start := time.Now()
		exists, subset := subsetSumDPSolve(in.A, in.Target)
		ns := time.Since(start).Nanoseconds()
		return ns, map[string]any{"exists": exists, "subset": subset}
	}, nil
}

// subsetSumDPSolve mirrors subsetSumBacktrack's tie-break exactly (see its
// comment) but via a polynomial O(nT) suffix-reachability table instead of
// exponential search, as SCHEMAS.md requires the two to agree on output.
func subsetSumDPSolve(a []int64, target int64) (bool, []int) {
	if target < 0 {
		return false, make([]int, 0)
	}
	n, t := len(a), int(target)
	reach := make([][]bool, n+1)
	for i := range reach {
		reach[i] = make([]bool, t+1)
	}
	reach[n][0] = true
	for i := n - 1; i >= 0; i-- {
		ai := int(a[i])
		for s := 0; s <= t; s++ {
			ok := reach[i+1][s]
			if !ok && ai >= 0 && ai <= s {
				ok = reach[i+1][s-ai]
			}
			reach[i][s] = ok
		}
	}
	if !reach[0][t] {
		return false, make([]int, 0)
	}
	chosen := make([]int, 0)
	rem := t
	for i := 0; i < n; i++ {
		ai := int(a[i])
		if ai >= 0 && ai <= rem && reach[i+1][rem-ai] {
			chosen = append(chosen, i)
			rem -= ai
		}
	}
	return true, chosen
}
