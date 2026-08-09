mod arithmetic;
mod backtracking;
mod common;
mod dp;
mod flow;
mod graph;
mod greedy;
mod kiln_schedule;
mod ledger_merge;
mod mst;
mod ribbon_cut;
mod shortest_path;
mod signal_decay;
mod sorting;
mod tower_shadow;
mod transfer_fare;
mod typeset_lines;
mod warehouse_pack;

use common::{as_str, get, AlgoError, Out};
use serde_json::Value;
use std::io::Read;
use std::panic::{catch_unwind, AssertUnwindSafe};

const ALGO_IDS: &[&str] = &[
    "mergesort",
    "quicksort",
    "karatsuba",
    "fast-exponentiation",
    "n-queens",
    "subset-sum-backtracking",
    "text-segmentation",
    "lis",
    "edit-distance",
    "lcs",
    "matrix-chain",
    "knapsack-01",
    "subset-sum-dp",
    "huffman",
    "interval-scheduling",
    "fractional-knapsack",
    "bfs",
    "dfs",
    "topological-sort",
    "scc-tarjan",
    "dijkstra",
    "bellman-ford",
    "floyd-warshall",
    "kruskal",
    "prim",
    "edmonds-karp",
    "p-tower-shadow",
    "p-ribbon-cut",
    "p-signal-decay",
    "p-ledger-merge",
    "p-kiln-schedule",
    "p-warehouse-pack",
    "p-transfer-fare",
    "p-typeset-lines",
];

struct Args {
    algo: String,
    input: String,
    repeat: usize,
    warmup: usize,
}

fn usage() -> ! {
    eprintln!("usage: runner --algo <id> --input <path.json> [--repeat N] [--warmup N]");
    std::process::exit(2);
}

fn parse_args() -> Args {
    let raw: Vec<String> = std::env::args().skip(1).collect();
    let mut algo: Option<String> = None;
    let mut input: Option<String> = None;
    let mut repeat: usize = 1;
    let mut warmup: usize = 0;

    let mut i = 0;
    while i < raw.len() {
        match raw[i].as_str() {
            "--algo" => {
                i += 1;
                if i >= raw.len() {
                    usage();
                }
                algo = Some(raw[i].clone());
            }
            "--input" => {
                i += 1;
                if i >= raw.len() {
                    usage();
                }
                input = Some(raw[i].clone());
            }
            "--repeat" => {
                i += 1;
                if i >= raw.len() {
                    usage();
                }
                repeat = raw[i].parse().unwrap_or(0);
                if repeat == 0 {
                    usage();
                }
            }
            "--warmup" => {
                i += 1;
                if i >= raw.len() {
                    usage();
                }
                warmup = raw[i].parse().unwrap_or_else(|_| usage());
            }
            _ => usage(),
        }
        i += 1;
    }

    let algo = algo.unwrap_or_else(|| usage());
    let input = input.unwrap_or_else(|| usage());
    Args {
        algo,
        input,
        repeat,
        warmup,
    }
}

fn read_input(path: &str) -> std::io::Result<String> {
    if path == "-" {
        let mut s = String::new();
        std::io::stdin().read_to_string(&mut s)?;
        Ok(s)
    } else {
        std::fs::read_to_string(path)
    }
}

#[allow(clippy::too_many_lines)]
fn dispatch(
    algo: &str,
    input: &Value,
    warmup: usize,
    repeat: usize,
) -> Result<(Out, Vec<u64>), AlgoError> {
    match algo {
        "mergesort" => sorting::mergesort(input, warmup, repeat),
        "quicksort" => sorting::quicksort(input, warmup, repeat),
        "karatsuba" => arithmetic::karatsuba(input, warmup, repeat),
        "fast-exponentiation" => arithmetic::fast_exponentiation(input, warmup, repeat),
        "n-queens" => backtracking::n_queens(input, warmup, repeat),
        "subset-sum-backtracking" => backtracking::subset_sum_backtracking(input, warmup, repeat),
        "text-segmentation" => backtracking::text_segmentation(input, warmup, repeat),
        "lis" => dp::lis(input, warmup, repeat),
        "edit-distance" => dp::edit_distance(input, warmup, repeat),
        "lcs" => dp::lcs(input, warmup, repeat),
        "matrix-chain" => dp::matrix_chain(input, warmup, repeat),
        "knapsack-01" => dp::knapsack_01(input, warmup, repeat),
        "subset-sum-dp" => dp::subset_sum_dp(input, warmup, repeat),
        "huffman" => greedy::huffman(input, warmup, repeat),
        "interval-scheduling" => greedy::interval_scheduling(input, warmup, repeat),
        "fractional-knapsack" => greedy::fractional_knapsack(input, warmup, repeat),
        "bfs" => graph::bfs(input, warmup, repeat),
        "dfs" => graph::dfs(input, warmup, repeat),
        "topological-sort" => graph::topological_sort(input, warmup, repeat),
        "scc-tarjan" => graph::scc_tarjan(input, warmup, repeat),
        "dijkstra" => shortest_path::dijkstra(input, warmup, repeat),
        "bellman-ford" => shortest_path::bellman_ford(input, warmup, repeat),
        "floyd-warshall" => shortest_path::floyd_warshall(input, warmup, repeat),
        "kruskal" => mst::kruskal(input, warmup, repeat),
        "prim" => mst::prim(input, warmup, repeat),
        "edmonds-karp" => flow::edmonds_karp(input, warmup, repeat),
        "p-tower-shadow" => tower_shadow::tower_shadow(input, warmup, repeat),
        "p-ribbon-cut" => ribbon_cut::ribbon_cut(input, warmup, repeat),
        "p-signal-decay" => signal_decay::signal_decay(input, warmup, repeat),
        "p-ledger-merge" => ledger_merge::ledger_merge(input, warmup, repeat),
        "p-kiln-schedule" => kiln_schedule::kiln_schedule(input, warmup, repeat),
        "p-warehouse-pack" => warehouse_pack::warehouse_pack(input, warmup, repeat),
        "p-transfer-fare" => transfer_fare::transfer_fare(input, warmup, repeat),
        "p-typeset-lines" => typeset_lines::typeset_lines(input, warmup, repeat),
        _ => unreachable!("algo id was validated against ALGO_IDS before dispatch"),
    }
}

fn main() {
    let args = parse_args();

    if !ALGO_IDS.contains(&args.algo.as_str()) {
        eprintln!("unsupported --algo `{}`", args.algo);
        std::process::exit(2);
    }

    let raw_input = match read_input(&args.input) {
        Ok(s) => s,
        Err(e) => {
            eprintln!("failed to read input `{}`: {e}", args.input);
            std::process::exit(1);
        }
    };

    let parsed: Value = match serde_json::from_str(&raw_input) {
        Ok(v) => v,
        Err(e) => {
            eprintln!("invalid JSON input: {e}");
            std::process::exit(3);
        }
    };

    let case_id = match get(&parsed, "case_id").and_then(as_str) {
        Ok(s) => s.to_string(),
        Err(e) => {
            eprintln!("{e}");
            std::process::exit(3);
        }
    };
    let algo_input = match get(&parsed, "input") {
        Ok(v) => v.clone(),
        Err(e) => {
            eprintln!("{e}");
            std::process::exit(3);
        }
    };

    let algo = args.algo.clone();
    let result = catch_unwind(AssertUnwindSafe(|| {
        dispatch(&algo, &algo_input, args.warmup, args.repeat)
    }));

    let (algo_out, ns) = match result {
        Ok(Ok(pair)) => pair,
        Ok(Err(AlgoError::Schema(msg))) => {
            eprintln!("input does not match `{algo}` schema: {msg}");
            std::process::exit(3);
        }
        Err(_panic) => {
            eprintln!("runtime error while executing `{algo}`");
            std::process::exit(1);
        }
    };

    let mut top = Out::new();
    top.insert("algo".into(), Value::String(algo));
    top.insert("case_id".into(), Value::String(case_id));
    top.insert("lang".into(), Value::String("rust".into()));
    top.insert(
        "ns".into(),
        Value::Array(ns.into_iter().map(Value::from).collect()),
    );
    top.insert("output".into(), serde_json::to_value(algo_out).unwrap());

    println!("{}", serde_json::to_string(&top).unwrap());
}
