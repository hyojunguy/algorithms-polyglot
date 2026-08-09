/* karatsuba, fast-exponentiation — spec/SCHEMAS.md "arithmetic" group. */
#include <stdlib.h>
#include <string.h>

#include "algos.h"
#include "common.h"

/* ================= karatsuba ================= */
/* Own bignum: no language bignum (Python int / Java BigInteger) allowed
 * by the spec, since that's exactly what this exercise measures. Digits
 * are little-endian base-10 (d[0] is the ones place). */

typedef struct { unsigned char *d; size_t len; } BigNum;

static BigNum bn_alloc(size_t len) {
    BigNum b;
    b.len = len ? len : 1;
    b.d = xcalloc(b.len, sizeof(unsigned char));
    return b;
}

static void bn_free(BigNum *b) { free(b->d); b->d = NULL; b->len = 0; }

static void bn_trim(BigNum *b) {
    while (b->len > 1 && b->d[b->len - 1] == 0) b->len--;
}

static BigNum bn_from_str(const char *s) {
    size_t n = strlen(s);
    BigNum b = bn_alloc(n);
    for (size_t i = 0; i < n; i++) b.d[i] = (unsigned char)(s[n - 1 - i] - '0');
    bn_trim(&b);
    return b;
}

static char *bn_to_str(const BigNum *b) {
    char *s = xmalloc(b->len + 1);
    for (size_t i = 0; i < b->len; i++) s[i] = (char)('0' + b->d[b->len - 1 - i]);
    s[b->len] = '\0';
    return s;
}

static bool bn_is_zero(const BigNum *b) { return b->len == 1 && b->d[0] == 0; }

static BigNum bn_add(const BigNum *a, const BigNum *b) {
    size_t n = (a->len > b->len ? a->len : b->len) + 1;
    BigNum r = bn_alloc(n);
    int carry = 0;
    for (size_t i = 0; i < n; i++) {
        int sum = carry;
        if (i < a->len) sum += a->d[i];
        if (i < b->len) sum += b->d[i];
        r.d[i] = (unsigned char)(sum % 10);
        carry = sum / 10;
    }
    bn_trim(&r);
    return r;
}

/* Requires a >= b as a numeric value (caller-guaranteed; karatsuba only
 * ever subtracts a nonnegative cross term, see bn_karatsuba). */
static BigNum bn_sub(const BigNum *a, const BigNum *b) {
    BigNum r = bn_alloc(a->len);
    int borrow = 0;
    for (size_t i = 0; i < a->len; i++) {
        int diff = a->d[i] - borrow - (i < b->len ? b->d[i] : 0);
        if (diff < 0) { diff += 10; borrow = 1; } else { borrow = 0; }
        r.d[i] = (unsigned char)diff;
    }
    bn_trim(&r);
    return r;
}

/* a * 10^k */
static BigNum bn_shift(const BigNum *a, size_t k) {
    if (bn_is_zero(a)) return bn_alloc(1);
    BigNum r = bn_alloc(a->len + k);
    memset(r.d, 0, k);
    memcpy(r.d + k, a->d, a->len);
    bn_trim(&r);
    return r;
}

static BigNum bn_mul_schoolbook(const BigNum *a, const BigNum *b) {
    BigNum r = bn_alloc(a->len + b->len);
    for (size_t i = 0; i < a->len; i++) {
        if (a->d[i] == 0) continue;
        int carry = 0;
        for (size_t j = 0; j < b->len; j++) {
            int prod = r.d[i + j] + a->d[i] * b->d[j] + carry;
            r.d[i + j] = (unsigned char)(prod % 10);
            carry = prod / 10;
        }
        size_t k = i + b->len;
        while (carry) { int s = r.d[k] + carry; r.d[k] = (unsigned char)(s % 10); carry = s / 10; k++; }
    }
    bn_trim(&r);
    return r;
}

/* Below this digit count, schoolbook O(n^2) beats the recursion overhead
 * of splitting; keeps the constant factor sane without giving up the
 * O(n^1.585) asymptotic the contract requires for large inputs. */
#define KARATSUBA_CUTOFF 32

static void bn_split(const BigNum *a, size_t m, BigNum *lo, BigNum *hi) {
    if (a->len <= m) {
        *lo = bn_alloc(a->len);
        memcpy(lo->d, a->d, a->len);
        bn_trim(lo);
        *hi = bn_alloc(1);
        return;
    }
    *lo = bn_alloc(m);
    memcpy(lo->d, a->d, m);
    bn_trim(lo);
    *hi = bn_alloc(a->len - m);
    memcpy(hi->d, a->d + m, a->len - m);
    bn_trim(hi);
}

static BigNum bn_karatsuba(const BigNum *a, const BigNum *b) {
    if (a->len < KARATSUBA_CUTOFF || b->len < KARATSUBA_CUTOFF) return bn_mul_schoolbook(a, b);

    size_t m = (a->len > b->len ? a->len : b->len) / 2;
    BigNum a_lo, a_hi, b_lo, b_hi;
    bn_split(a, m, &a_lo, &a_hi);
    bn_split(b, m, &b_lo, &b_hi);

    BigNum z0 = bn_karatsuba(&a_lo, &b_lo);
    BigNum z2 = bn_karatsuba(&a_hi, &b_hi);
    BigNum sa = bn_add(&a_lo, &a_hi);
    BigNum sb = bn_add(&b_lo, &b_hi);
    BigNum s = bn_karatsuba(&sa, &sb);
    BigNum z0z2 = bn_add(&z0, &z2);
    /* z1 = xlow*yhigh + xhigh*ylow = s - z0 - z2, algebraically >= 0. */
    BigNum z1 = bn_sub(&s, &z0z2);

    BigNum z2_shifted = bn_shift(&z2, 2 * m);
    BigNum z1_shifted = bn_shift(&z1, m);
    BigNum t = bn_add(&z2_shifted, &z1_shifted);
    BigNum r = bn_add(&t, &z0);

    bn_free(&a_lo); bn_free(&a_hi); bn_free(&b_lo); bn_free(&b_hi);
    bn_free(&z0); bn_free(&z2); bn_free(&sa); bn_free(&sb); bn_free(&s);
    bn_free(&z0z2); bn_free(&z1); bn_free(&z2_shifted); bn_free(&z1_shifted); bn_free(&t);
    return r;
}

typedef struct { char *x, *y; } KaratsubaInput;
typedef struct { BigNum product; } KaratsubaResult;

static void *karatsuba_parse(const JsonValue *input) {
    const JsonValue *x_v = json_obj_get(input, "x");
    const JsonValue *y_v = json_obj_get(input, "y");
    if (!json_is_string(x_v) || !json_is_string(y_v)) { set_err("input.x and input.y must be decimal strings"); return NULL; }
    const char *xs = json_str(x_v), *ys = json_str(y_v);
    if (xs[0] == '\0' || ys[0] == '\0') { set_err("input.x/input.y must not be empty"); return NULL; }
    for (const char *p = xs; *p; p++) if (*p < '0' || *p > '9') { set_err("input.x must be unsigned decimal digits"); return NULL; }
    for (const char *p = ys; *p; p++) if (*p < '0' || *p > '9') { set_err("input.y must be unsigned decimal digits"); return NULL; }
    KaratsubaInput *in = xmalloc(sizeof(KaratsubaInput));
    in->x = xmalloc(strlen(xs) + 1); strcpy(in->x, xs);
    in->y = xmalloc(strlen(ys) + 1); strcpy(in->y, ys);
    return in;
}

static void karatsuba_free_input(void *p) {
    KaratsubaInput *in = p;
    free(in->x); free(in->y); free(in);
}

/* Timed span per schema: string -> digit array conversion, through the
 * multiply, up to (but not including) building the result string. */
static int64_t karatsuba_run(const void *vin, void **out) {
    const KaratsubaInput *in = vin;
    int64_t t0 = now_ns();
    BigNum x = bn_from_str(in->x);
    BigNum y = bn_from_str(in->y);
    BigNum product = bn_karatsuba(&x, &y);
    bn_free(&x);
    bn_free(&y);
    int64_t t1 = now_ns();
    KaratsubaResult *r = xmalloc(sizeof(KaratsubaResult));
    r->product = product;
    *out = r;
    return t1 - t0;
}

static void karatsuba_emit(JsonWriter *w, const void *vr) {
    const KaratsubaResult *r = vr;
    char *s = bn_to_str(&r->product);
    jw_obj_begin(w);
    jw_sep(w); jw_key(w, "product"); jw_str(w, s);
    jw_obj_end(w);
    free(s);
}

static void karatsuba_free_result(void *vr) {
    KaratsubaResult *r = vr;
    bn_free(&r->product);
    free(r);
}

/* ================= fast-exponentiation ================= */

typedef struct { int64_t base, exp, mod; } PowInput;
typedef struct { int64_t result; } PowResult;

static void *fastpow_parse(const JsonValue *input) {
    const JsonValue *base_v = json_obj_get(input, "base");
    const JsonValue *exp_v = json_obj_get(input, "exp");
    const JsonValue *mod_v = json_obj_get(input, "mod");
    if (!json_is_int(base_v) || !json_is_int(exp_v) || !json_is_int(mod_v)) {
        set_err("input.base, input.exp, input.mod must all be integers");
        return NULL;
    }
    int64_t mod = json_int(mod_v);
    if (mod < 2) { set_err("input.mod must be >= 2"); return NULL; }
    int64_t exp = json_int(exp_v);
    if (exp < 0) { set_err("input.exp must be >= 0"); return NULL; }
    PowInput *in = xmalloc(sizeof(PowInput));
    in->base = json_int(base_v);
    in->exp = exp;
    in->mod = mod;
    return in;
}

static void fastpow_free_input(void *p) { free(p); }

/* __int128 keeps a*b from overflowing 64 bits before the modulo, per
 * spec/SCHEMAS.md (mod < 2^31 so a,b < 2^31 after reduction, but
 * intermediate results before reduction can still be up to ~2^62). */
static int64_t modmul(int64_t a, int64_t b, int64_t m) {
    return (int64_t)(((__int128)a * (__int128)b) % (__int128)m);
}

static int64_t modpow(int64_t base, int64_t exp, int64_t mod) {
    int64_t b = base % mod;
    if (b < 0) b += mod;
    int64_t result = 1 % mod;
    while (exp > 0) {
        if (exp & 1) result = modmul(result, b, mod);
        b = modmul(b, b, mod);
        exp >>= 1;
    }
    return result;
}

static int64_t fastpow_run(const void *vin, void **out) {
    const PowInput *in = vin;
    int64_t t0 = now_ns();
    int64_t result = modpow(in->base, in->exp, in->mod);
    int64_t t1 = now_ns();
    PowResult *r = xmalloc(sizeof(PowResult));
    r->result = result;
    *out = r;
    return t1 - t0;
}

static void fastpow_emit(JsonWriter *w, const void *vr) {
    const PowResult *r = vr;
    jw_obj_begin(w);
    jw_sep(w); jw_key(w, "result"); jw_int(w, r->result);
    jw_obj_end(w);
}

static void fastpow_free_result(void *vr) { free(vr); }

void register_arithmetic(AlgoEntry *out, size_t *count) {
    out[(*count)++] = (AlgoEntry){"karatsuba", karatsuba_parse, karatsuba_free_input, karatsuba_run, karatsuba_emit, karatsuba_free_result};
    out[(*count)++] = (AlgoEntry){"fast-exponentiation", fastpow_parse, fastpow_free_input, fastpow_run, fastpow_emit, fastpow_free_result};
}
