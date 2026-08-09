use crate::common::{get, int_array, time_repeats, usize_arr, AlgoError, Out};
use serde_json::Value;

/// best[i] = min cost to typeset words i..n-1, defined from the BACK so the
/// "last line is free" rule is unambiguous (it's exactly the j == n branch).
/// Tie-break: strictly-less updates while scanning j ascending keep the
/// smallest j, which is what makes `breaks` lexicographically smallest.
pub fn typeset_lines(input: &Value, warmup: usize, repeat: usize) -> Result<(Out, Vec<u64>), AlgoError> {
    let widths = int_array(get(input, "widths")?)?;
    let line_width = crate::common::as_i64(get(input, "line_width")?)?;

    let ((cost, breaks), ns) = time_repeats(warmup, repeat, || {
        let n = widths.len();
        if n == 0 {
            return (0i64, Vec::new());
        }

        let mut prefix = vec![0i64; n + 1];
        for i in 0..n {
            prefix[i + 1] = prefix[i] + widths[i];
        }

        let mut best = vec![0i64; n + 1];
        let mut choice = vec![n; n + 1];
        // best[n] = 0 by construction (vec default)
        for i in (0..n).rev() {
            let mut best_i = i64::MAX;
            let mut choice_i = n;
            for j in (i + 1)..=n {
                let width = (prefix[j] - prefix[i]) + (j - i - 1) as i64;
                if width > line_width {
                    break; // widths are positive; only grows from here
                }
                let slack = line_width - width;
                let line_cost = if j == n { 0i64 } else { slack * slack * slack };
                let candidate = line_cost + best[j];
                if candidate < best_i {
                    best_i = candidate;
                    choice_i = j;
                }
            }
            best[i] = best_i;
            choice[i] = choice_i;
        }

        let mut breaks = Vec::new();
        let mut cur = 0usize;
        while cur < n {
            breaks.push(cur);
            cur = choice[cur];
        }
        (best[0], breaks)
    });

    let mut out = Out::new();
    out.insert("cost".into(), Value::from(cost));
    out.insert("breaks".into(), usize_arr(&breaks));
    Ok((out, ns))
}
