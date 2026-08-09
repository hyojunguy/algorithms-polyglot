/* lis, edit-distance, lcs, matrix-chain, knapsack-01, subset-sum-dp —
 * spec/SCHEMAS.md "dp" group. */
#include <stdlib.h>
#include <string.h>

#include "algos.h"
#include "common.h"

/* ================= lis ================= */
/* {"a":[int,...]} -> {"length":int,"sequence":[int,...]} - `sequence` is
 * the chosen *values*, in order (strictly increasing); the tie-break
 * among multiple maximum-length subsequences is on the *index* sequence
 * being lexicographically smallest, so the search below operates on
 * indices and only converts to values right before returning. See the
 * MaxSegTree comment in common.h for the reconstruction idea. */

typedef struct { int64_t *a; size_t n; } LisInput;
typedef struct { int64_t length; int64_t *sequence; size_t seq_len; } LisResult;

static void *lis_parse(const JsonValue *input) {
    const JsonValue *a_v = json_obj_get(input, "a");
    if (!json_is_array(a_v)) { set_err("input.a must be an array of integers"); return NULL; }
    size_t n = json_arr_len(a_v);
    LisInput *in = xmalloc(sizeof(LisInput));
    in->n = n;
    in->a = xmalloc(n * sizeof(int64_t));
    for (size_t i = 0; i < n; i++) {
        const JsonValue *e = json_arr_get(a_v, i);
        if (!json_is_int(e)) { set_err("input.a[%zu] must be an integer", i); free(in->a); free(in); return NULL; }
        in->a[i] = json_int(e);
    }
    return in;
}
static void lis_free_input(void *p) { LisInput *in = p; free(in->a); free(in); }

/* out_len[i] = length of the longest strictly increasing subsequence of
 * `arr` ending exactly at i. Classic O(n log n) patience-sort technique:
 * tail_val[k] holds the smallest possible tail value for an increasing
 * run of length k+1 seen so far. */
static void lis_ending_lengths(const int64_t *arr, int64_t n, int64_t *out_len) {
    if (n <= 0) return;
    int64_t *tail_val = xmalloc((size_t)n * sizeof(int64_t));
    int64_t len = 0;
    for (int64_t i = 0; i < n; i++) {
        int64_t lo = 0, hi = len;
        while (lo < hi) {
            int64_t mid = lo + (hi - lo) / 2;
            if (tail_val[mid] >= arr[i]) hi = mid; else lo = mid + 1;
        }
        out_len[i] = lo + 1;
        tail_val[lo] = arr[i];
        if (lo == len) len++;
    }
    free(tail_val);
}

static int64_t lis_run(const void *vin, void **out) {
    const LisInput *in = vin;
    int64_t n = (int64_t)in->n;
    int64_t t0 = now_ns();

    int64_t *after = xmalloc((size_t)(n > 0 ? n : 1) * sizeof(int64_t));
    int64_t length = 0;
    if (n > 0) {
        /* after[i] = length of the longest strictly increasing run
         * *starting* at i. Get it by running the "ending length"
         * routine on the array reversed-and-negated, then mapping back:
         * a strictly increasing run in that transformed array, read
         * backwards, is exactly a strictly increasing run in `a` that
         * starts where the transformed run ends. */
        int64_t *rev_neg = xmalloc((size_t)n * sizeof(int64_t));
        for (int64_t i = 0; i < n; i++) rev_neg[i] = -in->a[n - 1 - i];
        int64_t *end_len_rev = xmalloc((size_t)n * sizeof(int64_t));
        lis_ending_lengths(rev_neg, n, end_len_rev);
        for (int64_t i = 0; i < n; i++) {
            after[i] = end_len_rev[n - 1 - i];
            if (after[i] > length) length = after[i];
        }
        free(rev_neg);
        free(end_len_rev);
    }

    int64_t *sequence = length > 0 ? xmalloc((size_t)length * sizeof(int64_t)) : NULL;
    if (length > 0) {
        /* Bucket indices by their `after` value so we can activate,
         * before processing step t (feasibility threshold L-t), exactly
         * the indices that newly qualify. */
        I64Vec *buckets = xcalloc((size_t)(length + 1), sizeof(I64Vec));
        for (int64_t v = 0; v <= length; v++) i64v_init(&buckets[v]);
        for (int64_t i = 0; i < n; i++) i64v_push(&buckets[after[i]], i);

        MaxSegTree seg = segtree_create(n);
        int64_t next_bucket_to_add = length;
        int64_t prev_idx = -1;
        bool have_prev_val = false;
        int64_t prev_val = 0;
        for (int64_t t = 0; t < length; t++) {
            int64_t threshold = length - t;
            while (next_bucket_to_add >= threshold) {
                I64Vec *b = &buckets[next_bucket_to_add];
                for (size_t k = 0; k < b->len; k++) segtree_activate(&seg, b->data[k], in->a[b->data[k]]);
                next_bucket_to_add--;
            }
            int64_t idx = segtree_leftmost(&seg, prev_idx + 1, n - 1, have_prev_val, prev_val);
            sequence[t] = idx;
            prev_idx = idx;
            prev_val = in->a[idx];
            have_prev_val = true;
        }
        for (int64_t v = 0; v <= length; v++) i64v_free(&buckets[v]);
        free(buckets);
        segtree_free(&seg);
        /* sequence[] holds indices during the tie-break search above
         * (the lexicographically-smallest-index rule genuinely operates
         * on indices), but spec/SCHEMAS.md's output field is the chosen
         * *values*, in order - map in place now that the index sequence
         * is final. */
        for (int64_t t = 0; t < length; t++) sequence[t] = in->a[sequence[t]];
    }
    free(after);

    int64_t t1 = now_ns();
    LisResult *r = xmalloc(sizeof(LisResult));
    r->length = length;
    r->sequence = sequence;
    r->seq_len = (size_t)length;
    *out = r;
    return t1 - t0;
}

static void lis_emit(JsonWriter *w, const void *vr) {
    const LisResult *r = vr;
    jw_obj_begin(w);
    jw_sep(w); jw_key(w, "length"); jw_int(w, r->length);
    jw_sep(w); jw_key(w, "sequence");
    jw_arr_begin(w);
    for (size_t i = 0; i < r->seq_len; i++) { jw_sep(w); jw_int(w, r->sequence[i]); }
    jw_arr_end(w);
    jw_obj_end(w);
}
static void lis_free_result(void *vr) { LisResult *r = vr; free(r->sequence); free(r); }

/* edit-distance and lcs live in dp_strings.c (line-budget split, still
 * registered as part of this "dp" group through register_dp below). */
void register_dp_strings(AlgoEntry *out, size_t *count);

/* ================= matrix-chain ================= */

typedef struct { int64_t *dims; size_t len; } MatrixChainInput; /* len = n_matrices + 1 */
typedef struct { int64_t cost; int64_t *triples; size_t n_triples; } MatrixChainResult; /* triples: flattened i,j,k */

static void *matrixchain_parse(const JsonValue *input) {
    const JsonValue *dims_v = json_obj_get(input, "dims");
    if (!json_is_array(dims_v)) { set_err("input.dims must be an array of integers"); return NULL; }
    size_t len = json_arr_len(dims_v);
    if (len < 1) { set_err("input.dims must have at least 1 element"); return NULL; }
    MatrixChainInput *in = xmalloc(sizeof(MatrixChainInput));
    in->len = len;
    in->dims = xmalloc(len * sizeof(int64_t));
    for (size_t i = 0; i < len; i++) {
        const JsonValue *e = json_arr_get(dims_v, i);
        if (!json_is_int(e)) { set_err("input.dims[%zu] must be an integer", i); free(in->dims); free(in); return NULL; }
        in->dims[i] = json_int(e);
    }
    return in;
}
static void matrixchain_free_input(void *p) { MatrixChainInput *in = p; free(in->dims); free(in); }

static int64_t matrixchain_run(const void *vin, void **out) {
    const MatrixChainInput *in = vin;
    int64_t t0 = now_ns();
    int64_t n = (int64_t)in->len - 1; /* number of matrices */
    const int64_t *dims = in->dims;

    int64_t *cost = NULL, *split = NULL;
    size_t stride = (size_t)(n > 0 ? n : 1);
    if (n > 0) {
        cost = xcalloc((size_t)n * stride, sizeof(int64_t));
        split = xcalloc((size_t)n * stride, sizeof(int64_t));
        for (int64_t chain_len = 2; chain_len <= n; chain_len++) {
            for (int64_t i = 0; i + chain_len - 1 < n; i++) {
                int64_t j = i + chain_len - 1;
                int64_t best_cost = -1, best_k = -1;
                for (int64_t k = i; k < j; k++) {
                    int64_t c = cost[(size_t)i * stride + (size_t)k] + cost[(size_t)(k + 1) * stride + (size_t)j] +
                                dims[i] * dims[k + 1] * dims[j + 1];
                    if (best_cost < 0 || c < best_cost) { best_cost = c; best_k = k; }
                }
                cost[(size_t)i * stride + (size_t)j] = best_cost;
                split[(size_t)i * stride + (size_t)j] = best_k;
            }
        }
    }

    size_t n_triples = (n > 1) ? (size_t)(n * (n - 1) / 2) : 0;
    int64_t *triples = n_triples > 0 ? xmalloc(n_triples * 3 * sizeof(int64_t)) : NULL;
    size_t p = 0;
    for (int64_t i = 0; i < n - 1; i++) {
        for (int64_t j = i + 1; j < n; j++) {
            triples[p++] = i;
            triples[p++] = j;
            triples[p++] = split[(size_t)i * stride + (size_t)j];
        }
    }
    int64_t total_cost = (n > 0) ? cost[(size_t)0 * stride + (size_t)(n - 1)] : 0;
    free(cost);
    free(split);

    int64_t t1 = now_ns();
    MatrixChainResult *r = xmalloc(sizeof(MatrixChainResult));
    r->cost = total_cost;
    r->triples = triples;
    r->n_triples = n_triples;
    *out = r;
    return t1 - t0;
}
static void matrixchain_emit(JsonWriter *w, const void *vr) {
    const MatrixChainResult *r = vr;
    jw_obj_begin(w);
    jw_sep(w); jw_key(w, "cost"); jw_int(w, r->cost);
    jw_sep(w); jw_key(w, "split");
    jw_arr_begin(w);
    for (size_t i = 0; i < r->n_triples; i++) {
        jw_sep(w);
        jw_arr_begin(w);
        jw_sep(w); jw_int(w, r->triples[i * 3 + 0]);
        jw_sep(w); jw_int(w, r->triples[i * 3 + 1]);
        jw_sep(w); jw_int(w, r->triples[i * 3 + 2]);
        jw_arr_end(w);
    }
    jw_arr_end(w);
    jw_obj_end(w);
}
static void matrixchain_free_result(void *vr) { MatrixChainResult *r = vr; free(r->triples); free(r); }

/* ================= knapsack-01 ================= */

typedef struct { int64_t *w, *v; size_t n; int64_t capacity; } KnapsackInput;
typedef struct { int64_t value; int64_t *chosen; size_t chosen_len; } KnapsackResult;

static void *knapsack_parse(const JsonValue *input) {
    const JsonValue *items_v = json_obj_get(input, "items");
    const JsonValue *cap_v = json_obj_get(input, "capacity");
    if (!json_is_array(items_v) || !json_is_int(cap_v)) { set_err("input.items (array) and input.capacity (int) required"); return NULL; }
    int64_t capacity = json_int(cap_v);
    if (capacity < 0) { set_err("input.capacity must be >= 0"); return NULL; }
    size_t n = json_arr_len(items_v);
    KnapsackInput *in = xmalloc(sizeof(KnapsackInput));
    in->n = n;
    in->capacity = capacity;
    in->w = xmalloc(n * sizeof(int64_t));
    in->v = xmalloc(n * sizeof(int64_t));
    for (size_t i = 0; i < n; i++) {
        const JsonValue *e = json_arr_get(items_v, i);
        if (!json_is_array(e) || json_arr_len(e) != 2) { set_err("input.items[%zu] must be [weight,value]", i); free(in->w); free(in->v); free(in); return NULL; }
        in->w[i] = json_int(json_arr_get(e, 0));
        in->v[i] = json_int(json_arr_get(e, 1));
        if (in->w[i] < 0) { set_err("input.items[%zu].weight must be >= 0", i); free(in->w); free(in->v); free(in); return NULL; }
    }
    return in;
}
static void knapsack_free_input(void *p) { KnapsackInput *in = p; free(in->w); free(in->v); free(in); }

/* dp[i][c] = best value achievable from items i..n-1 with capacity c - a
 * *suffix* dp, so the forward reconstruction below can greedily prefer
 * including the smallest index whenever that stays exactly optimal
 * (spec/SCHEMAS.md's tie-break). The `rem_val > 0` loop guard is load-
 * bearing, not an optimization: once the target value is met, the
 * lexicographically smallest remaining choice is to stop, even if some
 * zero-value item further out would still "fit" - a longer index
 * sequence is worse than the true prefix that already achieves the
 * optimum. */
static int64_t knapsack_run(const void *vin, void **out) {
    const KnapsackInput *in = vin;
    int64_t t0 = now_ns();
    int64_t n = (int64_t)in->n;
    int64_t cap = in->capacity;
    size_t stride = (size_t)cap + 1;
    int64_t *dp = xmalloc((size_t)(n + 1) * stride * sizeof(int64_t));
#define DP(i, c) dp[(size_t)(i) * stride + (size_t)(c)]
    for (int64_t c = 0; c <= cap; c++) DP(n, c) = 0;
    for (int64_t i = n - 1; i >= 0; i--) {
        for (int64_t c = 0; c <= cap; c++) {
            int64_t best = DP(i + 1, c);
            if (in->w[i] <= c) {
                int64_t with_item = DP(i + 1, c - in->w[i]) + in->v[i];
                if (with_item > best) best = with_item;
            }
            DP(i, c) = best;
        }
    }
    int64_t opt_value = DP(0, cap);

    I64Vec chosen; i64v_init(&chosen);
    int64_t rem_cap = cap, rem_val = opt_value;
    for (int64_t i = 0; i < n && rem_val > 0; i++) {
        if (in->w[i] <= rem_cap && DP(i + 1, rem_cap - in->w[i]) == rem_val - in->v[i]) {
            i64v_push(&chosen, i);
            rem_cap -= in->w[i];
            rem_val -= in->v[i];
        }
    }
#undef DP
    free(dp);

    int64_t t1 = now_ns();
    KnapsackResult *r = xmalloc(sizeof(KnapsackResult));
    r->value = opt_value;
    r->chosen = chosen.data;
    r->chosen_len = chosen.len;
    *out = r;
    return t1 - t0;
}
static void knapsack_emit(JsonWriter *w, const void *vr) {
    const KnapsackResult *r = vr;
    jw_obj_begin(w);
    jw_sep(w); jw_key(w, "chosen");
    jw_arr_begin(w);
    for (size_t i = 0; i < r->chosen_len; i++) { jw_sep(w); jw_int(w, r->chosen[i]); }
    jw_arr_end(w);
    jw_sep(w); jw_key(w, "value"); jw_int(w, r->value);
    jw_obj_end(w);
}
static void knapsack_free_result(void *vr) { KnapsackResult *r = vr; free(r->chosen); free(r); }

/* ================= subset-sum-dp ================= */
/* Must produce byte-identical output to subset-sum-backtracking on the
 * same input (spec/SCHEMAS.md). Same suffix-dp + greedy shape as
 * knapsack-01, minus the value dimension. */

typedef struct { int64_t *a; size_t n; int64_t target; } SubsetSumDpInput;
typedef struct { bool exists; int64_t *subset; size_t subset_len; } SubsetSumDpResult;

static void *subsetsumdp_parse(const JsonValue *input) {
    const JsonValue *a_v = json_obj_get(input, "a");
    const JsonValue *t_v = json_obj_get(input, "target");
    if (!json_is_array(a_v) || !json_is_int(t_v)) { set_err("input.a (array) and input.target (int) required"); return NULL; }
    int64_t target = json_int(t_v);
    if (target < 0) { set_err("input.target must be >= 0"); return NULL; }
    size_t n = json_arr_len(a_v);
    SubsetSumDpInput *in = xmalloc(sizeof(SubsetSumDpInput));
    in->n = n;
    in->target = target;
    in->a = xmalloc(n * sizeof(int64_t));
    for (size_t i = 0; i < n; i++) {
        const JsonValue *e = json_arr_get(a_v, i);
        if (!json_is_int(e)) { set_err("input.a[%zu] must be an integer", i); free(in->a); free(in); return NULL; }
        in->a[i] = json_int(e);
    }
    return in;
}
static void subsetsumdp_free_input(void *p) { SubsetSumDpInput *in = p; free(in->a); free(in); }

static int64_t subsetsumdp_run(const void *vin, void **out) {
    const SubsetSumDpInput *in = vin;
    int64_t t0 = now_ns();
    int64_t n = (int64_t)in->n;
    int64_t target = in->target;
    size_t stride = (size_t)target + 1;
    bool *dp = xmalloc((size_t)(n + 1) * stride * sizeof(bool));
#define DP(i, s) dp[(size_t)(i) * stride + (size_t)(s)]
    DP(n, 0) = true;
    for (int64_t s = 1; s <= target; s++) DP(n, s) = false;
    for (int64_t i = n - 1; i >= 0; i--) {
        for (int64_t s = 0; s <= target; s++) {
            bool ok = DP(i + 1, s);
            if (!ok && in->a[i] > 0 && in->a[i] <= s) ok = DP(i + 1, s - in->a[i]);
            DP(i, s) = ok;
        }
    }
    bool exists = DP(0, target);

    I64Vec subset; i64v_init(&subset);
    int64_t rem = target;
    for (int64_t i = 0; exists && i < n && rem > 0; i++) {
        if (in->a[i] > 0 && in->a[i] <= rem && DP(i + 1, rem - in->a[i])) {
            i64v_push(&subset, i);
            rem -= in->a[i];
        }
    }
#undef DP
    free(dp);

    int64_t t1 = now_ns();
    SubsetSumDpResult *r = xmalloc(sizeof(SubsetSumDpResult));
    r->exists = exists;
    r->subset = subset.data;
    r->subset_len = subset.len;
    *out = r;
    return t1 - t0;
}
static void subsetsumdp_emit(JsonWriter *w, const void *vr) {
    const SubsetSumDpResult *r = vr;
    jw_obj_begin(w);
    jw_sep(w); jw_key(w, "exists"); jw_bool(w, r->exists);
    jw_sep(w); jw_key(w, "subset");
    jw_arr_begin(w);
    for (size_t i = 0; i < r->subset_len; i++) { jw_sep(w); jw_int(w, r->subset[i]); }
    jw_arr_end(w);
    jw_obj_end(w);
}
static void subsetsumdp_free_result(void *vr) { SubsetSumDpResult *r = vr; free(r->subset); free(r); }

void register_dp(AlgoEntry *out, size_t *count) {
    out[(*count)++] = (AlgoEntry){"lis", lis_parse, lis_free_input, lis_run, lis_emit, lis_free_result};
    register_dp_strings(out, count);
    out[(*count)++] = (AlgoEntry){"matrix-chain", matrixchain_parse, matrixchain_free_input, matrixchain_run, matrixchain_emit, matrixchain_free_result};
    out[(*count)++] = (AlgoEntry){"knapsack-01", knapsack_parse, knapsack_free_input, knapsack_run, knapsack_emit, knapsack_free_result};
    out[(*count)++] = (AlgoEntry){"subset-sum-dp", subsetsumdp_parse, subsetsumdp_free_input, subsetsumdp_run, subsetsumdp_emit, subsetsumdp_free_result};
}
