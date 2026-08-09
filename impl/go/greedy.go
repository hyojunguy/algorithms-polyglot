package main

import (
	"container/heap"
	"encoding/json"
	"fmt"
	"math/big"
	"math/bits"
	"sort"
	"time"
)

// -- huffman --------------------------------------------------------------

type huffmanInput struct {
	Freq [][]int64 `json:"freq"`
}

func prepareHuffman(raw json.RawMessage) (preparedRun, error) {
	if err := requireFields(raw, "freq"); err != nil {
		return nil, err
	}
	var in huffmanInput
	if err := json.Unmarshal(raw, &in); err != nil {
		return nil, fmt.Errorf("expected {\"freq\":[[symbol,count],...]}: %w", err)
	}
	symbols := make([]int64, len(in.Freq))
	counts := make([]int64, len(in.Freq))
	seen := make(map[int64]bool, len(in.Freq))
	for i, f := range in.Freq {
		if len(f) != 2 {
			return nil, fmt.Errorf("freq entry %d: expected [symbol,count], got %v", i, f)
		}
		if seen[f[0]] {
			return nil, fmt.Errorf("duplicate symbol %d", f[0])
		}
		seen[f[0]] = true
		symbols[i], counts[i] = f[0], f[1]
	}
	return func() (int64, any) {
		start := time.Now()
		totalBits, lengths := huffmanSolve(symbols, counts)
		ns := time.Since(start).Nanoseconds()
		return ns, map[string]any{"total_bits": totalBits, "lengths": lengths}
	}, nil
}

type huffNode struct {
	count       int64
	seq         int // canonical tie-break: creation order (leaves in input order, then merges)
	symbol      int64
	isLeaf      bool
	left, right *huffNode
}

type huffHeap []*huffNode

func (h huffHeap) Len() int { return len(h) }
func (h huffHeap) Less(i, j int) bool {
	if h[i].count != h[j].count {
		return h[i].count < h[j].count
	}
	return h[i].seq < h[j].seq
}
func (h huffHeap) Swap(i, j int) { h[i], h[j] = h[j], h[i] }
func (h *huffHeap) Push(x any)   { *h = append(*h, x.(*huffNode)) }
func (h *huffHeap) Pop() any {
	old := *h
	n := len(old)
	item := old[n-1]
	*h = old[:n-1]
	return item
}

// huffmanSolve: only the multiset of code LENGTHS is a structural invariant
// of Huffman coding when frequencies tie -- the tree SHAPE is not. To make
// six independent implementations agree on the per-symbol length exactly, a
// canonical tie-break is required, not just "some optimal tree": priority is
// (count, seq) with seq assigned by creation order (input-array order for
// the original leaves, then increasing for every merge). This is the
// standard heapq-with-counter idiom, made explicit here as a contract.
func huffmanSolve(symbols, counts []int64) (int64, [][]int64) {
	k := len(symbols)
	if k == 0 {
		return 0, make([][]int64, 0)
	}
	if k == 1 {
		return counts[0], [][]int64{{symbols[0], 1}}
	}
	h := make(huffHeap, k)
	for i := 0; i < k; i++ {
		h[i] = &huffNode{count: counts[i], seq: i, symbol: symbols[i], isLeaf: true}
	}
	heap.Init(&h)
	seq := k
	for h.Len() > 1 {
		a := heap.Pop(&h).(*huffNode)
		b := heap.Pop(&h).(*huffNode)
		heap.Push(&h, &huffNode{count: a.count + b.count, seq: seq, left: a, right: b})
		seq++
	}
	root := heap.Pop(&h).(*huffNode)

	lengths := make(map[int64]int, k)
	var assign func(n *huffNode, depth int)
	assign = func(n *huffNode, depth int) {
		if n.isLeaf {
			lengths[n.symbol] = depth
			return
		}
		assign(n.left, depth+1)
		assign(n.right, depth+1)
	}
	assign(root, 0)

	countBySymbol := make(map[int64]int64, k)
	for i := 0; i < k; i++ {
		countBySymbol[symbols[i]] = counts[i]
	}
	syms := make([]int64, 0, k)
	for s := range lengths {
		syms = append(syms, s)
	}
	sortInt64s(syms)

	out := make([][]int64, 0, k)
	var totalBits int64
	for _, s := range syms {
		l := int64(lengths[s])
		out = append(out, []int64{s, l})
		totalBits += countBySymbol[s] * l
	}
	return totalBits, out
}

// -- interval-scheduling ----------------------------------------------------

type intervalsInput struct {
	Intervals [][]int64 `json:"intervals"`
}

func prepareIntervalScheduling(raw json.RawMessage) (preparedRun, error) {
	if err := requireFields(raw, "intervals"); err != nil {
		return nil, err
	}
	var in intervalsInput
	if err := json.Unmarshal(raw, &in); err != nil {
		return nil, fmt.Errorf("expected {\"intervals\":[[start,end],...]}: %w", err)
	}
	starts := make([]int64, len(in.Intervals))
	ends := make([]int64, len(in.Intervals))
	for i, iv := range in.Intervals {
		if len(iv) != 2 {
			return nil, fmt.Errorf("interval %d: expected [start,end], got %v", i, iv)
		}
		if iv[0] >= iv[1] {
			return nil, fmt.Errorf("interval %d: start must be < end", i)
		}
		starts[i], ends[i] = iv[0], iv[1]
	}
	return func() (int64, any) {
		start := time.Now()
		count, chosen := intervalSchedulingSolve(starts, ends)
		ns := time.Since(start).Nanoseconds()
		return ns, map[string]any{"count": count, "chosen": chosen}
	}, nil
}

type byEndStartIndex struct {
	starts, ends []int64
	order        []int
}

func (o byEndStartIndex) Len() int { return len(o.order) }
func (o byEndStartIndex) Less(i, j int) bool {
	a, b := o.order[i], o.order[j]
	if o.ends[a] != o.ends[b] {
		return o.ends[a] < o.ends[b]
	}
	if o.starts[a] != o.starts[b] {
		return o.starts[a] < o.starts[b]
	}
	return a < b
}
func (o byEndStartIndex) Swap(i, j int) { o.order[i], o.order[j] = o.order[j], o.order[i] }

// intervalSchedulingSolve: classic activity-selection greedy. Sorting by
// (end, start, original-index) before scanning is what makes the selection
// deterministic across languages when several intervals share an end time.
func intervalSchedulingSolve(starts, ends []int64) (int, []int) {
	n := len(starts)
	order := make([]int, n)
	for i := range order {
		order[i] = i
	}
	sort.Sort(byEndStartIndex{starts: starts, ends: ends, order: order})

	chosen := make([]int, 0)
	var lastEnd int64 // unread while first==true short-circuits below; never indexes starts[0]
	first := true
	for _, idx := range order {
		if first || starts[idx] >= lastEnd {
			chosen = append(chosen, idx)
			lastEnd = ends[idx]
			first = false
		}
	}
	sortInts(chosen)
	return len(chosen), chosen
}

// -- fractional-knapsack ----------------------------------------------------

func prepareFractionalKnapsack(raw json.RawMessage) (preparedRun, error) {
	w, v, capacity, err := parseWeightValue(raw)
	if err != nil {
		return nil, err
	}
	return func() (int64, any) {
		start := time.Now()
		valueX1000 := fractionalKnapsackSolve(w, v, capacity)
		ns := time.Since(start).Nanoseconds()
		return ns, map[string]any{"value_x1000": valueX1000}
	}, nil
}

type byRatioDesc struct {
	w, v  []int64
	order []int
}

func (o byRatioDesc) Len() int { return len(o.order) }
func (o byRatioDesc) Less(i, j int) bool {
	a, b := o.order[i], o.order[j]
	// v[a]/w[a] > v[b]/w[b]  <=>  v[a]*w[b] > v[b]*w[a], compared via exact
	// 128-bit products (bits.Mul64) so no float rounding can shift the sort
	// order between language implementations.
	return mulCompare(o.v[a], o.w[b], o.v[b], o.w[a]) > 0
}
func (o byRatioDesc) Swap(i, j int) { o.order[i], o.order[j] = o.order[j], o.order[i] }

func mulCompare(a1, b1, a2, b2 int64) int {
	h1, l1 := bits.Mul64(uint64(a1), uint64(b1))
	h2, l2 := bits.Mul64(uint64(a2), uint64(b2))
	if h1 != h2 {
		if h1 < h2 {
			return -1
		}
		return 1
	}
	if l1 != l2 {
		if l1 < l2 {
			return -1
		}
		return 1
	}
	return 0
}

// fractionalKnapsackSolve accumulates value*1000 in int64 for whole items
// (safe at realistic benchmark magnitudes) and only reaches for big.Int on
// the single partial item, where remCap*value*1000 is a genuine
// three-factor overflow risk that plain int64 cannot absorb.
func fractionalKnapsackSolve(w, v []int64, capacity int64) int64 {
	n := len(w)
	order := make([]int, n)
	for i := range order {
		order[i] = i
	}
	sort.Sort(byRatioDesc{w: w, v: v, order: order})

	remCap := capacity
	var total int64
	for _, idx := range order {
		if remCap <= 0 {
			break
		}
		if w[idx] <= remCap {
			total += v[idx] * 1000
			remCap -= w[idx]
		} else {
			total += partialValueX1000(remCap, v[idx], w[idx])
			remCap = 0
		}
	}
	return total
}

func partialValueX1000(remCap, value, weight int64) int64 {
	num := new(big.Int).Mul(big.NewInt(remCap), big.NewInt(value))
	num.Mul(num, big.NewInt(1000))
	q := new(big.Int).Quo(num, big.NewInt(weight))
	return q.Int64()
}
