use crate::common::{as_i64, get, int_array, time_repeats, AlgoError, Out};
use serde_json::Value;

/// Binary search on the answer: for candidate length `l`, count =
/// sum(floor(ribbons[i] / l)). count is monotonically non-increasing in `l`,
/// so the predicate `count >= pieces` is true for a prefix of [1, max] and
/// false after. Find the largest feasible `l`; 0 if even l=1 can't reach
/// `pieces`.
pub fn ribbon_cut(input: &Value, warmup: usize, repeat: usize) -> Result<(Out, Vec<u64>), AlgoError> {
    let ribbons = int_array(get(input, "ribbons")?)?;
    let pieces = as_i64(get(input, "pieces")?)?;

    let (length, ns) = time_repeats(warmup, repeat, || {
        let count_at = |l: i64| -> i64 {
            let mut total: i64 = 0;
            for &r in &ribbons {
                total += r / l;
                if total >= pieces {
                    // early exit: can't overflow further, and we already know feasible
                    return total;
                }
            }
            total
        };

        let max_ribbon = ribbons.iter().copied().max().unwrap_or(0);
        if max_ribbon == 0 || count_at(1) < pieces {
            return 0i64;
        }

        let mut lo: i64 = 1;
        let mut hi: i64 = max_ribbon;
        while lo < hi {
            // bias toward the upper half to avoid infinite loop at lo+1==hi
            let mid = lo + (hi - lo + 1) / 2;
            if count_at(mid) >= pieces {
                lo = mid;
            } else {
                hi = mid - 1;
            }
        }
        lo
    });

    let mut out = Out::new();
    out.insert("length".into(), Value::from(length));
    Ok((out, ns))
}
