use crate::common::{build_adjacency, get, parse_graph, time_repeats, AlgoError, Out};
use serde_json::Value;
use std::cmp::Reverse;
use std::collections::BinaryHeap;

struct DisjointSet {
    parent: Vec<usize>,
    rank: Vec<u8>,
}

impl DisjointSet {
    fn new(n: usize) -> Self {
        DisjointSet {
            parent: (0..n).collect(),
            rank: vec![0; n],
        }
    }

    fn find(&mut self, x: usize) -> usize {
        if self.parent[x] != x {
            self.parent[x] = self.find(self.parent[x]);
        }
        self.parent[x]
    }

    fn union(&mut self, a: usize, b: usize) -> bool {
        let (ra, rb) = (self.find(a), self.find(b));
        if ra == rb {
            return false;
        }
        match self.rank[ra].cmp(&self.rank[rb]) {
            std::cmp::Ordering::Less => self.parent[ra] = rb,
            std::cmp::Ordering::Greater => self.parent[rb] = ra,
            std::cmp::Ordering::Equal => {
                self.parent[rb] = ra;
                self.rank[ra] += 1;
            }
        }
        true
    }
}

pub fn kruskal(input: &Value, warmup: usize, repeat: usize) -> Result<(Out, Vec<u64>), AlgoError> {
    let g = parse_graph(get(input, "graph")?)?;

    let ((total_weight, components), ns) = time_repeats(warmup, repeat, || {
        let mut edges = g.edges.clone();
        edges.sort_unstable_by_key(|&(_, _, w)| w);
        let mut dsu = DisjointSet::new(g.n);
        let mut total_weight = 0i64;
        for (u, v, w) in edges {
            if dsu.union(u, v) {
                total_weight += w;
            }
        }
        let components = (0..g.n).filter(|&i| dsu.find(i) == i).count() as i64;
        (total_weight, components)
    });

    let mut out = Out::new();
    out.insert("total_weight".into(), Value::from(total_weight));
    out.insert("components".into(), Value::from(components));
    Ok((out, ns))
}

pub fn prim(input: &Value, warmup: usize, repeat: usize) -> Result<(Out, Vec<u64>), AlgoError> {
    let g = parse_graph(get(input, "graph")?)?;

    let ((total_weight, components), ns) = time_repeats(warmup, repeat, || {
        let adj = build_adjacency(&g, false);
        let n = g.n;
        let mut visited = vec![false; n];
        let mut total_weight = 0i64;
        let mut components = 0i64;
        for start in 0..n {
            if visited[start] {
                continue;
            }
            components += 1;
            visited[start] = true;
            let mut heap: BinaryHeap<Reverse<(i64, usize)>> = BinaryHeap::new();
            for &(v, w) in &adj[start] {
                heap.push(Reverse((w, v)));
            }
            while let Some(Reverse((w, v))) = heap.pop() {
                if visited[v] {
                    continue;
                }
                visited[v] = true;
                total_weight += w;
                for &(u2, w2) in &adj[v] {
                    if !visited[u2] {
                        heap.push(Reverse((w2, u2)));
                    }
                }
            }
        }
        (total_weight, components)
    });

    let mut out = Out::new();
    out.insert("total_weight".into(), Value::from(total_weight));
    out.insert("components".into(), Value::from(components));
    Ok((out, ns))
}
