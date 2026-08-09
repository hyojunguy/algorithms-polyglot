use crate::common::{as_array, as_i64, as_usize, get, time_repeats, usize_arr, AlgoError, Out};
use serde_json::Value;
use std::collections::HashMap;

struct Item {
    weight: i64,
    value: i64,
    category: i64,
}

fn parse_items(v: &Value) -> Result<Vec<Item>, AlgoError> {
    as_array(v)?
        .iter()
        .map(|e| {
            let arr = as_array(e)?;
            if arr.len() != 3 {
                return Err(AlgoError::Schema(
                    "expected [weight, value, category] triple".into(),
                ));
            }
            Ok(Item {
                weight: as_i64(&arr[0])?,
                value: as_i64(&arr[1])?,
                category: as_i64(&arr[2])?,
            })
        })
        .collect()
}

/// Group knapsack (at most one item per category): standard block technique
/// — group by category, and for EACH category read exclusively from a
/// `prev` snapshot taken before that whole category is considered, so two
/// items of the same category can never combine (they both read the same
/// pre-category baseline instead of each other's updates). This is the
/// well-known correct construction; per-item incremental suffix DPs that try
/// to share a single mutable "excluded" array across multiple concurrently
/// active multi-item categories are NOT safe — an earlier attempt at this
/// (kept in git history) let two different multi-item categories bleed into
/// each other's exclusion array and silently overcounted value.
fn group_value(items: &[(i64, i64, i64)], capacity: usize) -> i64 {
    let mut by_cat: HashMap<i64, Vec<(i64, i64)>> = HashMap::new();
    for &(w, v, c) in items {
        by_cat.entry(c).or_default().push((w, v));
    }
    let mut dp = vec![0i64; capacity + 1];
    for group in by_cat.values() {
        let prev = dp.clone();
        for &(w, v) in group {
            if w < 0 || (w as u64) > capacity as u64 {
                continue;
            }
            let ws = w as usize;
            for wc in ws..=capacity {
                let cand = v + prev[wc - ws];
                if cand > dp[wc] {
                    dp[wc] = cand;
                }
            }
        }
    }
    dp[capacity]
}

/// Index-lex-min reconstruction: scan items in raw index order, and for each
/// one still eligible (its category not yet used), test whether including it
/// still permits reaching the global optimum — verified via a FRESH,
/// independent `group_value` call over the untouched remainder (with
/// already-used categories filtered out so they can't be double-spent).
/// Each check is a clean, from-scratch computation, so there is no shared
/// mutable state to corrupt across categories.
pub fn warehouse_pack(input: &Value, warmup: usize, repeat: usize) -> Result<(Out, Vec<u64>), AlgoError> {
    let items = parse_items(get(input, "items")?)?;
    let capacity = as_usize(get(input, "capacity")?)?;

    let ((value, chosen), ns) = time_repeats(warmup, repeat, || {
        let triples: Vec<(i64, i64, i64)> = items
            .iter()
            .map(|it| (it.weight, it.value, it.category))
            .collect();

        let total_value = group_value(&triples, capacity);

        let mut used_category: std::collections::HashSet<i64> = std::collections::HashSet::new();
        let mut remaining = capacity;
        let mut target = total_value;
        let mut chosen: Vec<usize> = Vec::new();

        for (i, &(w, v, c)) in triples.iter().enumerate() {
            if used_category.contains(&c) {
                continue;
            }
            if w < 0 || (w as u64) > remaining as u64 {
                continue;
            }
            let ws = w as usize;
            // exclude both already-committed categories AND this item's own
            // category (it is being tentatively spent right now, so no other
            // occurrence of the same category may also be counted)
            let rest: Vec<(i64, i64, i64)> = triples[i + 1..]
                .iter()
                .filter(|&&(_, _, c2)| c2 != c && !used_category.contains(&c2))
                .copied()
                .collect();
            let achievable = v + group_value(&rest, remaining - ws);
            if achievable == target {
                chosen.push(i);
                used_category.insert(c);
                remaining -= ws;
                target = achievable - v;
            }
        }

        (total_value, chosen)
    });

    let mut out = Out::new();
    out.insert("value".into(), Value::from(value));
    out.insert("chosen".into(), usize_arr(&chosen));
    Ok((out, ns))
}
