use crate::common::{
    as_bool, as_usize, build_adjacency, get, i64_arr, parse_graph, time_repeats, usize_arr,
    AlgoError, Out,
};
use serde_json::Value;
use std::cmp::Reverse;
use std::collections::{BinaryHeap, VecDeque};

pub fn bfs(input: &Value, warmup: usize, repeat: usize) -> Result<(Out, Vec<u64>), AlgoError> {
    let g = parse_graph(get(input, "graph")?)?;
    let source = as_usize(get(input, "source")?)?;
    let directed = as_bool(get(input, "directed")?)?;

    let ((order, dist), ns) = time_repeats(warmup, repeat, || {
        let adj = build_adjacency(&g, directed);
        let n = g.n;
        let mut dist = vec![-1i64; n];
        let mut order = Vec::new();
        let mut visited = vec![false; n];
        let mut q = VecDeque::new();
        visited[source] = true;
        dist[source] = 0;
        q.push_back(source);
        while let Some(u) = q.pop_front() {
            order.push(u);
            for &(v, _w) in &adj[u] {
                if !visited[v] {
                    visited[v] = true;
                    dist[v] = dist[u] + 1;
                    q.push_back(v);
                }
            }
        }
        (order, dist)
    });

    let mut out = Out::new();
    out.insert("order".into(), usize_arr(&order));
    out.insert("dist".into(), i64_arr(&dist));
    Ok((out, ns))
}

/// Explicit-stack DFS simulating recursion exactly: each frame tracks the
/// next unexplored neighbor index, so the preorder matches naive recursive
/// DFS byte-for-byte. `dist` here is depth in the DFS tree.
pub fn dfs(input: &Value, warmup: usize, repeat: usize) -> Result<(Out, Vec<u64>), AlgoError> {
    let g = parse_graph(get(input, "graph")?)?;
    let source = as_usize(get(input, "source")?)?;
    let directed = as_bool(get(input, "directed")?)?;

    let ((order, dist), ns) = time_repeats(warmup, repeat, || {
        let adj = build_adjacency(&g, directed);
        let n = g.n;
        let mut dist = vec![-1i64; n];
        let mut order = Vec::new();
        let mut visited = vec![false; n];
        let mut stack: Vec<(usize, usize)> = vec![(source, 0)];
        visited[source] = true;
        dist[source] = 0;
        order.push(source);
        while let Some(&(node, pos)) = stack.last() {
            if pos < adj[node].len() {
                let (next, _w) = adj[node][pos];
                stack.last_mut().unwrap().1 += 1;
                if !visited[next] {
                    visited[next] = true;
                    dist[next] = dist[node] + 1;
                    order.push(next);
                    stack.push((next, 0));
                }
            } else {
                stack.pop();
            }
        }
        (order, dist)
    });

    let mut out = Out::new();
    out.insert("order".into(), usize_arr(&order));
    out.insert("dist".into(), i64_arr(&dist));
    Ok((out, ns))
}

pub fn topological_sort(
    input: &Value,
    warmup: usize,
    repeat: usize,
) -> Result<(Out, Vec<u64>), AlgoError> {
    let g = parse_graph(get(input, "graph")?)?;

    let ((acyclic, order), ns) = time_repeats(warmup, repeat, || {
        let adj = build_adjacency(&g, true);
        let n = g.n;
        let mut indeg = vec![0i64; n];
        for edges in &adj {
            for &(v, _w) in edges {
                indeg[v] += 1;
            }
        }
        let mut heap: BinaryHeap<Reverse<usize>> = BinaryHeap::new();
        for (v, &d) in indeg.iter().enumerate() {
            if d == 0 {
                heap.push(Reverse(v));
            }
        }
        let mut order = Vec::with_capacity(n);
        while let Some(Reverse(u)) = heap.pop() {
            order.push(u);
            for &(v, _w) in &adj[u] {
                indeg[v] -= 1;
                if indeg[v] == 0 {
                    heap.push(Reverse(v));
                }
            }
        }
        let acyclic = order.len() == n;
        (acyclic, if acyclic { order } else { Vec::new() })
    });

    let mut out = Out::new();
    out.insert("acyclic".into(), Value::from(acyclic));
    out.insert("order".into(), usize_arr(&order));
    Ok((out, ns))
}

/// Iterative Tarjan's SCC: an explicit call-stack of (node, next-child-index)
/// simulates the recursion so depth can reach the vertex count without
/// blowing the native stack (bench_n up to 500k).
pub fn scc_tarjan(
    input: &Value,
    warmup: usize,
    repeat: usize,
) -> Result<(Out, Vec<u64>), AlgoError> {
    let g = parse_graph(get(input, "graph")?)?;

    let (components, ns) = time_repeats(warmup, repeat, || {
        let adj = build_adjacency(&g, true);
        let n = g.n;
        let mut indices = vec![usize::MAX; n];
        let mut lowlink = vec![0usize; n];
        let mut on_stack = vec![false; n];
        let mut scc_stack: Vec<usize> = Vec::new();
        let mut components: Vec<Vec<usize>> = Vec::new();
        let mut counter = 0usize;

        for start in 0..n {
            if indices[start] != usize::MAX {
                continue;
            }
            let mut call_stack: Vec<(usize, usize)> = vec![(start, 0)];
            indices[start] = counter;
            lowlink[start] = counter;
            counter += 1;
            scc_stack.push(start);
            on_stack[start] = true;

            while let Some(&(v, pi)) = call_stack.last() {
                if pi < adj[v].len() {
                    let (w, _weight) = adj[v][pi];
                    call_stack.last_mut().unwrap().1 += 1;
                    if indices[w] == usize::MAX {
                        indices[w] = counter;
                        lowlink[w] = counter;
                        counter += 1;
                        scc_stack.push(w);
                        on_stack[w] = true;
                        call_stack.push((w, 0));
                    } else if on_stack[w] {
                        lowlink[v] = lowlink[v].min(indices[w]);
                    }
                } else {
                    call_stack.pop();
                    if let Some(&(parent, _)) = call_stack.last() {
                        lowlink[parent] = lowlink[parent].min(lowlink[v]);
                    }
                    if lowlink[v] == indices[v] {
                        let mut comp = Vec::new();
                        loop {
                            let w = scc_stack.pop().unwrap();
                            on_stack[w] = false;
                            comp.push(w);
                            if w == v {
                                break;
                            }
                        }
                        comp.sort_unstable();
                        components.push(comp);
                    }
                }
            }
        }
        components.sort_unstable_by_key(|c| c[0]);
        components
    });

    let mut out = Out::new();
    out.insert("count".into(), Value::from(components.len() as i64));
    out.insert(
        "components".into(),
        Value::Array(components.into_iter().map(|c| usize_arr(&c)).collect()),
    );
    Ok((out, ns))
}
