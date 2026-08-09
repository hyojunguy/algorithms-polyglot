package main

import (
	"encoding/json"
	"fmt"
	"time"
)

// -- p-signal-decay -----------------------------------------------------
//
// spec/problem-schemas.md: count pairs i<j with strength[i] >= 2*strength[j].
// problems/p-signal-decay/problem.md's trap is that this is NOT the classic
// inversion-count merge (a single comparison L[a] > R[b] cannot answer both
// "is it an inversion" and "is it >= 2x" at once), so the cross-pair count is
// done with its own two-pointer scan over the two already-sorted halves
// BEFORE they are merged, then the merge proceeds as usual.

type signalDecayInput struct {
	Strength []int64 `json:"strength"`
}

func prepareSignalDecay(raw json.RawMessage) (preparedRun, error) {
	if err := requireFields(raw, "strength"); err != nil {
		return nil, err
	}
	var in signalDecayInput
	if err := json.Unmarshal(raw, &in); err != nil {
		return nil, fmt.Errorf("expected {\"strength\":[int,...]}: %w", err)
	}
	return func() (int64, any) {
		start := time.Now()
		a := make([]int64, len(in.Strength))
		copy(a, in.Strength)
		buf := make([]int64, len(a))
		pairs := countDecayPairs(a, buf, 0, len(a))
		ns := time.Since(start).Nanoseconds()
		return ns, map[string]any{"pairs": pairs}
	}, nil
}

// countDecayPairs is a mergesort that additionally accumulates the count of
// cross pairs (i in left half, j in right half) with a[i] >= 2*a[j]. pairs is
// int64: with n up to 200000 and all-equal/all-zero input, the total climbs
// past 2*10^10, well outside int32/int range on some platforms if it were
// ever narrowed -- it never is here.
func countDecayPairs(a, buf []int64, lo, hi int) int64 {
	if hi-lo < 2 {
		return 0
	}
	mid := lo + (hi-lo)/2
	var count int64
	count += countDecayPairs(a, buf, lo, mid)
	count += countDecayPairs(a, buf, mid, hi)
	// Both halves are sorted ascending at this point (by the recursive calls
	// above), which is what the two-pointer scan below relies on.
	count += countCrossDecayPairs(a, lo, mid, hi)

	i, j, k := lo, mid, lo
	for i < mid && j < hi {
		if a[i] <= a[j] {
			buf[k] = a[i]
			i++
		} else {
			buf[k] = a[j]
			j++
		}
		k++
	}
	for i < mid {
		buf[k] = a[i]
		i++
		k++
	}
	for j < hi {
		buf[k] = a[j]
		j++
		k++
	}
	copy(a[lo:hi], buf[lo:hi])
	return count
}

// countCrossDecayPairs counts pairs (i in [lo,mid), j in [mid,hi)) with
// a[i] >= 2*a[j], given both subranges already sorted ascending. For a fixed
// j, the qualifying i's form a suffix of [lo,mid) (since a[i] is ascending,
// "a[i] >= threshold" is a suffix condition); as j advances, a[j] is
// non-decreasing so the threshold 2*a[j] is non-decreasing, so the suffix's
// start index p is non-decreasing too. That lets a single pointer p sweep
// [lo,mid) once across the whole j loop, giving O(nL+nR) total instead of
// O(nL*nR).
func countCrossDecayPairs(a []int64, lo, mid, hi int) int64 {
	var count int64
	p := lo
	for j := mid; j < hi; j++ {
		threshold := 2 * a[j] // a[j] <= 1e9, so 2*a[j] <= 2e9: fits easily in int64.
		for p < mid && a[p] < threshold {
			p++
		}
		count += int64(mid - p)
	}
	return count
}
