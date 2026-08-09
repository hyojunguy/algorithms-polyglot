use crate::common::{as_i64, get, time_repeats, usize_arr, AlgoError, Out};
use serde_json::Value;
use std::cmp::Reverse;
use std::collections::BinaryHeap;

fn parse_freq(v: &Value) -> Result<Vec<(i64, i64)>, AlgoError> {
    crate::common::as_array(v)?
        .iter()
        .map(|e| {
            let arr = crate::common::as_array(e)?;
            if arr.len() != 2 {
                return Err(AlgoError::Schema("expected [symbol, count] pair".into()));
            }
            Ok((as_i64(&arr[0])?, as_i64(&arr[1])?))
        })
        .collect()
}

/// Huffman code lengths. The length MULTISET is uniquely determined by the
/// optimum regardless of merge tie-breaking, so any consistent (freq, insert
/// order) tie-break in the min-heap produces a matching multiset across
/// implementations. n==1 is a conventional special case (length 1).
pub fn huffman(input: &Value, warmup: usize, repeat: usize) -> Result<(Out, Vec<u64>), AlgoError> {
    let mut freq = parse_freq(get(input, "freq")?)?;

    let ((total_bits, lengths), ns) = time_repeats(warmup, repeat, || {
        freq.sort_unstable_by_key(|&(sym, _)| sym);
        let n = freq.len();
        if n == 0 {
            return (0i64, Vec::new());
        }
        if n == 1 {
            return (freq[0].1, vec![(freq[0].0, 1i32)]);
        }

        let mut heap: BinaryHeap<Reverse<(i64, u64, i32)>> = BinaryHeap::new();
        let mut seq: u64 = 0;
        for i in 0..n {
            heap.push(Reverse((freq[i].1, seq, i as i32)));
            seq += 1;
        }
        let mut children: Vec<(i32, i32)> = Vec::new();
        while heap.len() > 1 {
            let Reverse((f1, _, id1)) = heap.pop().unwrap();
            let Reverse((f2, _, id2)) = heap.pop().unwrap();
            let new_id = n as i32 + children.len() as i32;
            children.push((id1, id2));
            heap.push(Reverse((f1 + f2, seq, new_id)));
            seq += 1;
        }
        let Reverse((_, _, root)) = heap.pop().unwrap();

        let mut lengths = vec![0i32; n];
        let mut stack = vec![(root, 0i32)];
        while let Some((id, depth)) = stack.pop() {
            if (id as usize) < n {
                lengths[id as usize] = depth;
            } else {
                let (l, r) = children[id as usize - n];
                stack.push((l, depth + 1));
                stack.push((r, depth + 1));
            }
        }

        let total: i64 = (0..n).map(|i| freq[i].1 * lengths[i] as i64).sum();
        let pairs: Vec<(i64, i32)> = (0..n).map(|i| (freq[i].0, lengths[i])).collect();
        (total, pairs)
    });

    let mut out = Out::new();
    out.insert("total_bits".into(), Value::from(total_bits));
    out.insert(
        "lengths".into(),
        Value::Array(
            lengths
                .into_iter()
                .map(|(sym, len)| Value::Array(vec![Value::from(sym), Value::from(len as i64)]))
                .collect(),
        ),
    );
    Ok((out, ns))
}

fn parse_intervals(v: &Value) -> Result<Vec<(i64, i64)>, AlgoError> {
    crate::common::as_array(v)?
        .iter()
        .map(|e| {
            let arr = crate::common::as_array(e)?;
            if arr.len() != 2 {
                return Err(AlgoError::Schema("expected [start, end] pair".into()));
            }
            Ok((as_i64(&arr[0])?, as_i64(&arr[1])?))
        })
        .collect()
}

pub fn interval_scheduling(
    input: &Value,
    warmup: usize,
    repeat: usize,
) -> Result<(Out, Vec<u64>), AlgoError> {
    let intervals = parse_intervals(get(input, "intervals")?)?;

    let (mut chosen, ns) = time_repeats(warmup, repeat, || {
        let mut order: Vec<usize> = (0..intervals.len()).collect();
        order.sort_unstable_by(|&a, &b| {
            intervals[a]
                .1
                .cmp(&intervals[b].1)
                .then(intervals[a].0.cmp(&intervals[b].0))
                .then(a.cmp(&b))
        });
        let mut chosen = Vec::new();
        let mut last_end = i64::MIN;
        for &idx in &order {
            let (s, e) = intervals[idx];
            if s >= last_end {
                chosen.push(idx);
                last_end = e;
            }
        }
        chosen
    });
    chosen.sort_unstable();

    let mut out = Out::new();
    out.insert("count".into(), Value::from(chosen.len() as i64));
    out.insert("chosen".into(), usize_arr(&chosen));
    Ok((out, ns))
}

pub fn fractional_knapsack(
    input: &Value,
    warmup: usize,
    repeat: usize,
) -> Result<(Out, Vec<u64>), AlgoError> {
    let items = crate::common::as_array(get(input, "items")?)?
        .iter()
        .map(|e| {
            let arr = crate::common::as_array(e)?;
            if arr.len() != 2 {
                return Err(AlgoError::Schema("expected [weight, value] pair".into()));
            }
            Ok((as_i64(&arr[0])?, as_i64(&arr[1])?))
        })
        .collect::<Result<Vec<(i64, i64)>, AlgoError>>()?;
    let capacity = as_i64(get(input, "capacity")?)?;

    let (value_x1000, ns) = time_repeats(warmup, repeat, || {
        let mut idx: Vec<usize> = (0..items.len()).collect();
        // Sort by value/weight descending, cross-multiplied to avoid floats.
        idx.sort_unstable_by(|&a, &b| {
            let (wa, va) = items[a];
            let (wb, vb) = items[b];
            ((vb as i128) * (wa as i128)).cmp(&((va as i128) * (wb as i128)))
        });
        let mut remaining = capacity;
        let mut total_full: i64 = 0;
        let mut partial: i64 = 0;
        for &i in &idx {
            if remaining <= 0 {
                break;
            }
            let (w, v) = items[i];
            if w <= remaining {
                total_full += v * 1000;
                remaining -= w;
            } else {
                partial = ((v as i128) * (remaining as i128) * 1000 / (w as i128)) as i64;
                remaining = 0;
                break;
            }
        }
        total_full + partial
    });

    let mut out = Out::new();
    out.insert("value_x1000".into(), Value::from(value_x1000));
    Ok((out, ns))
}
