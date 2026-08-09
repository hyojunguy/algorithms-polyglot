use crate::common::{get, i64_arr, int_array, time_repeats, AlgoError, Out};
use serde_json::Value;

fn merge_sort(a: &mut [i64]) {
    let n = a.len();
    if n < 2 {
        return;
    }
    let mut buf = a.to_owned();
    merge_sort_rec(a, &mut buf, 0, n);
}

fn merge_sort_rec(a: &mut [i64], buf: &mut [i64], lo: usize, hi: usize) {
    if hi - lo < 2 {
        return;
    }
    let mid = lo + (hi - lo) / 2;
    merge_sort_rec(a, buf, lo, mid);
    merge_sort_rec(a, buf, mid, hi);
    buf[lo..hi].copy_from_slice(&a[lo..hi]);
    let (mut i, mut j, mut k) = (lo, mid, lo);
    while i < mid && j < hi {
        if buf[i] <= buf[j] {
            a[k] = buf[i];
            i += 1;
        } else {
            a[k] = buf[j];
            j += 1;
        }
        k += 1;
    }
    while i < mid {
        a[k] = buf[i];
        i += 1;
        k += 1;
    }
    while j < hi {
        a[k] = buf[j];
        j += 1;
        k += 1;
    }
}

const INSERTION_CUTOFF: usize = 16;

fn insertion_sort(a: &mut [i64], lo: usize, hi: usize) {
    for i in (lo + 1)..hi {
        let key = a[i];
        let mut j = i;
        while j > lo && a[j - 1] > key {
            a[j] = a[j - 1];
            j -= 1;
        }
        a[j] = key;
    }
}

/// Sorts a[lo], a[mid], a[last] into place and returns the median VALUE
/// (used as the Hoare partition pivot; not swapped into a fixed slot).
fn median_of_three_value(a: &mut [i64], lo: usize, hi: usize) -> i64 {
    let mid = lo + (hi - lo) / 2;
    let last = hi - 1;
    if a[mid] < a[lo] {
        a.swap(mid, lo);
    }
    if a[last] < a[lo] {
        a.swap(last, lo);
    }
    if a[last] < a[mid] {
        a.swap(last, mid);
    }
    a[mid]
}

/// Classic Hoare partition. `pivot` must equal some element in a[lo..hi], so
/// the inner scans are guaranteed to terminate in-bounds. Returns split point
/// `j` with `lo <= j < hi - 1`, so both `[lo, j]` and `[j+1, hi)` are
/// non-empty and strictly smaller than `[lo, hi)`.
fn hoare_partition(a: &mut [i64], lo: usize, hi: usize, pivot: i64) -> usize {
    let mut i = lo as isize - 1;
    let mut j = hi as isize;
    loop {
        loop {
            i += 1;
            if a[i as usize] >= pivot {
                break;
            }
        }
        loop {
            j -= 1;
            if a[j as usize] <= pivot {
                break;
            }
        }
        if i >= j {
            return j as usize;
        }
        a.swap(i as usize, j as usize);
    }
}

/// Recurse into the smaller partition and loop on the larger one, bounding
/// stack depth to O(log n) regardless of pivot quality.
fn quick_sort(a: &mut [i64]) {
    let mut lo = 0usize;
    let mut hi = a.len();
    loop {
        if hi - lo <= 1 {
            return;
        }
        if hi - lo <= INSERTION_CUTOFF {
            insertion_sort(a, lo, hi);
            return;
        }
        let pivot = median_of_three_value(a, lo, hi);
        let p = hoare_partition(a, lo, hi, pivot);
        let (left_lo, left_hi) = (lo, p + 1);
        let (right_lo, right_hi) = (p + 1, hi);
        if (left_hi - left_lo) < (right_hi - right_lo) {
            quick_sort(&mut a[left_lo..left_hi]);
            lo = right_lo;
        } else {
            quick_sort(&mut a[right_lo..right_hi]);
            hi = left_hi;
        }
    }
}

pub fn mergesort(
    input: &Value,
    warmup: usize,
    repeat: usize,
) -> Result<(Out, Vec<u64>), AlgoError> {
    let a: Vec<i64> = int_array(get(input, "a")?)?;
    let (sorted, ns) = time_repeats(warmup, repeat, || {
        let mut v = a.clone();
        merge_sort(&mut v);
        v
    });
    let mut out = Out::new();
    out.insert("sorted".into(), i64_arr(&sorted));
    Ok((out, ns))
}

pub fn quicksort(
    input: &Value,
    warmup: usize,
    repeat: usize,
) -> Result<(Out, Vec<u64>), AlgoError> {
    let a: Vec<i64> = int_array(get(input, "a")?)?;
    let (sorted, ns) = time_repeats(warmup, repeat, || {
        let mut v = a.clone();
        quick_sort(&mut v);
        v
    });
    let mut out = Out::new();
    out.insert("sorted".into(), i64_arr(&sorted));
    Ok((out, ns))
}
