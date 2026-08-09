use crate::common::{as_array, as_i64, get, time_repeats, usize_arr, AlgoError, Out};
use serde_json::Value;

fn parse_jobs(v: &Value) -> Result<Vec<(i64, i64)>, AlgoError> {
    as_array(v)?
        .iter()
        .map(|e| {
            let arr = as_array(e)?;
            if arr.len() != 2 {
                return Err(AlgoError::Schema("expected [start, end] pair".into()));
            }
            Ok((as_i64(&arr[0])?, as_i64(&arr[1])?))
        })
        .collect()
}

/// Tie-break is defined procedurally by spec/problem-schemas.md (NOT true
/// index-lex-min, which the schema explicitly disclaims with a counter-
/// example): sort by (end, start, index) ascending, then greedily take any
/// job whose start >= lastEnd + cooldown. `end + cooldown` can reach ~2e12,
/// so everything here is i64.
pub fn kiln_schedule(input: &Value, warmup: usize, repeat: usize) -> Result<(Out, Vec<u64>), AlgoError> {
    let jobs = parse_jobs(get(input, "jobs")?)?;
    let cooldown = as_i64(get(input, "cooldown")?)?;

    let (chosen, ns) = time_repeats(warmup, repeat, || {
        let n = jobs.len();
        let mut order: Vec<usize> = (0..n).collect();
        // total order: end asc, then start asc, then original index asc
        order.sort_unstable_by(|&a, &b| {
            let (sa, ea) = jobs[a];
            let (sb, eb) = jobs[b];
            ea.cmp(&eb).then(sa.cmp(&sb)).then(a.cmp(&b))
        });

        let mut chosen: Vec<usize> = Vec::new();
        let mut last_end: Option<i64> = None;
        for &idx in &order {
            let (start, end) = jobs[idx];
            let ok = match last_end {
                None => true,
                Some(le) => start >= le + cooldown,
            };
            if ok {
                chosen.push(idx);
                last_end = Some(end);
            }
        }
        chosen.sort_unstable();
        chosen
    });

    let mut out = Out::new();
    out.insert("count".into(), Value::from(chosen.len() as i64));
    out.insert("chosen".into(), usize_arr(&chosen));
    Ok((out, ns))
}
