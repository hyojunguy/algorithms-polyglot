package main

import (
	"encoding/json"
	"fmt"
	"math/bits"
	"time"
)

// -- n-queens -------------------------------------------------------------

type nQueensInput struct {
	N int `json:"n"`
}

func prepareNQueens(raw json.RawMessage) (preparedRun, error) {
	if err := requireFields(raw, "n"); err != nil {
		return nil, err
	}
	var in nQueensInput
	if err := json.Unmarshal(raw, &in); err != nil {
		return nil, fmt.Errorf("expected {\"n\":int}: %w", err)
	}
	if in.N < 0 {
		return nil, fmt.Errorf("n must be >= 0, got %d", in.N)
	}
	return func() (int64, any) {
		start := time.Now()
		count, first := solveNQueens(in.N)
		ns := time.Since(start).Nanoseconds()
		return ns, map[string]any{"count": count, "first": first}
	}, nil
}

// solveNQueens tracks used columns/diagonals as bitmasks and, at each row,
// extracts the LOWEST set bit first (bit i == column i), so the very first
// complete placement found is the lexicographically-first solution while
// the full search still runs to completion for the count.
func solveNQueens(n int) (int, []int) {
	full := (1 << uint(n)) - 1
	cols := make([]int, n)
	count := 0
	found := false
	first := make([]int, 0)

	var rec func(row, colsUsed, diag1, diag2 int)
	rec = func(row, colsUsed, diag1, diag2 int) {
		if row == n {
			count++
			if !found {
				found = true
				first = make([]int, n)
				copy(first, cols)
			}
			return
		}
		avail := full &^ (colsUsed | diag1 | diag2)
		for avail != 0 {
			bit := avail & (-avail)
			avail ^= bit
			cols[row] = bits.TrailingZeros(uint(bit))
			rec(row+1, colsUsed|bit, ((diag1|bit)<<1)&full, (diag2|bit)>>1)
		}
	}
	rec(0, 0, 0, 0)
	return count, first
}

// -- subset-sum-backtracking -----------------------------------------------

type subsetSumInput struct {
	A      []int64 `json:"a"`
	Target int64   `json:"target"`
}

func parseSubsetSum(raw json.RawMessage) (subsetSumInput, error) {
	if err := requireFields(raw, "a", "target"); err != nil {
		return subsetSumInput{}, err
	}
	var in subsetSumInput
	if err := json.Unmarshal(raw, &in); err != nil {
		return in, fmt.Errorf("expected {\"a\":[int,...],\"target\":int}: %w", err)
	}
	return in, nil
}

func prepareSubsetSumBacktracking(raw json.RawMessage) (preparedRun, error) {
	in, err := parseSubsetSum(raw)
	if err != nil {
		return nil, err
	}
	return func() (int64, any) {
		start := time.Now()
		exists, subset := subsetSumBacktrack(in.A, in.Target)
		ns := time.Since(start).Nanoseconds()
		return ns, map[string]any{"exists": exists, "subset": subset}
	}, nil
}

// subsetSumBacktrack does a genuine exponential-worst-case DFS (as opposed
// to subset-sum-dp's polynomial table), matching CONTRACT.md §6's
// requirement that each implementation hit its stated complexity class
// rather than quietly reusing the DP. Suffix-sum pruning cuts the practical
// runtime without changing the O(2^n) worst case. Trying "include index i"
// before "exclude index i" at every level is what produces the same
// lexicographically-smallest index set that subset-sum-dp's tie-break
// requires (SCHEMAS.md requires the two to agree on every vector).
func subsetSumBacktrack(a []int64, target int64) (bool, []int) {
	n := len(a)
	suffixSum := make([]int64, n+1)
	for i := n - 1; i >= 0; i-- {
		suffixSum[i] = suffixSum[i+1] + a[i]
	}
	chosen := make([]int, 0)

	var rec func(i int, rem int64) bool
	rec = func(i int, rem int64) bool {
		if rem == 0 {
			return true
		}
		if i >= n || rem < 0 || rem > suffixSum[i] {
			return false
		}
		if a[i] <= rem {
			chosen = append(chosen, i)
			if rec(i+1, rem-a[i]) {
				return true
			}
			chosen = chosen[:len(chosen)-1]
		}
		return rec(i+1, rem)
	}

	if !rec(0, target) {
		return false, make([]int, 0)
	}
	return true, chosen
}

// -- text-segmentation ------------------------------------------------------

type textSegmentationInput struct {
	Text string   `json:"text"`
	Dict []string `json:"dict"`
}

func prepareTextSegmentation(raw json.RawMessage) (preparedRun, error) {
	if err := requireFields(raw, "text", "dict"); err != nil {
		return nil, err
	}
	var in textSegmentationInput
	if err := json.Unmarshal(raw, &in); err != nil {
		return nil, fmt.Errorf("expected {\"text\":string,\"dict\":[string,...]}: %w", err)
	}
	return func() (int64, any) {
		start := time.Now()
		splittable, words := textSegmentation(in.Text, in.Dict)
		ns := time.Since(start).Nanoseconds()
		return ns, map[string]any{"splittable": splittable, "words": words}
	}, nil
}

// textSegmentation memoizes feasibility of text[i:] right-to-left, then
// reconstructs greedily left-to-right: at each position, the shortest
// dictionary word whose remainder is still feasible is exactly the tie-break
// SCHEMAS.md asks for ("첫 단어가 가장 짧은 분할, ... 재귀적").
func textSegmentation(text string, dict []string) (bool, []string) {
	n := len(text)
	dictSet := make(map[string]bool, len(dict))
	maxLen := 0
	for _, w := range dict {
		dictSet[w] = true
		if len(w) > maxLen {
			maxLen = len(w)
		}
	}

	memo := make([]bool, n+1)
	memo[n] = true
	for i := n - 1; i >= 0; i-- {
		limit := minInt(n, i+maxLen)
		for j := i + 1; j <= limit; j++ {
			if memo[j] && dictSet[text[i:j]] {
				memo[i] = true
				break
			}
		}
	}
	if !memo[0] {
		return false, make([]string, 0)
	}

	words := make([]string, 0)
	pos := 0
	for pos < n {
		limit := minInt(n, pos+maxLen)
		for j := pos + 1; j <= limit; j++ {
			if memo[j] && dictSet[text[pos:j]] {
				words = append(words, text[pos:j])
				pos = j
				break
			}
		}
	}
	return true, words
}
