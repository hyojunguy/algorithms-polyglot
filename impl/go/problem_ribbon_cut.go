package main

import (
	"encoding/json"
	"fmt"
	"time"
)

// -- p-ribbon-cut -------------------------------------------------------
//
// Binary search on the ANSWER (piece length), not on the array: the
// predicate "can length L produce >= pieces pieces total" is monotonically
// non-increasing in L (problem.md's own argument), so its truth flips at
// most once and standard binary search finds the boundary.

type ribbonCutInput struct {
	Ribbons []int64 `json:"ribbons"`
	Pieces  int64   `json:"pieces"`
}

func prepareRibbonCut(raw json.RawMessage) (preparedRun, error) {
	if err := requireFields(raw, "ribbons", "pieces"); err != nil {
		return nil, err
	}
	var in ribbonCutInput
	if err := json.Unmarshal(raw, &in); err != nil {
		return nil, fmt.Errorf("expected {\"ribbons\":[int,...],\"pieces\":int}: %w", err)
	}
	if len(in.Ribbons) == 0 {
		return nil, fmt.Errorf("ribbons must be non-empty")
	}
	for i, r := range in.Ribbons {
		if r < 1 {
			return nil, fmt.Errorf("ribbons[%d]=%d must be >= 1", i, r)
		}
	}
	if in.Pieces < 1 {
		return nil, fmt.Errorf("pieces must be >= 1, got %d", in.Pieces)
	}
	return func() (int64, any) {
		start := time.Now()
		length := ribbonCutSolve(in.Ribbons, in.Pieces)
		ns := time.Since(start).Nanoseconds()
		return ns, map[string]any{"length": length}
	}, nil
}

// ribbonCutSolve searches length in [1, max(ribbons)] -- problem.md warns
// against sum(ribbons) as the upper bound (correct, but needlessly widens
// the search and the intermediate arithmetic for no benefit). Starting the
// search at 1 (not 0) sidesteps a floor(x/0) division, and a length that
// never reaches `pieces` pieces total (including length 1) correctly falls
// out of the loop with best left at its zero value.
func ribbonCutSolve(ribbons []int64, pieces int64) int64 {
	var hi int64
	for _, r := range ribbons {
		if r > hi {
			hi = r
		}
	}
	lo := int64(1)
	var best int64
	for lo <= hi {
		mid := lo + (hi-lo)/2
		if piecesAtLength(ribbons, mid, pieces) >= pieces {
			best = mid
			lo = mid + 1
		} else {
			hi = mid - 1
		}
	}
	return best
}

// piecesAtLength sums floor(ribbon/length) across all ribbons, in int64 (a
// worst-case input of 1e5 ribbons at 1e9 each with length 1 sums to 1e14,
// well past 32-bit range) and returns as soon as the running total reaches
// target: cheaper, and it's the safer of the two ways problem.md suggests
// to avoid an overflow-driven false negative on the feasibility check.
func piecesAtLength(ribbons []int64, length, target int64) int64 {
	var total int64
	for _, r := range ribbons {
		total += r / length
		if total >= target {
			return total
		}
	}
	return total
}
