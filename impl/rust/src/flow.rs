use crate::common::{as_usize, get, parse_graph, time_repeats, usize_arr, AlgoError, Out};
use serde_json::Value;
use std::collections::VecDeque;

/// Edmonds-Karp: Ford-Fulkerson with BFS-shortest augmenting paths. n is
/// small (bench_n <= 300) so a dense residual-capacity matrix keeps the code
/// simple; the timed body ends when augmenting paths are exhausted, per
/// SCHEMAS.md — `min_cut` is derived afterwards from the final residual
/// graph.
pub fn edmonds_karp(
    input: &Value,
    warmup: usize,
    repeat: usize,
) -> Result<(Out, Vec<u64>), AlgoError> {
    let g = parse_graph(get(input, "graph")?)?;
    let source = as_usize(get(input, "source")?)?;
    let sink = as_usize(get(input, "sink")?)?;

    let ((max_flow, final_cap), ns) = time_repeats(warmup, repeat, || {
        let n = g.n;
        let mut cap = vec![vec![0i64; n]; n];
        for &(u, v, w) in &g.edges {
            cap[u][v] += w;
        }
        let mut max_flow = 0i64;
        loop {
            let mut parent: Vec<i64> = vec![-1; n];
            parent[source] = source as i64;
            let mut q = VecDeque::new();
            q.push_back(source);
            while let Some(u) = q.pop_front() {
                for (v, &c) in cap[u].iter().enumerate() {
                    if parent[v] == -1 && c > 0 {
                        parent[v] = u as i64;
                        q.push_back(v);
                    }
                }
            }
            if parent[sink] == -1 {
                break;
            }
            let mut bottleneck = i64::MAX;
            let mut v = sink;
            while v != source {
                let u = parent[v] as usize;
                bottleneck = bottleneck.min(cap[u][v]);
                v = u;
            }
            let mut v = sink;
            while v != source {
                let u = parent[v] as usize;
                cap[u][v] -= bottleneck;
                cap[v][u] += bottleneck;
                v = u;
            }
            max_flow += bottleneck;
        }
        (max_flow, cap)
    });

    let n = g.n;
    let mut reachable = vec![false; n];
    reachable[source] = true;
    let mut q = VecDeque::new();
    q.push_back(source);
    while let Some(u) = q.pop_front() {
        for (v, &c) in final_cap[u].iter().enumerate() {
            if !reachable[v] && c > 0 {
                reachable[v] = true;
                q.push_back(v);
            }
        }
    }
    let min_cut: Vec<usize> = (0..n).filter(|&i| reachable[i]).collect();

    let mut out = Out::new();
    out.insert("max_flow".into(), Value::from(max_flow));
    out.insert("min_cut".into(), usize_arr(&min_cut));
    Ok((out, ns))
}
