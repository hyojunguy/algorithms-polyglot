use crate::common::{as_array, as_i64, as_usize, get, time_repeats, AlgoError, Out};
use serde_json::Value;
use std::cmp::Reverse;
use std::collections::{BinaryHeap, HashMap};

struct RawEdge {
    u: usize,
    v: usize,
    line: i64,
    cost: i64,
}

fn parse_edges(v: &Value) -> Result<Vec<RawEdge>, AlgoError> {
    as_array(v)?
        .iter()
        .map(|e| {
            let arr = as_array(e)?;
            if arr.len() != 4 {
                return Err(AlgoError::Schema("expected [u, v, line, cost] quad".into()));
            }
            Ok(RawEdge {
                u: as_usize(&arr[0])?,
                v: as_usize(&arr[1])?,
                line: as_i64(&arr[2])?,
                cost: as_i64(&arr[3])?,
            })
        })
        .collect()
}

/// State-expanded Dijkstra: a plain "cheapest cost to reach v" state is
/// insufficient because the LINE just ridden changes the cost of the next
/// hop (transfer fee). The state becomes (vertex, last line), using `None`
/// for "haven't ridden anything yet" — an Option avoids ever needing a
/// sentinel line id that might collide with a real one. State count is
/// bounded by edge count, not vertex*line count.
pub fn transfer_fare(input: &Value, warmup: usize, repeat: usize) -> Result<(Out, Vec<u64>), AlgoError> {
    let n = as_usize(get(input, "n")?)?;
    let edges = parse_edges(get(input, "edges")?)?;
    let transfer = as_i64(get(input, "transfer")?)?;
    let source = as_usize(get(input, "source")?)?;
    let target = as_usize(get(input, "target")?)?;

    let (cost, ns) = time_repeats(warmup, repeat, || {
        let mut adj: Vec<Vec<(usize, i64, i64)>> = vec![Vec::new(); n];
        for e in &edges {
            adj[e.u].push((e.v, e.line, e.cost));
            adj[e.v].push((e.u, e.line, e.cost));
        }

        if source == target {
            return 0i64;
        }

        let mut dist: HashMap<(usize, Option<i64>), i64> = HashMap::new();
        let mut heap: BinaryHeap<Reverse<(i64, usize, Option<i64>)>> = BinaryHeap::new();
        dist.insert((source, None), 0);
        heap.push(Reverse((0, source, None)));

        let mut answer: i64 = -1;
        while let Some(Reverse((d, u, last_line))) = heap.pop() {
            if u == target {
                answer = d;
                break;
            }
            if let Some(&best) = dist.get(&(u, last_line)) {
                if d > best {
                    continue;
                }
            }
            for &(v, line, cost) in &adj[u] {
                let transfer_fee = match last_line {
                    None => 0,
                    Some(l) if l == line => 0,
                    Some(_) => transfer,
                };
                let nd = d + cost + transfer_fee;
                let key = (v, Some(line));
                let better = match dist.get(&key) {
                    Some(&old) => nd < old,
                    None => true,
                };
                if better {
                    dist.insert(key, nd);
                    heap.push(Reverse((nd, v, Some(line))));
                }
            }
        }

        answer
    });

    let mut out = Out::new();
    out.insert("cost".into(), Value::from(cost));
    Ok((out, ns))
}
