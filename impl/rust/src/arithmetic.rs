use crate::common::{as_i64, get, time_repeats, AlgoError, Out};
use serde_json::Value;

const NAIVE_CUTOFF: usize = 32;

fn parse_digits(s: &str) -> Vec<i64> {
    // LSB-first single-decimal-digit array.
    s.bytes().rev().map(|b| (b - b'0') as i64).collect()
}

fn digits_to_string(mut d: Vec<i64>) -> String {
    while d.len() > 1 && *d.last().unwrap() == 0 {
        d.pop();
    }
    d.iter().rev().map(|&x| (b'0' + x as u8) as char).collect()
}

fn add_vec(a: &[i64], b: &[i64]) -> Vec<i64> {
    let n = a.len().max(b.len());
    let mut out = vec![0i64; n];
    for (i, slot) in out.iter_mut().enumerate() {
        *slot = a.get(i).copied().unwrap_or(0) + b.get(i).copied().unwrap_or(0);
    }
    out
}

fn sub_vec(a: &[i64], b: &[i64]) -> Vec<i64> {
    let n = a.len().max(b.len());
    let mut out = vec![0i64; n];
    for (i, slot) in out.iter_mut().enumerate() {
        *slot = a.get(i).copied().unwrap_or(0) - b.get(i).copied().unwrap_or(0);
    }
    out
}

fn add_shifted(acc: &mut Vec<i64>, part: &[i64], shift: usize) {
    if acc.len() < part.len() + shift {
        acc.resize(part.len() + shift, 0);
    }
    for (i, &p) in part.iter().enumerate() {
        acc[i + shift] += p;
    }
}

fn naive_mul(a: &[i64], b: &[i64]) -> Vec<i64> {
    let mut res = vec![0i64; a.len() + b.len()];
    for (i, &ai) in a.iter().enumerate() {
        if ai == 0 {
            continue;
        }
        for (j, &bj) in b.iter().enumerate() {
            res[i + j] += ai * bj;
        }
    }
    res
}

/// Recursive Karatsuba multiplication of digit-coefficient vectors. Results
/// are NOT normalized to single decimal digits (coefficients can exceed 9 or
/// go negative) — normalization happens once, at the very top, via
/// `normalize`. This is correct because the operations below are just
/// polynomial arithmetic in base 10; only the final human-readable digit
/// string needs digits in [0, 9].
fn karatsuba_mul(a: &[i64], b: &[i64]) -> Vec<i64> {
    let n = a.len().max(b.len());
    if n <= NAIVE_CUTOFF {
        return naive_mul(a, b);
    }
    let m = n.div_ceil(2);
    let a0 = &a[..a.len().min(m)];
    let a1 = if a.len() > m { &a[m..] } else { &[] };
    let b0 = &b[..b.len().min(m)];
    let b1 = if b.len() > m { &b[m..] } else { &[] };

    let z0 = karatsuba_mul(a0, b0);
    let z2 = karatsuba_mul(a1, b1);
    let a_sum = add_vec(a0, a1);
    let b_sum = add_vec(b0, b1);
    let z1_raw = karatsuba_mul(&a_sum, &b_sum);
    let z1 = sub_vec(&sub_vec(&z1_raw, &z0), &z2);

    let mut result = z0;
    add_shifted(&mut result, &z1, m);
    add_shifted(&mut result, &z2, 2 * m);
    result
}

/// Base-10 carry/borrow normalization. Coefficients may be negative going in
/// (from the subtraction step above); `rem_euclid` keeps the emitted digit
/// in [0, 9] and folds the sign into the carry.
fn normalize(coeffs: &mut Vec<i64>) {
    let mut carry: i64 = 0;
    for c in coeffs.iter_mut() {
        let cur = *c + carry;
        let digit = cur.rem_euclid(10);
        carry = (cur - digit) / 10;
        *c = digit;
    }
    while carry != 0 {
        let digit = carry.rem_euclid(10);
        carry = (carry - digit) / 10;
        coeffs.push(digit);
    }
}

pub fn karatsuba(
    input: &Value,
    warmup: usize,
    repeat: usize,
) -> Result<(Out, Vec<u64>), AlgoError> {
    let x_str = crate::common::as_str(get(input, "x")?)?.to_string();
    let y_str = crate::common::as_str(get(input, "y")?)?.to_string();

    let (product_digits, ns) = time_repeats(warmup, repeat, || {
        let xd = parse_digits(&x_str);
        let yd = parse_digits(&y_str);
        let mut prod = karatsuba_mul(&xd, &yd);
        normalize(&mut prod);
        prod
    });

    let s = digits_to_string(product_digits);
    let mut out = Out::new();
    out.insert("product".into(), Value::String(s));
    Ok((out, ns))
}

fn mulmod(a: i64, b: i64, m: i64) -> i64 {
    ((a as i128 * b as i128).rem_euclid(m as i128)) as i64
}

fn powmod(base: i64, exp: i64, m: i64) -> i64 {
    let mut base = base.rem_euclid(m);
    let mut exp = exp;
    let mut result = 1i64 % m;
    while exp > 0 {
        if exp & 1 == 1 {
            result = mulmod(result, base, m);
        }
        base = mulmod(base, base, m);
        exp >>= 1;
    }
    result
}

pub fn fast_exponentiation(
    input: &Value,
    warmup: usize,
    repeat: usize,
) -> Result<(Out, Vec<u64>), AlgoError> {
    let base = as_i64(get(input, "base")?)?;
    let exp = as_i64(get(input, "exp")?)?;
    let modv = as_i64(get(input, "mod")?)?;
    if modv < 2 {
        return Err(AlgoError::Schema("mod must be >= 2".into()));
    }

    let (result, ns) = time_repeats(warmup, repeat, || powmod(base, exp, modv));

    let mut out = Out::new();
    out.insert("result".into(), Value::from(result));
    Ok((out, ns))
}
