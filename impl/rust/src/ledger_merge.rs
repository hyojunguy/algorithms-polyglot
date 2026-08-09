use crate::common::{as_array, as_usize, get, str_array, time_repeats, AlgoError, Out};
use serde_json::Value;

struct Dsu {
    parent: Vec<usize>,
    rank: Vec<usize>,
}

impl Dsu {
    fn new(n: usize) -> Self {
        Dsu {
            parent: (0..n).collect(),
            rank: vec![0; n],
        }
    }

    /// Iterative find with path compression. Must be iterative: a 50000-deep
    /// alias chain (trap-deep-chain) blows a recursive call stack.
    fn find(&mut self, mut x: usize) -> usize {
        let mut root = x;
        while self.parent[root] != root {
            root = self.parent[root];
        }
        while self.parent[x] != root {
            let next = self.parent[x];
            self.parent[x] = root;
            x = next;
        }
        root
    }

    fn union(&mut self, a: usize, b: usize) {
        let (ra, rb) = (self.find(a), self.find(b));
        if ra == rb {
            return;
        }
        // union by rank: representative choice is left to the algorithm,
        // final ordering is an output-stage concern, not a structural one.
        if self.rank[ra] < self.rank[rb] {
            self.parent[ra] = rb;
        } else if self.rank[ra] > self.rank[rb] {
            self.parent[rb] = ra;
        } else {
            self.parent[rb] = ra;
            self.rank[ra] += 1;
        }
    }
}

fn parse_links(v: &Value) -> Result<Vec<(usize, usize)>, AlgoError> {
    as_array(v)?
        .iter()
        .map(|e| {
            let arr = as_array(e)?;
            if arr.len() != 2 {
                return Err(AlgoError::Schema("expected [a, b] link pair".into()));
            }
            Ok((as_usize(&arr[0])?, as_usize(&arr[1])?))
        })
        .collect()
}

pub fn ledger_merge(input: &Value, warmup: usize, repeat: usize) -> Result<(Out, Vec<u64>), AlgoError> {
    let aliases = str_array(get(input, "aliases")?)?;
    let links = parse_links(get(input, "links")?)?;

    let (groups, ns) = time_repeats(warmup, repeat, || {
        let n = aliases.len();
        let mut dsu = Dsu::new(n);
        for &(a, b) in &links {
            dsu.union(a, b);
        }

        let mut by_root: Vec<Vec<String>> = vec![Vec::new(); n];
        for (i, alias) in aliases.iter().enumerate() {
            let root = dsu.find(i);
            by_root[root].push(alias.clone());
        }

        let mut groups: Vec<Vec<String>> = by_root.into_iter().filter(|g| !g.is_empty()).collect();
        for g in &mut groups {
            // plain byte-order sort — never locale-aware collation
            g.sort_unstable();
        }
        groups.sort_unstable_by(|a, b| a[0].cmp(&b[0]));
        groups
    });

    let mut out = Out::new();
    out.insert(
        "groups".into(),
        Value::Array(
            groups
                .into_iter()
                .map(|g| Value::Array(g.into_iter().map(Value::String).collect()))
                .collect(),
        ),
    );
    Ok((out, ns))
}
