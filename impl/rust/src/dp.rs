use crate::common::{
    as_i64, as_usize, get, i64_arr, int_array, time_repeats, usize_arr, AlgoError, Out,
};
use serde_json::Value;

/// Length of the longest strictly increasing subsequence ending at each
/// index, via patience sorting (O(n log n)). `tails[k]` = smallest tail
/// value achievable for a subsequence of length k+1 seen so far.
fn patience_lengths(a: &[i64]) -> Vec<i32> {
    let mut tails: Vec<i64> = Vec::new();
    let mut lengths = vec![0i32; a.len()];
    for (i, &v) in a.iter().enumerate() {
        let pos = tails.partition_point(|&t| t < v);
        if pos == tails.len() {
            tails.push(v);
        } else {
            tails[pos] = v;
        }
        lengths[i] = (pos + 1) as i32;
    }
    lengths
}

/// LIS via forward length `l[i]` and backward (suffix) length `r[i]`. An
/// index is on *some* LIS iff `l[i] + r[i] - 1 == K`. Scanning left to right
/// and greedily taking the next index whose `l[i]` equals the next needed
/// layer yields the lexicographically smallest INDEX sequence among all
/// maximum subsequences (a standard technique); the output's `sequence`
/// field is then the values at those indices.
pub fn lis(input: &Value, warmup: usize, repeat: usize) -> Result<(Out, Vec<u64>), AlgoError> {
    let a = int_array(get(input, "a")?)?;

    let (idxs, ns) = time_repeats(warmup, repeat, || {
        let n = a.len();
        if n == 0 {
            return Vec::new();
        }
        let l = patience_lengths(&a);
        let rev_neg: Vec<i64> = a.iter().rev().map(|&v| -v).collect();
        let l_prime = patience_lengths(&rev_neg);
        let r: Vec<i32> = (0..n).map(|i| l_prime[n - 1 - i]).collect();
        let k = *l.iter().max().unwrap();

        let mut seq = Vec::new();
        let mut next_layer = 1i32;
        for i in 0..n {
            if next_layer > k {
                break;
            }
            if l[i] == next_layer && l[i] + r[i] - 1 == k {
                seq.push(i);
                next_layer += 1;
            }
        }
        seq
    });

    let values: Vec<i64> = idxs.iter().map(|&i| a[i]).collect();
    let mut out = Out::new();
    out.insert("length".into(), Value::from(values.len() as i64));
    out.insert("sequence".into(), i64_arr(&values));
    Ok((out, ns))
}

pub fn edit_distance(
    input: &Value,
    warmup: usize,
    repeat: usize,
) -> Result<(Out, Vec<u64>), AlgoError> {
    let s = crate::common::as_str(get(input, "s")?)?.as_bytes().to_vec();
    let t = crate::common::as_str(get(input, "t")?)?.as_bytes().to_vec();

    let (dist, ns) = time_repeats(warmup, repeat, || {
        let (n, m) = (s.len(), t.len());
        let mut prev: Vec<i32> = (0..=m as i32).collect();
        let mut cur = vec![0i32; m + 1];
        for i in 1..=n {
            cur[0] = i as i32;
            for j in 1..=m {
                let cost = if s[i - 1] == t[j - 1] { 0 } else { 1 };
                cur[j] = (prev[j] + 1).min(cur[j - 1] + 1).min(prev[j - 1] + cost);
            }
            std::mem::swap(&mut prev, &mut cur);
        }
        prev[m] as i64
    });

    let mut out = Out::new();
    out.insert("distance".into(), Value::from(dist));
    Ok((out, ns))
}

const ALPHABET: usize = 128;

pub fn lcs(input: &Value, warmup: usize, repeat: usize) -> Result<(Out, Vec<u64>), AlgoError> {
    let s = crate::common::as_str(get(input, "s")?)?.as_bytes().to_vec();
    let t = crate::common::as_str(get(input, "t")?)?.as_bytes().to_vec();

    let (result, ns) = time_repeats(warmup, repeat, || {
        let (n, m) = (s.len(), t.len());
        // dp[i][j] = LCS length of s[i..], t[j..]
        let mut dp = vec![vec![0i32; m + 1]; n + 1];
        for i in (0..n).rev() {
            for j in (0..m).rev() {
                dp[i][j] = if s[i] == t[j] {
                    dp[i + 1][j + 1] + 1
                } else {
                    dp[i + 1][j].max(dp[i][j + 1])
                };
            }
        }

        // next[i][c] = smallest index >= i in s with byte c (n if none).
        let next_pos = |bytes: &[u8]| -> Vec<[u32; ALPHABET]> {
            let len = bytes.len();
            let mut next = vec![[len as u32; ALPHABET]; len + 1];
            for i in (0..len).rev() {
                next[i] = next[i + 1];
                next[i][bytes[i] as usize] = i as u32;
            }
            next
        };
        let next_s = next_pos(&s);
        let next_t = next_pos(&t);

        let total_len = dp[0][0] as usize;
        let mut result = Vec::with_capacity(total_len);
        let (mut i, mut j) = (0usize, 0usize);
        let mut remaining = dp[0][0];
        while remaining > 0 {
            let mut found = false;
            for c in 0..ALPHABET {
                let si = next_s[i][c];
                let tj = next_t[j][c];
                if (si as usize) < n
                    && (tj as usize) < m
                    && dp[si as usize + 1][tj as usize + 1] == remaining - 1
                {
                    result.push(c as u8);
                    i = si as usize + 1;
                    j = tj as usize + 1;
                    remaining -= 1;
                    found = true;
                    break;
                }
            }
            debug_assert!(found, "dp[0][0] promised a completion of this length");
        }
        result
    });

    let s_out = String::from_utf8(result).unwrap_or_default();
    let mut out = Out::new();
    out.insert("length".into(), Value::from(s_out.len() as i64));
    out.insert("lcs".into(), Value::String(s_out));
    Ok((out, ns))
}

pub fn matrix_chain(
    input: &Value,
    warmup: usize,
    repeat: usize,
) -> Result<(Out, Vec<u64>), AlgoError> {
    let dims = int_array(get(input, "dims")?)?;

    let ((cost, split), ns) = time_repeats(warmup, repeat, || {
        let nm = dims.len() - 1; // number of matrices
        let mut cost = vec![vec![0i64; nm]; nm];
        let mut split = vec![vec![0usize; nm]; nm];
        for len in 2..=nm {
            for i in 0..=(nm - len) {
                let j = i + len - 1;
                let mut best = i64::MAX;
                let mut best_k = i;
                for k in i..j {
                    let c = cost[i][k] + cost[k + 1][j] + dims[i] * dims[k + 1] * dims[j + 1];
                    if c < best {
                        best = c;
                        best_k = k;
                    }
                }
                cost[i][j] = best;
                split[i][j] = best_k;
            }
        }
        let total = if nm > 0 { cost[0][nm - 1] } else { 0 };
        let mut triples = Vec::new();
        for (i, row) in split.iter().enumerate() {
            for (j, &k) in row.iter().enumerate().skip(i + 1) {
                triples.push((i, j, k));
            }
        }
        (total, triples)
    });

    let mut out = Out::new();
    out.insert("cost".into(), Value::from(cost));
    out.insert(
        "split".into(),
        Value::Array(
            split
                .into_iter()
                .map(|(i, j, k)| {
                    Value::Array(vec![
                        Value::from(i as i64),
                        Value::from(j as i64),
                        Value::from(k as i64),
                    ])
                })
                .collect(),
        ),
    );
    Ok((out, ns))
}

pub fn knapsack_01(
    input: &Value,
    warmup: usize,
    repeat: usize,
) -> Result<(Out, Vec<u64>), AlgoError> {
    let items = parse_pairs(get(input, "items")?)?;
    let capacity = as_usize(get(input, "capacity")?)?;

    let ((value, chosen), ns) = time_repeats(warmup, repeat, || {
        let n = items.len();
        // dp[i][c] = best value using items[i..], capacity c
        let mut dp = vec![vec![0i64; capacity + 1]; n + 1];
        for i in (0..n).rev() {
            let (w, v) = items[i];
            for c in 0..=capacity {
                dp[i][c] = dp[i + 1][c];
                if w <= c {
                    let with_item = v + dp[i + 1][c - w];
                    if with_item > dp[i][c] {
                        dp[i][c] = with_item;
                    }
                }
            }
        }
        let mut c = capacity;
        let mut chosen = Vec::new();
        for i in 0..n {
            let (w, v) = items[i];
            if w <= c && v + dp[i + 1][c - w] == dp[i][c] {
                chosen.push(i);
                c -= w;
            }
        }
        (dp[0][capacity], chosen)
    });

    let mut out = Out::new();
    out.insert("value".into(), Value::from(value));
    out.insert("chosen".into(), usize_arr(&chosen));
    Ok((out, ns))
}

pub fn subset_sum_dp(
    input: &Value,
    warmup: usize,
    repeat: usize,
) -> Result<(Out, Vec<u64>), AlgoError> {
    let a = int_array(get(input, "a")?)?;
    let target = as_usize(get(input, "target")?)?;

    let ((exists, subset), ns) = time_repeats(warmup, repeat, || {
        let n = a.len();
        // dp[i][t] = can reach sum t exactly using a[i..]
        let mut dp = vec![vec![false; target + 1]; n + 1];
        dp[n][0] = true;
        for i in (0..n).rev() {
            let ai = a[i] as usize;
            for t in 0..=target {
                dp[i][t] = dp[i + 1][t] || (ai <= t && dp[i + 1][t - ai]);
            }
        }
        if !dp[0][target] {
            (false, Vec::new())
        } else {
            let mut t = target;
            let mut chosen = Vec::new();
            for i in 0..n {
                let ai = a[i] as usize;
                if ai <= t && dp[i + 1][t - ai] {
                    chosen.push(i);
                    t -= ai;
                }
            }
            (true, chosen)
        }
    });

    let mut out = Out::new();
    out.insert("exists".into(), Value::from(exists));
    out.insert("subset".into(), usize_arr(&subset));
    Ok((out, ns))
}

fn parse_pairs(v: &Value) -> Result<Vec<(usize, i64)>, AlgoError> {
    crate::common::as_array(v)?
        .iter()
        .map(|e| {
            let arr = crate::common::as_array(e)?;
            if arr.len() != 2 {
                return Err(AlgoError::Schema("expected [weight, value] pair".into()));
            }
            Ok((as_usize(&arr[0])?, as_i64(&arr[1])?))
        })
        .collect()
}
