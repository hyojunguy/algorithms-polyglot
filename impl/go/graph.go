package main

import (
	"container/heap"
	"encoding/json"
	"fmt"
	"sort"
	"time"
)

// -- shared graph input parsing (also used by shortestpath.go, mst.go) ------

type graphSourceInput struct {
	Graph    graphJSON `json:"graph"`
	Source   int       `json:"source"`
	Directed bool      `json:"directed"`
}

func parseGraphSource(raw json.RawMessage) (n int, edges []edge, source int, directed bool, err error) {
	if err = requireFields(raw, "graph", "source", "directed"); err != nil {
		return
	}
	var in graphSourceInput
	if err = json.Unmarshal(raw, &in); err != nil {
		err = fmt.Errorf("expected {\"graph\":{...},\"source\":int,\"directed\":bool}: %w", err)
		return
	}
	edges, err = in.Graph.toEdges()
	if err != nil {
		return
	}
	n, source, directed = in.Graph.N, in.Source, in.Directed
	if source < 0 || source >= n {
		err = fmt.Errorf("source %d out of range [0,%d)", source, n)
	}
	return
}

type graphOnlyInput struct {
	Graph    graphJSON `json:"graph"`
	Directed bool      `json:"directed"`
}

// parseGraphOnly requires only "graph": kruskal/prim's schema has no
// "directed" key at all (always undirected), while topological-sort and
// scc-tarjan's does -- the lowest common denominator is checked here, and
// callers that need "directed" present read graphOnlyInput.Directed anyway.
func parseGraphOnly(raw json.RawMessage) (n int, edges []edge, err error) {
	if err = requireFields(raw, "graph"); err != nil {
		return
	}
	var in graphOnlyInput
	if err = json.Unmarshal(raw, &in); err != nil {
		err = fmt.Errorf("expected {\"graph\":{...}}: %w", err)
		return
	}
	edges, err = in.Graph.toEdges()
	n = in.Graph.N
	return
}

// -- bfs / dfs --------------------------------------------------------------

func prepareBFS(raw json.RawMessage) (preparedRun, error) {
	n, edges, source, directed, err := parseGraphSource(raw)
	if err != nil {
		return nil, err
	}
	return func() (int64, any) {
		start := time.Now()
		order, dist := bfsSolve(n, edges, source, directed)
		ns := time.Since(start).Nanoseconds()
		return ns, map[string]any{"order": order, "dist": dist}
	}, nil
}

// bfsSolve reports dist as hop count; edge weights are part of the shared
// graph schema but bfs/dfs are unweighted algorithms and ignore them.
func bfsSolve(n int, edges []edge, source int, directed bool) ([]int, []int64) {
	adj := buildAdjacency(n, edges, directed)
	dist := make([]int64, n)
	for i := range dist {
		dist[i] = -1
	}
	dist[source] = 0
	order := make([]int, 0, n)
	queue := make([]int, 0, n)
	queue = append(queue, source)
	for head := 0; head < len(queue); head++ {
		u := queue[head]
		order = append(order, u)
		for _, nb := range adj[u] {
			if dist[nb.to] == -1 {
				dist[nb.to] = dist[u] + 1
				queue = append(queue, nb.to)
			}
		}
	}
	return order, dist
}

func prepareDFS(raw json.RawMessage) (preparedRun, error) {
	n, edges, source, directed, err := parseGraphSource(raw)
	if err != nil {
		return nil, err
	}
	return func() (int64, any) {
		start := time.Now()
		order, dist := dfsSolve(n, edges, source, directed)
		ns := time.Since(start).Nanoseconds()
		return ns, map[string]any{"order": order, "dist": dist}
	}, nil
}

type dfsFrame struct {
	v int
	d int64
}

// dfsSolve replicates recursive-DFS preorder with an explicit stack: since
// neighbors are visited in ascending order, they must be PUSHED in
// descending order so the smallest comes off the stack (LIFO) next. A
// vertex may be pushed more than once before being marked visited; the
// first pop to find it unvisited is the one that "discovers" it, and its
// depth matches what recursive DFS would have assigned.
func dfsSolve(n int, edges []edge, source int, directed bool) ([]int, []int64) {
	adj := buildAdjacency(n, edges, directed)
	dist := make([]int64, n)
	for i := range dist {
		dist[i] = -1
	}
	visited := make([]bool, n)
	order := make([]int, 0, n)
	stack := make([]dfsFrame, 0, n)
	stack = append(stack, dfsFrame{v: source, d: 0})
	for len(stack) > 0 {
		top := stack[len(stack)-1]
		stack = stack[:len(stack)-1]
		if visited[top.v] {
			continue
		}
		visited[top.v] = true
		dist[top.v] = top.d
		order = append(order, top.v)
		neighbors := adj[top.v]
		for i := len(neighbors) - 1; i >= 0; i-- {
			to := neighbors[i].to
			if !visited[to] {
				stack = append(stack, dfsFrame{v: to, d: top.d + 1})
			}
		}
	}
	return order, dist
}

// -- topological-sort ---------------------------------------------------

func prepareTopologicalSort(raw json.RawMessage) (preparedRun, error) {
	n, edges, err := parseGraphOnly(raw)
	if err != nil {
		return nil, err
	}
	return func() (int64, any) {
		start := time.Now()
		acyclic, order := topologicalSortSolve(n, edges)
		ns := time.Since(start).Nanoseconds()
		return ns, map[string]any{"acyclic": acyclic, "order": order}
	}, nil
}

type intMinHeap []int

func (h intMinHeap) Len() int           { return len(h) }
func (h intMinHeap) Less(i, j int) bool { return h[i] < h[j] }
func (h intMinHeap) Swap(i, j int)      { h[i], h[j] = h[j], h[i] }
func (h *intMinHeap) Push(x any)        { *h = append(*h, x.(int)) }
func (h *intMinHeap) Pop() any {
	old := *h
	n := len(old)
	v := old[n-1]
	*h = old[:n-1]
	return v
}

// topologicalSortSolve is Kahn's algorithm with a min-heap of available
// (zero-indegree) vertices instead of a plain queue/set, so the vertex
// picked next is always the smallest one currently available -- the
// lexicographically-smallest valid order SCHEMAS.md requires.
func topologicalSortSolve(n int, edges []edge) (bool, []int) {
	adj := buildAdjacency(n, edges, true)
	indeg := make([]int, n)
	for u := range adj {
		for _, nb := range adj[u] {
			indeg[nb.to]++
		}
	}
	h := make(intMinHeap, 0, n)
	for v := 0; v < n; v++ {
		if indeg[v] == 0 {
			h = append(h, v)
		}
	}
	heap.Init(&h)

	order := make([]int, 0, n)
	for h.Len() > 0 {
		u := heap.Pop(&h).(int)
		order = append(order, u)
		for _, nb := range adj[u] {
			indeg[nb.to]--
			if indeg[nb.to] == 0 {
				heap.Push(&h, nb.to)
			}
		}
	}
	if len(order) != n {
		return false, make([]int, 0)
	}
	return true, order
}

// -- scc-tarjan -----------------------------------------------------------

func prepareSCCTarjan(raw json.RawMessage) (preparedRun, error) {
	n, edges, err := parseGraphOnly(raw)
	if err != nil {
		return nil, err
	}
	return func() (int64, any) {
		start := time.Now()
		count, components := sccTarjanSolve(n, edges)
		ns := time.Since(start).Nanoseconds()
		return ns, map[string]any{"count": count, "components": components}
	}, nil
}

type byFirstElement [][]int

func (s byFirstElement) Len() int           { return len(s) }
func (s byFirstElement) Less(i, j int) bool { return s[i][0] < s[j][0] }
func (s byFirstElement) Swap(i, j int)      { s[i], s[j] = s[j], s[i] }

type tarjanFrame struct {
	v        int
	childIdx int
}

// sccTarjanSolve is Tarjan's SCC algorithm with the recursion made explicit
// (an iterative call stack) to avoid relying on deep native recursion for
// graphs with up to ~500k vertices. The partition into SCCs is a structural
// property of the graph and does not depend on adjacency iteration order,
// so no extra tie-break bookkeeping is needed beyond sorting the output.
func sccTarjanSolve(n int, edges []edge) (int, [][]int) {
	adj := buildAdjacency(n, edges, true)
	index := make([]int, n)
	low := make([]int, n)
	onStack := make([]bool, n)
	for i := range index {
		index[i] = -1
	}
	sccStack := make([]int, 0, n)
	components := make([][]int, 0)
	counter := 0

	pushRoot := func(s int) {
		index[s] = counter
		low[s] = counter
		counter++
		sccStack = append(sccStack, s)
		onStack[s] = true
	}

	for s := 0; s < n; s++ {
		if index[s] != -1 {
			continue
		}
		pushRoot(s)
		callStack := []tarjanFrame{{v: s, childIdx: 0}}
		for len(callStack) > 0 {
			top := &callStack[len(callStack)-1]
			if top.childIdx < len(adj[top.v]) {
				w := adj[top.v][top.childIdx].to
				top.childIdx++
				switch {
				case index[w] == -1:
					pushRoot(w)
					callStack = append(callStack, tarjanFrame{v: w, childIdx: 0})
				case onStack[w]:
					if index[w] < low[top.v] {
						low[top.v] = index[w]
					}
				}
				continue
			}
			v := top.v
			callStack = callStack[:len(callStack)-1]
			if len(callStack) > 0 {
				parent := &callStack[len(callStack)-1]
				if low[v] < low[parent.v] {
					low[parent.v] = low[v]
				}
			}
			if low[v] == index[v] {
				comp := make([]int, 0)
				for {
					w := sccStack[len(sccStack)-1]
					sccStack = sccStack[:len(sccStack)-1]
					onStack[w] = false
					comp = append(comp, w)
					if w == v {
						break
					}
				}
				sortInts(comp)
				components = append(components, comp)
			}
		}
	}
	sort.Sort(byFirstElement(components))
	return len(components), components
}
