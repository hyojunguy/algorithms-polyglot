use crate::common::{
    as_i64, as_usize, get, int_array, str_array, time_repeats, usize_arr, AlgoError, Out,
};
use serde_json::Value;
use std::collections::HashSet;

#[allow(clippy::too_many_arguments)]
fn queens_rec(
    row: usize,
    n: usize,
    cols_used: u64,
    diag1: u64,
    diag2: u64,
    cur: &mut Vec<i64>,
    count: &mut u64,
    first: &mut Option<Vec<i64>>,
) {
    if row == n {
        *count += 1;
        if first.is_none() {
            *first = Some(cur.clone());
        }
        return;
    }
    let full_mask: u64 = if n == 64 { u64::MAX } else { (1u64 << n) - 1 };
    let mut avail = !(cols_used | diag1 | diag2) & full_mask;
    while avail != 0 {
        let bit = avail & avail.wrapping_neg(); // lowest set bit = smallest free column
        avail -= bit;
        let col = bit.trailing_zeros() as usize;
        cur[row] = col as i64;
        queens_rec(
            row + 1,
            n,
            cols_used | bit,
            (diag1 | bit) << 1,
            (diag2 | bit) >> 1,
            cur,
            count,
            first,
        );
    }
}

pub fn n_queens(input: &Value, warmup: usize, repeat: usize) -> Result<(Out, Vec<u64>), AlgoError> {
    let n = as_usize(get(input, "n")?)?;

    let ((count, first), ns) = time_repeats(warmup, repeat, || {
        let mut count = 0u64;
        let mut first: Option<Vec<i64>> = None;
        let mut cur = vec![0i64; n];
        queens_rec(0, n, 0, 0, 0, &mut cur, &mut count, &mut first);
        (count, first.unwrap_or_default())
    });

    let mut out = Out::new();
    out.insert("count".into(), Value::from(count));
    out.insert("first".into(), crate::common::i64_arr(&first));
    Ok((out, ns))
}

/// Include-first DFS with a suffix-sum bound. Trying "include a[i]" before
/// "skip a[i]" means the first full solution found is the index sequence
/// that is lexicographically smallest (smaller indices appear earlier).
fn subset_sum_search(
    i: usize,
    remaining: i64,
    a: &[i64],
    suffix_sum: &[i64],
    chosen: &mut Vec<usize>,
) -> bool {
    if remaining == 0 {
        return true;
    }
    if i == a.len() || remaining < 0 || remaining > suffix_sum[i] {
        return false;
    }
    chosen.push(i);
    if subset_sum_search(i + 1, remaining - a[i], a, suffix_sum, chosen) {
        return true;
    }
    chosen.pop();
    subset_sum_search(i + 1, remaining, a, suffix_sum, chosen)
}

pub fn subset_sum_backtracking(
    input: &Value,
    warmup: usize,
    repeat: usize,
) -> Result<(Out, Vec<u64>), AlgoError> {
    let a = int_array(get(input, "a")?)?;
    let target = as_i64(get(input, "target")?)?;

    let ((exists, subset), ns) = time_repeats(warmup, repeat, || {
        let n = a.len();
        let mut suffix_sum = vec![0i64; n + 1];
        for i in (0..n).rev() {
            suffix_sum[i] = suffix_sum[i + 1] + a[i];
        }
        let mut chosen = Vec::new();
        let found = subset_sum_search(0, target, a.as_slice(), &suffix_sum, &mut chosen);
        (found, if found { chosen } else { Vec::new() })
    });

    let mut out = Out::new();
    out.insert("exists".into(), Value::from(exists));
    out.insert("subset".into(), usize_arr(&subset));
    Ok((out, ns))
}

pub fn text_segmentation(
    input: &Value,
    warmup: usize,
    repeat: usize,
) -> Result<(Out, Vec<u64>), AlgoError> {
    let text = crate::common::as_str(get(input, "text")?)?.to_string();
    let dict = str_array(get(input, "dict")?)?;

    let ((splittable, words), ns) = time_repeats(warmup, repeat, || {
        let n = text.len();
        let word_set: HashSet<&str> = dict.iter().map(|s| s.as_str()).collect();
        let mut lengths: Vec<usize> = dict
            .iter()
            .map(|s| s.len())
            .collect::<std::collections::BTreeSet<_>>()
            .into_iter()
            .collect();
        lengths.retain(|&l| l > 0);

        let mut can = vec![false; n + 1];
        can[n] = true;
        for i in (0..n).rev() {
            for &l in &lengths {
                if i + l <= n && can[i + l] && word_set.contains(&text[i..i + l]) {
                    can[i] = true;
                    break;
                }
            }
        }

        if !can[0] {
            (false, Vec::new())
        } else {
            let mut words = Vec::new();
            let mut i = 0;
            while i < n {
                let mut advanced = false;
                for &l in &lengths {
                    if i + l <= n && can[i + l] && word_set.contains(&text[i..i + l]) {
                        words.push(text[i..i + l].to_string());
                        i += l;
                        advanced = true;
                        break;
                    }
                }
                debug_assert!(advanced, "can[i] was true so a valid word must exist");
            }
            (true, words)
        }
    });

    let mut out = Out::new();
    out.insert("splittable".into(), Value::from(splittable));
    out.insert(
        "words".into(),
        Value::Array(words.into_iter().map(Value::String).collect()),
    );
    Ok((out, ns))
}
