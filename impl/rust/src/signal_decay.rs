use crate::common::{get, int_array, time_repeats, AlgoError, Out};
use serde_json::Value;

/// Counts pairs i < j with strength[i] >= 2*strength[j], via a divide and
/// conquer that piggybacks on mergesort. Because the left half occupies
/// strictly earlier original positions than the right half, ANY (x in left,
/// y in right) combination already satisfies i < j regardless of value —
/// only the value condition x >= 2*y needs counting, done with a separate
/// two-pointer pass over the two (already recursively sorted) halves BEFORE
/// merging them (the merge's own `<` comparison can't double as this count,
/// per problem.md's trap).
fn count_and_sort(arr: &mut [i64], buf: &mut [i64]) -> i64 {
    let n = arr.len();
    if n <= 1 {
        return 0;
    }
    let mid = n / 2;
    let mut count = count_and_sort(&mut arr[..mid], &mut buf[..mid]);
    count += count_and_sort(&mut arr[mid..], &mut buf[mid..]);

    // cross-count: for each i in left (ascending), advance j in right while
    // arr[i] >= 2*arr[j]; j only moves forward as i increases since the
    // threshold on the right grows monotonically with arr[i].
    let mut j = mid;
    for i in 0..mid {
        while j < n && arr[i] >= 2 * arr[j] {
            j += 1;
        }
        count += (j - mid) as i64;
    }

    // standard merge to keep this range sorted for the parent level
    let (mut a, mut b, mut k) = (0usize, mid, 0usize);
    while a < mid && b < n {
        if arr[a] <= arr[b] {
            buf[k] = arr[a];
            a += 1;
        } else {
            buf[k] = arr[b];
            b += 1;
        }
        k += 1;
    }
    while a < mid {
        buf[k] = arr[a];
        a += 1;
        k += 1;
    }
    while b < n {
        buf[k] = arr[b];
        b += 1;
        k += 1;
    }
    arr.copy_from_slice(&buf[..n]);

    count
}

pub fn signal_decay(input: &Value, warmup: usize, repeat: usize) -> Result<(Out, Vec<u64>), AlgoError> {
    let strength = int_array(get(input, "strength")?)?;

    let (pairs, ns) = time_repeats(warmup, repeat, || {
        let mut arr = strength.clone();
        let n = arr.len();
        let mut buf = vec![0i64; n];
        count_and_sort(&mut arr, &mut buf)
    });

    let mut out = Out::new();
    out.insert("pairs".into(), Value::from(pairs));
    Ok((out, ns))
}
