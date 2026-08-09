/* mergesort, quicksort — spec/SCHEMAS.md "sorting" group.
 * input: {"a":[int,...]}  output: {"sorted":[int,...]}
 * Timed span (per schema): the sort call including the input-array copy. */
#include <stdlib.h>
#include <string.h>

#include "algos.h"
#include "common.h"

typedef struct { int64_t *a; size_t n; } ArrayInput;
typedef struct { int64_t *sorted; size_t n; } SortedResult;

static void *array_parse(const JsonValue *input) {
    const JsonValue *a_v = json_obj_get(input, "a");
    if (!json_is_array(a_v)) { set_err("input.a must be an array of integers"); return NULL; }
    size_t n = json_arr_len(a_v);
    ArrayInput *in = xmalloc(sizeof(ArrayInput));
    in->n = n;
    in->a = xmalloc(n * sizeof(int64_t));
    for (size_t i = 0; i < n; i++) {
        const JsonValue *e = json_arr_get(a_v, i);
        if (!json_is_int(e)) { set_err("input.a[%zu] must be an integer", i); free(in->a); free(in); return NULL; }
        in->a[i] = json_int(e);
    }
    return in;
}

static void array_free_input(void *p) {
    ArrayInput *in = p;
    free(in->a);
    free(in);
}

static void sorted_emit(JsonWriter *w, const void *vr) {
    const SortedResult *r = vr;
    jw_obj_begin(w);
    jw_sep(w); jw_key(w, "sorted");
    jw_arr_begin(w);
    for (size_t i = 0; i < r->n; i++) { jw_sep(w); jw_int(w, r->sorted[i]); }
    jw_arr_end(w);
    jw_obj_end(w);
}

static void sorted_free_result(void *vr) {
    SortedResult *r = vr;
    free(r->sorted);
    free(r);
}

/* ---- mergesort: plain top-down, O(log n) recursion depth ---- */

static void ms_merge(int64_t *a, int64_t *buf, int64_t lo, int64_t mid, int64_t hi) {
    int64_t i = lo, j = mid, k = lo;
    while (i < mid && j < hi) buf[k++] = (a[i] <= a[j]) ? a[i++] : a[j++];
    while (i < mid) buf[k++] = a[i++];
    while (j < hi) buf[k++] = a[j++];
    memcpy(a + lo, buf + lo, (size_t)(hi - lo) * sizeof(int64_t));
}

static void ms_rec(int64_t *a, int64_t *buf, int64_t lo, int64_t hi) {
    if (hi - lo <= 1) return;
    int64_t mid = lo + (hi - lo) / 2;
    ms_rec(a, buf, lo, mid);
    ms_rec(a, buf, mid, hi);
    ms_merge(a, buf, lo, mid, hi);
}

static int64_t mergesort_run(const void *vin, void **out) {
    const ArrayInput *in = vin;
    int64_t t0 = now_ns();
    int64_t *a = xmalloc(in->n * sizeof(int64_t));
    memcpy(a, in->a, in->n * sizeof(int64_t));
    int64_t *buf = xmalloc(in->n * sizeof(int64_t));
    ms_rec(a, buf, 0, (int64_t)in->n);
    free(buf);
    int64_t t1 = now_ns();
    SortedResult *r = xmalloc(sizeof(SortedResult));
    r->sorted = a;
    r->n = in->n;
    *out = r;
    return t1 - t0;
}

/* ---- quicksort: median-of-3 pivot, insertion sort below QS_CUTOFF,
 * recurse into the smaller partition and loop on the larger one so
 * worst-case stack depth stays O(log n) regardless of pivot quality. ---- */

#define QS_CUTOFF 16

static void qs_insertion_sort(int64_t *a, int64_t lo, int64_t hi) {
    for (int64_t i = lo + 1; i < hi; i++) {
        int64_t key = a[i];
        int64_t j = i - 1;
        while (j >= lo && a[j] > key) { a[j + 1] = a[j]; j--; }
        a[j + 1] = key;
    }
}

/* Numerical-Recipes-style median-of-3 partition. Requires hi_incl - lo >= 2
 * (callers only invoke it above QS_CUTOFF, so this always holds). Places
 * the median at a[lo] and a[hi_incl] such that a[lo] <= pivot <= a[hi_incl]
 * beforehand, which sentinels both scan directions against overrun. */
static int64_t qs_partition(int64_t *a, int64_t lo, int64_t hi_incl) {
    int64_t mid = lo + (hi_incl - lo) / 2;
    int64_t t = a[mid]; a[mid] = a[lo + 1]; a[lo + 1] = t;
    if (a[lo] > a[hi_incl]) { t = a[lo]; a[lo] = a[hi_incl]; a[hi_incl] = t; }
    if (a[lo + 1] > a[hi_incl]) { t = a[lo + 1]; a[lo + 1] = a[hi_incl]; a[hi_incl] = t; }
    if (a[lo] > a[lo + 1]) { t = a[lo]; a[lo] = a[lo + 1]; a[lo + 1] = t; }
    int64_t pivot = a[lo + 1];
    int64_t i = lo + 1, j = hi_incl;
    for (;;) {
        do { i++; } while (a[i] < pivot);
        do { j--; } while (a[j] > pivot);
        if (j < i) break;
        t = a[i]; a[i] = a[j]; a[j] = t;
    }
    a[lo + 1] = a[j];
    a[j] = pivot;
    return j;
}

static void qs_rec(int64_t *a, int64_t lo, int64_t hi) {
    while (hi - lo > QS_CUTOFF) {
        int64_t hi_incl = hi - 1;
        int64_t j = qs_partition(a, lo, hi_incl);
        int64_t left_lo = lo, left_hi = j;
        int64_t right_lo = j + 1, right_hi = hi;
        if (left_hi - left_lo < right_hi - right_lo) {
            qs_rec(a, left_lo, left_hi);
            lo = right_lo;
        } else {
            qs_rec(a, right_lo, right_hi);
            hi = left_hi;
        }
    }
    qs_insertion_sort(a, lo, hi);
}

static int64_t quicksort_run(const void *vin, void **out) {
    const ArrayInput *in = vin;
    int64_t t0 = now_ns();
    int64_t *a = xmalloc(in->n * sizeof(int64_t));
    memcpy(a, in->a, in->n * sizeof(int64_t));
    qs_rec(a, 0, (int64_t)in->n);
    int64_t t1 = now_ns();
    SortedResult *r = xmalloc(sizeof(SortedResult));
    r->sorted = a;
    r->n = in->n;
    *out = r;
    return t1 - t0;
}

void register_sorting(AlgoEntry *out, size_t *count) {
    out[(*count)++] = (AlgoEntry){"mergesort", array_parse, array_free_input, mergesort_run, sorted_emit, sorted_free_result};
    out[(*count)++] = (AlgoEntry){"quicksort", array_parse, array_free_input, quicksort_run, sorted_emit, sorted_free_result};
}
