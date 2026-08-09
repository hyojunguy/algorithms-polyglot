// Command runner is the Go implementation of the CONTRACT.md CLI:
//
//	runner --algo <id> --input <path.json> [--repeat N] [--warmup N]
//
// It parses the case file, dispatches to the matching algorithm, times only
// the algorithm body (see preparedRun), and writes one line of sorted-key
// JSON to stdout.
package main

import (
	"encoding/json"
	"flag"
	"fmt"
	"io"
	"os"
)

// caseFile is the CONTRACT.md §2 input envelope. Input is kept as
// json.RawMessage so each algorithm can decode its own §-defined schema.
type caseFile struct {
	CaseID string          `json:"case_id"`
	Algo   string          `json:"algo"`
	Input  json.RawMessage `json:"input"`
}

// preparedRun executes one timed iteration and reports the elapsed
// nanoseconds itself rather than being timed by a generic wrapper. This
// matters for algorithms like karatsuba where the measured window ends
// before a step (digit-array -> decimal string) that a wrapper spanning the
// whole closure call could not exclude.
type preparedRun func() (ns int64, output any)

// preparer decodes+validates raw algorithm input (untimed; a non-nil error
// here is a schema mismatch, exit code 3) and returns a preparedRun closure
// safe to invoke repeat+warmup times against the same parsed input.
type preparer func(raw json.RawMessage) (preparedRun, error)

var registry = map[string]preparer{
	"mergesort":               prepareMergesort,
	"quicksort":               prepareQuicksort,
	"karatsuba":               prepareKaratsuba,
	"fast-exponentiation":     prepareFastExponentiation,
	"n-queens":                prepareNQueens,
	"subset-sum-backtracking": prepareSubsetSumBacktracking,
	"text-segmentation":       prepareTextSegmentation,
	"lis":                     prepareLIS,
	"edit-distance":           prepareEditDistance,
	"lcs":                     prepareLCS,
	"matrix-chain":            prepareMatrixChain,
	"knapsack-01":             prepareKnapsack01,
	"subset-sum-dp":           prepareSubsetSumDP,
	"huffman":                 prepareHuffman,
	"interval-scheduling":     prepareIntervalScheduling,
	"fractional-knapsack":     prepareFractionalKnapsack,
	"bfs":                     prepareBFS,
	"dfs":                     prepareDFS,
	"topological-sort":        prepareTopologicalSort,
	"scc-tarjan":              prepareSCCTarjan,
	"dijkstra":                prepareDijkstra,
	"bellman-ford":            prepareBellmanFord,
	"floyd-warshall":          prepareFloydWarshall,
	"kruskal":                 prepareKruskal,
	"prim":                    preparePrim,
	"edmonds-karp":            prepareEdmondsKarp,

	"p-signal-decay":   prepareSignalDecay,
	"p-kiln-schedule":  prepareKilnSchedule,
	"p-transfer-fare":  prepareTransferFare,
	"p-typeset-lines":  prepareTypesetLines,
	"p-warehouse-pack": prepareWarehousePack,
	"p-ribbon-cut":     prepareRibbonCut,
	"p-tower-shadow":   prepareTowerShadow,
	"p-ledger-merge":   prepareLedgerMerge,
}

func main() {
	os.Exit(run(os.Args[1:]))
}

func run(args []string) int {
	fs := flag.NewFlagSet("runner", flag.ContinueOnError)
	fs.SetOutput(io.Discard) // we print our own error format
	algo := fs.String("algo", "", "algorithm id from spec/algorithms.json")
	input := fs.String("input", "", "case file path, or - for stdin")
	repeat := fs.Int("repeat", 1, "number of timed repetitions")
	warmup := fs.Int("warmup", 0, "number of untimed warmup repetitions")
	if err := fs.Parse(args); err != nil {
		fmt.Fprintln(os.Stderr, err)
		return 2
	}
	if *algo == "" || *input == "" {
		fmt.Fprintln(os.Stderr, "--algo and --input are required")
		return 2
	}
	if *repeat < 1 {
		fmt.Fprintln(os.Stderr, "--repeat must be >= 1")
		return 2
	}
	if *warmup < 0 {
		fmt.Fprintln(os.Stderr, "--warmup must be >= 0")
		return 2
	}

	prep, ok := registry[*algo]
	if !ok {
		fmt.Fprintf(os.Stderr, "unsupported --algo %q\n", *algo)
		return 2
	}

	data, err := readInput(*input)
	if err != nil {
		fmt.Fprintln(os.Stderr, err)
		return 1
	}

	var cf caseFile
	if err := json.Unmarshal(data, &cf); err != nil {
		fmt.Fprintf(os.Stderr, "invalid case file JSON: %v\n", err)
		return 3
	}
	if len(cf.Input) == 0 {
		fmt.Fprintln(os.Stderr, "case file missing \"input\"")
		return 3
	}

	runFn, perr := safePrepare(prep, cf.Input)
	if perr != nil {
		fmt.Fprintln(os.Stderr, perr)
		return 3
	}

	total := *warmup + *repeat
	ns := make([]int64, 0, *repeat)
	var output any
	for i := 0; i < total; i++ {
		d, out, rerr := safeRun(runFn)
		if rerr != nil {
			fmt.Fprintln(os.Stderr, rerr)
			return 1
		}
		if i >= *warmup {
			ns = append(ns, d)
		}
		output = out
	}

	// Emitted from a map so encoding/json sorts keys ascending per
	// CONTRACT.md §4.1; struct field order would not.
	envelope := map[string]any{
		"case_id": cf.CaseID,
		"algo":    *algo,
		"output":  output,
		"ns":      ns,
		"lang":    "go",
	}
	enc := json.NewEncoder(os.Stdout)
	enc.SetEscapeHTML(false)
	if err := enc.Encode(envelope); err != nil {
		fmt.Fprintln(os.Stderr, err)
		return 1
	}
	return 0
}

func readInput(path string) ([]byte, error) {
	if path == "-" {
		return io.ReadAll(os.Stdin)
	}
	return os.ReadFile(path)
}

// safePrepare converts a panic during (untimed) input decoding/validation
// into a schema error (exit 3) instead of crashing the process. Panics here
// are almost always an algorithm assuming a shape the raw JSON did not have.
func safePrepare(p preparer, raw json.RawMessage) (rf preparedRun, err error) {
	defer func() {
		if r := recover(); r != nil {
			rf = nil
			err = fmt.Errorf("input does not match schema: %v", r)
		}
	}()
	return p(raw)
}

// safeRun converts a panic during the timed algorithm body into a runtime
// error (exit 1), matching CONTRACT.md §5's distinction between exit 1
// (runtime failure) and exit 3 (schema mismatch, already handled upstream).
func safeRun(rf preparedRun) (ns int64, output any, err error) {
	defer func() {
		if r := recover(); r != nil {
			err = fmt.Errorf("runtime error: %v", r)
		}
	}()
	ns, output = rf()
	return
}
