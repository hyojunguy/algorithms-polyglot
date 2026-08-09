use crate::common::{
    as_bool, as_usize, build_adjacency, get, i64_arr, parse_graph, time_repeats, AlgoError, Out,
};
use serde_json::Value;
use std::cmp::Reverse;
use std::collections::BinaryHeap;

/// Adjacency list + binary heap. An adjacency-MATRIX shortcut would violate
/// CONTRACT.md's O((V+E) log V) requirement for dense graphs.
pub fn dijkstra(input: &Value, warmup: usize, repeat: usize) -> Result<(Out, Vec<u64>), AlgoError> {
    let g = parse_graph(get(input, "graph")?)?;
    let source = as_usize(get(input, "source")?)?;
    let directed = as_bool(get(input, "directed")?)?;

    let (dist, ns) = time_repeats(warmup, repeat, || {
        let adj = build_adjacency(&g, directed);
        let n = g.n;
        let mut dist = vec![i64::MAX; n];
        dist[source] = 0;
        let mut heap: BinaryHeap<Reverse<(i64, usize)>> = BinaryHeap::new();
        heap.push(Reverse((0, source)));
        while let Some(Reverse((d, u))) = heap.pop() {
            if d > dist[u] {
                continue;
            }
            for &(v, w) in &adj[u] {
                let nd = d + w;
                if nd < dist[v] {
                    dist[v] = nd;
                    heap.push(Reverse((nd, v)));
                }
            }
        }
        dist.iter()
            .map(|&d| if d == i64::MAX { -1 } else { d })
            .collect::<Vec<i64>>()
    });

    let mut out = Out::new();
    out.insert("dist".into(), i64_arr(&dist));
    Ok((out, ns))
}

const BF_INF: i64 = i64::MAX / 4;

pub fn bellman_ford(
    input: &Value,
    warmup: usize,
    repeat: usize,
) -> Result<(Out, Vec<u64>), AlgoError> {
    let g = parse_graph(get(input, "graph")?)?;
    let source = as_usize(get(input, "source")?)?;

    let ((has_negative_cycle, dist), ns) = time_repeats(warmup, repeat, || {
        let n = g.n;
        let mut dist = vec![BF_INF; n];
        dist[source] = 0;
        for _ in 0..n.saturating_sub(1) {
            let mut changed = false;
            for &(u, v, w) in &g.edges {
                if dist[u] != BF_INF && dist[u] + w < dist[v] {
                    dist[v] = dist[u] + w;
                    changed = true;
                }
            }
            if !changed {
                break;
            }
        }
        let mut has_negative_cycle = false;
        for &(u, v, w) in &g.edges {
            if dist[u] != BF_INF && dist[u] + w < dist[v] {
                has_negative_cycle = true;
                break;
            }
        }
        let dist = if has_negative_cycle {
            Vec::new()
        } else {
            dist.into_iter()
                .map(|d| if d == BF_INF { -1 } else { d })
                .collect()
        };
        (has_negative_cycle, dist)
    });

    let mut out = Out::new();
    out.insert("has_negative_cycle".into(), Value::from(has_negative_cycle));
    out.insert("dist".into(), i64_arr(&dist));
    Ok((out, ns))
}

pub fn floyd_warshall(
    input: &Value,
    warmup: usize,
    repeat: usize,
) -> Result<(Out, Vec<u64>), AlgoError> {
    let g = parse_graph(get(input, "graph")?)?;

    let ((has_negative_cycle, dist), ns) = time_repeats(warmup, repeat, || {
        let n = g.n;
        let mut dist = vec![vec![BF_INF; n]; n];
        for (i, row) in dist.iter_mut().enumerate() {
            row[i] = 0;
        }
        for &(u, v, w) in &g.edges {
            if w < dist[u][v] {
                dist[u][v] = w;
            }
        }
        for k in 0..n {
            for i in 0..n {
                if dist[i][k] == BF_INF {
                    continue;
                }
                for j in 0..n {
                    if dist[k][j] == BF_INF {
                        continue;
                    }
                    let cand = dist[i][k] + dist[k][j];
                    if cand < dist[i][j] {
                        dist[i][j] = cand;
                    }
                }
            }
        }
        let has_negative_cycle = (0..n).any(|i| dist[i][i] < 0);
        let dist = if has_negative_cycle {
            Vec::new()
        } else {
            dist.into_iter()
                .map(|row| {
                    row.into_iter()
                        .map(|d| if d == BF_INF { -1 } else { d })
                        .collect()
                })
                .collect()
        };
        (has_negative_cycle, dist)
    });

    let mut out = Out::new();
    out.insert("has_negative_cycle".into(), Value::from(has_negative_cycle));
    out.insert(
        "dist".into(),
        Value::Array(
            dist.into_iter()
                .map(|row: Vec<i64>| i64_arr(&row))
                .collect(),
        ),
    );
    Ok((out, ns))
}
