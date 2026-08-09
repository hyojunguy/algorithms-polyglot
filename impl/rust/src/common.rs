use serde_json::Value;
use std::collections::BTreeMap;
use std::time::Instant;

/// Algorithm-body output map. BTreeMap keeps keys sorted per CONTRACT.md §4.
pub type Out = BTreeMap<String, Value>;

/// Distinguishes "input doesn't match this algorithm's schema" (exit 3) from
/// other runtime failures (exit 1). See CONTRACT.md §5.
#[derive(Debug)]
pub enum AlgoError {
    Schema(String),
}

impl std::fmt::Display for AlgoError {
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
        match self {
            AlgoError::Schema(msg) => write!(f, "{msg}"),
        }
    }
}

fn schema_err(msg: impl Into<String>) -> AlgoError {
    AlgoError::Schema(msg.into())
}

pub fn get<'a>(v: &'a Value, key: &str) -> Result<&'a Value, AlgoError> {
    v.get(key)
        .ok_or_else(|| schema_err(format!("missing field `{key}`")))
}

pub fn as_i64(v: &Value) -> Result<i64, AlgoError> {
    v.as_i64()
        .ok_or_else(|| schema_err(format!("expected integer, got {v}")))
}

pub fn as_usize(v: &Value) -> Result<usize, AlgoError> {
    let n = as_i64(v)?;
    usize::try_from(n).map_err(|_| schema_err(format!("expected non-negative integer, got {n}")))
}

pub fn as_bool(v: &Value) -> Result<bool, AlgoError> {
    v.as_bool()
        .ok_or_else(|| schema_err(format!("expected boolean, got {v}")))
}

pub fn as_str(v: &Value) -> Result<&str, AlgoError> {
    v.as_str()
        .ok_or_else(|| schema_err(format!("expected string, got {v}")))
}

pub fn as_array(v: &Value) -> Result<&Vec<Value>, AlgoError> {
    v.as_array()
        .ok_or_else(|| schema_err(format!("expected array, got {v}")))
}

/// Parses a JSON array of integers into `Vec<i64>`.
pub fn int_array(v: &Value) -> Result<Vec<i64>, AlgoError> {
    as_array(v)?.iter().map(as_i64).collect()
}

/// Parses a JSON array of strings.
pub fn str_array(v: &Value) -> Result<Vec<String>, AlgoError> {
    as_array(v)?
        .iter()
        .map(|e| as_str(e).map(|s| s.to_string()))
        .collect()
}

/// Raw, unbuilt graph: vertex count and edge triples. Building the adjacency
/// list from this is part of the timed algorithm body (CONTRACT.md §3).
pub struct RawGraph {
    pub n: usize,
    pub edges: Vec<(usize, usize, i64)>,
}

pub fn parse_graph(v: &Value) -> Result<RawGraph, AlgoError> {
    let n = as_usize(get(v, "n")?)?;
    let edges_v = as_array(get(v, "edges")?)?;
    let mut edges = Vec::with_capacity(edges_v.len());
    for e in edges_v {
        let arr = as_array(e)?;
        if arr.len() < 2 {
            return Err(schema_err("edge needs at least [u, v]"));
        }
        let u = as_usize(&arr[0])?;
        let w = as_usize(&arr[1])?;
        let weight = if arr.len() >= 3 { as_i64(&arr[2])? } else { 1 };
        edges.push((u, w, weight));
    }
    Ok(RawGraph { n, edges })
}

/// Builds a sorted-by-neighbor adjacency list. `directed=false` inserts both
/// directions (input lists undirected edges once, CONTRACT.md §2).
pub fn build_adjacency(g: &RawGraph, directed: bool) -> Vec<Vec<(usize, i64)>> {
    let mut adj: Vec<Vec<(usize, i64)>> = vec![Vec::new(); g.n];
    for &(u, v, w) in &g.edges {
        adj[u].push((v, w));
        if !directed {
            adj[v].push((u, w));
        }
    }
    for list in &mut adj {
        list.sort_unstable_by_key(|&(v, _)| v);
    }
    adj
}

/// Runs `body` `warmup` times (discarded) then `repeat` times, timing only
/// the body itself with `Instant`. Returns the last output plus all ns
/// samples. `repeat` must be >= 1 (enforced by CLI arg validation).
pub fn time_repeats<T, F: FnMut() -> T>(
    warmup: usize,
    repeat: usize,
    mut body: F,
) -> (T, Vec<u64>) {
    for _ in 0..warmup {
        std::hint::black_box(body());
    }
    let mut ns = Vec::with_capacity(repeat);
    let mut last: Option<T> = None;
    for _ in 0..repeat {
        let start = Instant::now();
        let out = body();
        let elapsed = start.elapsed().as_nanos() as u64;
        ns.push(elapsed);
        last = Some(out);
    }
    (last.expect("repeat >= 1"), ns)
}

pub fn i64_arr(v: &[i64]) -> Value {
    Value::Array(v.iter().map(|&x| Value::from(x)).collect())
}

pub fn usize_arr(v: &[usize]) -> Value {
    Value::Array(v.iter().map(|&x| Value::from(x as i64)).collect())
}
