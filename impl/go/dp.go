package main

import (
	"encoding/json"
	"fmt"
	"math"
	"sort"
	"time"
)

// -- lis --------------------------------------------------------------------

func prepareLIS(raw json.RawMessage) (preparedRun, error) {
	in, err := parseIntArray(raw)
	if err != nil {
		return nil, err
	}
	return func() (int64, any) {
		start := time.Now()
		length, seq := lisSolve(in.A)
		ns := time.Since(start).Nanoseconds()
		return ns, map[string]any{"length": length, "sequence": seq}
	}, nil
}

// lisSolve finds the strictly increasing subsequence of maximum length whose
// INDEX sequence is lexicographically smallest. The naive O(n log n)
// patience-sort reconstruction (follow predecessor pointers back from the
// final tail) does not guarantee that -- see e.g. a=[1,3,2,4], where it
// reconstructs indices (0,2,3) but (0,1,3) is lexicographically smaller.
//
// Instead: compute g[i] = length of the longest strictly increasing
// subsequence STARTING at i, via patience sort on the reversed, negated
// array (a decreasing-suffix problem becomes an increasing-prefix one).
// Then greedily scan left to right, taking index i whenever g[i] equals the
// still-needed remaining length and a[i] exceeds the last value taken --
// which is always both a valid and lexicographically-smallest choice.
func lisSolve(a []int64) (int, []int64) {
	n := len(a)
	if n == 0 {
		return 0, make([]int64, 0)
	}
	neg := make([]int64, n)
	for k := 0; k < n; k++ {
		neg[k] = -a[n-1-k]
	}
	lens := increasingEndingLengths(neg)
	g := make([]int, n)
	for i := 0; i < n; i++ {
		g[i] = lens[n-1-i]
	}
	length := 0
	for _, v := range g {
		if v > length {
			length = v
		}
	}

	seq := make([]int64, 0, length)
	rem := length
	lastVal := int64(math.MinInt64)
	for i := 0; i < n && rem > 0; i++ {
		if g[i] == rem && a[i] > lastVal {
			seq = append(seq, a[i])
			lastVal = a[i]
			rem--
		}
	}
	return length, seq
}

// increasingEndingLengths[i] = length of the longest strictly increasing
// subsequence of x ending exactly at i. The per-index length is correct
// regardless of which specific earlier elements realize it.
func increasingEndingLengths(x []int64) []int {
	n := len(x)
	tails := make([]int64, 0, n)
	lens := make([]int, n)
	for i, v := range x {
		pos := sort.Search(len(tails), func(k int) bool { return tails[k] >= v })
		if pos == len(tails) {
			tails = append(tails, v)
		} else {
			tails[pos] = v
		}
		lens[i] = pos + 1
	}
	return lens
}

// -- edit-distance ------------------------------------------------------

type twoStringInput struct {
	S string `json:"s"`
	T string `json:"t"`
}

func parseTwoStrings(raw json.RawMessage) (twoStringInput, error) {
	if err := requireFields(raw, "s", "t"); err != nil {
		return twoStringInput{}, err
	}
	var in twoStringInput
	if err := json.Unmarshal(raw, &in); err != nil {
		return in, fmt.Errorf("expected {\"s\":string,\"t\":string}: %w", err)
	}
	return in, nil
}

func prepareEditDistance(raw json.RawMessage) (preparedRun, error) {
	in, err := parseTwoStrings(raw)
	if err != nil {
		return nil, err
	}
	return func() (int64, any) {
		start := time.Now()
		d := editDistance(in.S, in.T)
		ns := time.Since(start).Nanoseconds()
		return ns, map[string]any{"distance": d}
	}, nil
}

// editDistance uses a rolling two-row table: only the distance value is
// required (no path reconstruction), so O(m) space suffices for the O(nm)
// table-fill the contract asks to time.
func editDistance(s, t string) int {
	n, m := len(s), len(t)
	prev := make([]int, m+1)
	curr := make([]int, m+1)
	for j := 0; j <= m; j++ {
		prev[j] = j
	}
	for i := 1; i <= n; i++ {
		curr[0] = i
		for j := 1; j <= m; j++ {
			cost := 1
			if s[i-1] == t[j-1] {
				cost = 0
			}
			curr[j] = minInt(minInt(prev[j]+1, curr[j-1]+1), prev[j-1]+cost)
		}
		prev, curr = curr, prev
	}
	return prev[m]
}

// -- lcs ----------------------------------------------------------------

func prepareLCS(raw json.RawMessage) (preparedRun, error) {
	in, err := parseTwoStrings(raw)
	if err != nil {
		return nil, err
	}
	return func() (int64, any) {
		start := time.Now()
		length, s := lcsSolve(in.S, in.T)
		ns := time.Since(start).Nanoseconds()
		return ns, map[string]any{"length": length, "lcs": s}
	}, nil
}

const byteAlphabet = 256

// lcsSolve computes the LCS length via a suffix DP L[i][j] = LCS(s[i:], t[j:]),
// then reconstructs the lexicographically smallest LCS string greedily: at
// each step, try the smallest byte value c; nextS/nextT give the earliest
// position at or after (i, j) holding c in O(1), and 1+L[p+1][q+1]==L[i][j]
// confirms c can still lead to an optimal completion. Earliest occurrence of
// the smallest usable character, repeated, is exactly lexicographically
// smallest.
func lcsSolve(s, t string) (int, string) {
	n, m := len(s), len(t)
	L := make([][]int32, n+1)
	for i := range L {
		L[i] = make([]int32, m+1)
	}
	for i := n - 1; i >= 0; i-- {
		for j := m - 1; j >= 0; j-- {
			if s[i] == t[j] {
				L[i][j] = L[i+1][j+1] + 1
			} else {
				L[i][j] = int32(maxInt(int(L[i+1][j]), int(L[i][j+1])))
			}
		}
	}
	length := int(L[0][0])
	if length == 0 {
		return 0, ""
	}

	nextS := buildNextOccurrence(s)
	nextT := buildNextOccurrence(t)

	out := make([]byte, 0, length)
	i, j := 0, 0
	for L[i][j] > 0 {
		for c := 0; c < byteAlphabet; c++ {
			p := nextS[i][c]
			q := nextT[j][c]
			if p >= n || q >= m {
				continue
			}
			if 1+int(L[p+1][q+1]) == int(L[i][j]) {
				out = append(out, byte(c))
				i, j = p+1, q+1
				break
			}
		}
	}
	return length, string(out)
}

// buildNextOccurrence[i][c] = smallest index >= i holding byte value c, or
// len(s) as a not-found sentinel.
func buildNextOccurrence(s string) [][byteAlphabet]int {
	n := len(s)
	next := make([][byteAlphabet]int, n+1)
	for c := 0; c < byteAlphabet; c++ {
		next[n][c] = n
	}
	for i := n - 1; i >= 0; i-- {
		next[i] = next[i+1]
		next[i][s[i]] = i
	}
	return next
}

// matrix-chain, knapsack-01, and subset-sum-dp live in dp_tables.go (kept
// this file under the 400-line budget).
