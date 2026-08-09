use crate::common::{get, int_array, time_repeats, usize_arr, AlgoError, Out};
use serde_json::Value;

/// For each tower `i`, distance to the nearest `j > i` with `heights[j] >
/// heights[i]` (strictly greater; equal heights do NOT block), or 0 if none.
/// Monotonic decreasing stack of indices whose "blocker" is not yet known.
pub fn tower_shadow(input: &Value, warmup: usize, repeat: usize) -> Result<(Out, Vec<u64>), AlgoError> {
    let heights = int_array(get(input, "heights")?)?;

    let (blocked, ns) = time_repeats(warmup, repeat, || {
        let n = heights.len();
        let mut blocked = vec![0usize; n];
        // stack holds indices with strictly decreasing (or equal, unresolved) heights
        let mut stack: Vec<usize> = Vec::with_capacity(n);
        for j in 0..n {
            while let Some(&i) = stack.last() {
                if heights[i] < heights[j] {
                    blocked[i] = j - i;
                    stack.pop();
                } else {
                    break;
                }
            }
            stack.push(j);
        }
        // anything left on the stack has no blocker to the right; blocked[..] already 0
        blocked
    });

    let mut out = Out::new();
    out.insert("blocked".into(), usize_arr(&blocked));
    Ok((out, ns))
}
