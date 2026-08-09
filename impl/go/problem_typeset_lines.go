package main

import (
	"encoding/json"
	"fmt"
	"time"
)

// -- p-typeset-lines --------------------------------------------------------
//
// Split DP: best[i] = min cost to typeset words[i:], with the last line
// costing 0 instead of slack^3. problem.md's own derivation says to define
// this backwards ("마지막 줄이 어디인지는 분할이 끝나 봐야 안다"), so best is
// filled from n down to 0 and the j==n branch (this candidate line runs to
// the very end) is exactly the one that's free.

type typesetLinesInput struct {
	Widths    []int64 `json:"widths"`
	LineWidth int64   `json:"line_width"`
}

func prepareTypesetLines(raw json.RawMessage) (preparedRun, error) {
	if err := requireFields(raw, "widths", "line_width"); err != nil {
		return nil, err
	}
	var in typesetLinesInput
	if err := json.Unmarshal(raw, &in); err != nil {
		return nil, fmt.Errorf("expected {\"widths\":[int,...],\"line_width\":int}: %w", err)
	}
	if in.LineWidth <= 0 {
		return nil, fmt.Errorf("line_width must be > 0, got %d", in.LineWidth)
	}
	for i, w := range in.Widths {
		if w <= 0 || w > in.LineWidth {
			return nil, fmt.Errorf("widths[%d]=%d must satisfy 0 < w <= line_width=%d", i, w, in.LineWidth)
		}
	}
	return func() (int64, any) {
		start := time.Now()
		cost, breaks := typesetLinesSolve(in.Widths, in.LineWidth)
		ns := time.Since(start).Nanoseconds()
		return ns, map[string]any{"cost": cost, "breaks": breaks}
	}, nil
}

// typesetLinesSolve fills best[i] (i from n down to 0) and, for each i,
// records in nextJ[i] the SMALLEST j achieving that minimum -- not merely an
// optimal one. Scanning j ascending and updating only on strict improvement
// (`<`, never `<=`) is what pins nextJ[i] to the smallest optimal j; per
// problem.md, that single-character choice is what makes the reconstructed
// breaks sequence lexicographically smallest, because fixing the smallest
// feasible next break at every position is exactly the greedy that produces
// the lexicographically smallest sequence overall (the first index where two
// optimal solutions could differ is decided in favor of the smaller value,
// at every step, all the way through).
//
// slack can be up to line_width (<=1e4), so slack^3 can be ~1e12, and best[i]
// accumulates up to n (<=5000) of those: both are carried in int64 to stay
// clear of 32-bit range.
func typesetLinesSolve(widths []int64, lineWidth int64) (int64, []int) {
	n := len(widths)
	if n == 0 {
		return 0, make([]int, 0)
	}
	const inf = int64(1) << 62
	best := make([]int64, n+1)
	nextJ := make([]int, n+1)
	best[n] = 0
	for i := n - 1; i >= 0; i-- {
		best[i] = inf
		nextJ[i] = -1
		var sum int64
		for j := i + 1; j <= n; j++ {
			sum += widths[j-1]
			width := sum + int64(j-i-1) // one space between each pair of words, none trailing
			if width > lineWidth {
				break // sum only grows as j increases, so every later j is infeasible too
			}
			var lineCost int64
			if j != n {
				slack := lineWidth - width
				lineCost = slack * slack * slack
			}
			total := lineCost + best[j]
			if total < best[i] {
				best[i] = total
				nextJ[i] = j
			}
		}
	}

	breaks := make([]int, 0)
	pos := 0
	for pos < n {
		breaks = append(breaks, pos)
		pos = nextJ[pos]
	}
	return best[0], breaks
}
