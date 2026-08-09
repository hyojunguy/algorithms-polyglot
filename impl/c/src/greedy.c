/* huffman, interval-scheduling, fractional-knapsack —
 * spec/SCHEMAS.md "greedy" group. */
#include <stdlib.h>
#include <string.h>

#include "algos.h"
#include "common.h"

/* ================= huffman ================= */
/* {"freq":[[symbol,count],...]} -> {"total_bits":int,"lengths":[[symbol,len],...]}.
 * spec/SCHEMAS.md is explicit that only the *length multiset* is
 * guaranteed unique across implementations (tree shape - and thus which
 * specific tied-weight symbol gets which length - can differ). We pick
 * one well-defined, deterministic tie-break: a stable min-heap keyed on
 * (count, creation-order), where leaves are created in input order and
 * merged nodes afterward in merge order. This is the natural behavior
 * of a textbook priority-queue Huffman implementation. */

typedef struct { int64_t *symbol, *count; size_t n; } HuffmanInput;
typedef struct { int64_t total_bits; int64_t *symbol, *length; size_t n; } HuffmanResult;

static void *huffman_parse(const JsonValue *input) {
    const JsonValue *freq_v = json_obj_get(input, "freq");
    if (!json_is_array(freq_v)) { set_err("input.freq must be an array of [symbol,count] pairs"); return NULL; }
    size_t n = json_arr_len(freq_v);
    HuffmanInput *in = xmalloc(sizeof(HuffmanInput));
    in->n = n;
    in->symbol = xmalloc(n * sizeof(int64_t));
    in->count = xmalloc(n * sizeof(int64_t));
    for (size_t i = 0; i < n; i++) {
        const JsonValue *e = json_arr_get(freq_v, i);
        if (!json_is_array(e) || json_arr_len(e) != 2) { set_err("input.freq[%zu] must be [symbol,count]", i); free(in->symbol); free(in->count); free(in); return NULL; }
        in->symbol[i] = json_int(json_arr_get(e, 0));
        in->count[i] = json_int(json_arr_get(e, 1));
        if (in->count[i] < 1) { set_err("input.freq[%zu].count must be >= 1", i); free(in->symbol); free(in->count); free(in); return NULL; }
    }
    return in;
}
static void huffman_free_input(void *p) { HuffmanInput *in = p; free(in->symbol); free(in->count); free(in); }

typedef struct { int64_t count, seq; int64_t node; } HeapEntry;

static void heap_sift_up(HeapEntry *h, int64_t i) {
    while (i > 0) {
        int64_t parent = (i - 1) / 2;
        if (h[parent].count < h[i].count || (h[parent].count == h[i].count && h[parent].seq <= h[i].seq)) break;
        HeapEntry t = h[parent]; h[parent] = h[i]; h[i] = t;
        i = parent;
    }
}
static void heap_sift_down(HeapEntry *h, int64_t size, int64_t i) {
    for (;;) {
        int64_t l = 2 * i + 1, r = 2 * i + 2, smallest = i;
        if (l < size && (h[l].count < h[smallest].count || (h[l].count == h[smallest].count && h[l].seq < h[smallest].seq))) smallest = l;
        if (r < size && (h[r].count < h[smallest].count || (h[r].count == h[smallest].count && h[r].seq < h[smallest].seq))) smallest = r;
        if (smallest == i) break;
        HeapEntry t = h[i]; h[i] = h[smallest]; h[smallest] = t;
        i = smallest;
    }
}

typedef struct { int64_t symbol, length; } SymLen;
static int cmp_symlen_asc(const void *pa, const void *pb) {
    int64_t a = ((const SymLen *)pa)->symbol, b = ((const SymLen *)pb)->symbol;
    return (a > b) - (a < b);
}

/* Tree stored as flat arrays over "node id": leaves are ids [0,n), merges
 * are ids [n, 2n-1). left/right are -1 for leaves. */
static int64_t huffman_run(const void *vin, void **out) {
    const HuffmanInput *in = vin;
    int64_t t0 = now_ns();
    int64_t n = (int64_t)in->n;

    int64_t total_bits = 0;
    int64_t *out_symbol = n > 0 ? xmalloc((size_t)n * sizeof(int64_t)) : NULL;
    int64_t *out_length = n > 0 ? xmalloc((size_t)n * sizeof(int64_t)) : NULL;

    if (n == 1) {
        out_symbol[0] = in->symbol[0];
        out_length[0] = 1;
        total_bits = in->count[0] * 1;
    } else if (n > 1) {
        int64_t total_nodes = 2 * n - 1;
        int64_t *left = xmalloc((size_t)total_nodes * sizeof(int64_t));
        int64_t *right = xmalloc((size_t)total_nodes * sizeof(int64_t));
        int64_t *node_count = xmalloc((size_t)total_nodes * sizeof(int64_t));
        for (int64_t i = 0; i < n; i++) { left[i] = -1; right[i] = -1; node_count[i] = in->count[i]; }

        HeapEntry *heap = xmalloc((size_t)n * sizeof(HeapEntry));
        int64_t heap_size = n;
        for (int64_t i = 0; i < n; i++) heap[i] = (HeapEntry){in->count[i], i, i};
        for (int64_t i = n / 2 - 1; i >= 0; i--) heap_sift_down(heap, heap_size, i);

        int64_t next_seq = n;
        int64_t next_node = n;
        int64_t root = -1;
        while (heap_size > 1) {
            HeapEntry a = heap[0];
            heap[0] = heap[--heap_size];
            heap_sift_down(heap, heap_size, 0);
            HeapEntry b = heap[0];
            heap[0] = heap[--heap_size];
            heap_sift_down(heap, heap_size, 0);

            int64_t merged = next_node++;
            left[merged] = a.node;
            right[merged] = b.node;
            node_count[merged] = a.count + b.count;
            heap[heap_size++] = (HeapEntry){node_count[merged], next_seq++, merged};
            heap_sift_up(heap, heap_size - 1);
            root = merged;
        }
        free(heap);

        /* Iterative depth-first walk (explicit stack: internal-tree depth
         * can reach O(n) for a maximally skewed frequency distribution,
         * and n scales to the hundreds of thousands per bench_n). */
        int64_t *depth = xmalloc((size_t)total_nodes * sizeof(int64_t));
        int64_t *stack = xmalloc((size_t)total_nodes * sizeof(int64_t));
        int64_t sp = 0;
        depth[root] = 0;
        stack[sp++] = root;
        while (sp > 0) {
            int64_t node = stack[--sp];
            if (left[node] == -1) continue; /* leaf */
            depth[left[node]] = depth[node] + 1;
            depth[right[node]] = depth[node] + 1;
            stack[sp++] = left[node];
            stack[sp++] = right[node];
        }
        free(stack);

        for (int64_t i = 0; i < n; i++) {
            out_symbol[i] = in->symbol[i];
            out_length[i] = depth[i];
            total_bits += in->count[i] * depth[i];
        }
        free(depth);
        free(left);
        free(right);
        free(node_count);
    }

    /* Sort the (symbol,length) pairs by symbol ascending for output.
     * qsort, not insertion sort: n scales to 500k in bench_n. */
    if (n > 1) {
        SymLen *pairs = xmalloc((size_t)n * sizeof(SymLen));
        for (int64_t i = 0; i < n; i++) { pairs[i].symbol = out_symbol[i]; pairs[i].length = out_length[i]; }
        qsort(pairs, (size_t)n, sizeof(SymLen), cmp_symlen_asc);
        for (int64_t i = 0; i < n; i++) { out_symbol[i] = pairs[i].symbol; out_length[i] = pairs[i].length; }
        free(pairs);
    }

    int64_t t1 = now_ns();
    HuffmanResult *r = xmalloc(sizeof(HuffmanResult));
    r->total_bits = total_bits;
    r->symbol = out_symbol;
    r->length = out_length;
    r->n = (size_t)n;
    *out = r;
    return t1 - t0;
}
static void huffman_emit(JsonWriter *w, const void *vr) {
    const HuffmanResult *r = vr;
    jw_obj_begin(w);
    jw_sep(w); jw_key(w, "lengths");
    jw_arr_begin(w);
    for (size_t i = 0; i < r->n; i++) {
        jw_sep(w);
        jw_arr_begin(w);
        jw_sep(w); jw_int(w, r->symbol[i]);
        jw_sep(w); jw_int(w, r->length[i]);
        jw_arr_end(w);
    }
    jw_arr_end(w);
    jw_sep(w); jw_key(w, "total_bits"); jw_int(w, r->total_bits);
    jw_obj_end(w);
}
static void huffman_free_result(void *vr) { HuffmanResult *r = vr; free(r->symbol); free(r->length); free(r); }

/* ================= interval-scheduling ================= */

typedef struct { int64_t *start, *end; size_t n; } IntervalInput;
typedef struct { int64_t count; int64_t *chosen; size_t chosen_len; } IntervalResult;

static void *interval_parse(const JsonValue *input) {
    const JsonValue *iv = json_obj_get(input, "intervals");
    if (!json_is_array(iv)) { set_err("input.intervals must be an array of [start,end] pairs"); return NULL; }
    size_t n = json_arr_len(iv);
    IntervalInput *in = xmalloc(sizeof(IntervalInput));
    in->n = n;
    in->start = xmalloc(n * sizeof(int64_t));
    in->end = xmalloc(n * sizeof(int64_t));
    for (size_t i = 0; i < n; i++) {
        const JsonValue *e = json_arr_get(iv, i);
        if (!json_is_array(e) || json_arr_len(e) != 2) { set_err("input.intervals[%zu] must be [start,end]", i); free(in->start); free(in->end); free(in); return NULL; }
        in->start[i] = json_int(json_arr_get(e, 0));
        in->end[i] = json_int(json_arr_get(e, 1));
        if (in->start[i] >= in->end[i]) { set_err("input.intervals[%zu] must have start < end", i); free(in->start); free(in->end); free(in); return NULL; }
    }
    return in;
}
static void interval_free_input(void *p) { IntervalInput *in = p; free(in->start); free(in->end); free(in); }

typedef struct { const IntervalInput *in; } IntervalSortCtx;
static IntervalSortCtx g_interval_ctx; /* qsort has no user-data parameter in C11 */

static int cmp_interval_order(const void *pa, const void *pb) {
    int64_t a = *(const int64_t *)pa, b = *(const int64_t *)pb;
    const IntervalInput *in = g_interval_ctx.in;
    if (in->end[a] != in->end[b]) return (in->end[a] > in->end[b]) - (in->end[a] < in->end[b]);
    if (in->start[a] != in->start[b]) return (in->start[a] > in->start[b]) - (in->start[a] < in->start[b]);
    return (a > b) - (a < b);
}

static int64_t interval_run(const void *vin, void **out) {
    const IntervalInput *in = vin;
    int64_t t0 = now_ns();
    int64_t n = (int64_t)in->n;
    int64_t *order = n > 0 ? xmalloc((size_t)n * sizeof(int64_t)) : NULL;
    for (int64_t i = 0; i < n; i++) order[i] = i;
    g_interval_ctx.in = in;
    if (n > 1) qsort(order, (size_t)n, sizeof(int64_t), cmp_interval_order);

    I64Vec chosen; i64v_init(&chosen);
    int64_t last_end = 0;
    bool have_last = false;
    for (int64_t k = 0; k < n; k++) {
        int64_t idx = order[k];
        if (!have_last || in->start[idx] >= last_end) {
            i64v_push(&chosen, idx);
            last_end = in->end[idx];
            have_last = true;
        }
    }
    free(order);
    qsort(chosen.data, chosen.len, sizeof(int64_t), cmp_i64_asc);

    int64_t t1 = now_ns();
    IntervalResult *r = xmalloc(sizeof(IntervalResult));
    r->count = (int64_t)chosen.len;
    r->chosen = chosen.data;
    r->chosen_len = chosen.len;
    *out = r;
    return t1 - t0;
}
static void interval_emit(JsonWriter *w, const void *vr) {
    const IntervalResult *r = vr;
    jw_obj_begin(w);
    jw_sep(w); jw_key(w, "chosen");
    jw_arr_begin(w);
    for (size_t i = 0; i < r->chosen_len; i++) { jw_sep(w); jw_int(w, r->chosen[i]); }
    jw_arr_end(w);
    jw_sep(w); jw_key(w, "count"); jw_int(w, r->count);
    jw_obj_end(w);
}
static void interval_free_result(void *vr) { IntervalResult *r = vr; free(r->chosen); free(r); }

/* ================= fractional-knapsack ================= */

typedef struct { int64_t *w, *v; size_t n; int64_t capacity; } FracKnapsackInput;
typedef struct { int64_t value_x1000; } FracKnapsackResult;

static void *frac_parse(const JsonValue *input) {
    const JsonValue *items_v = json_obj_get(input, "items");
    const JsonValue *cap_v = json_obj_get(input, "capacity");
    if (!json_is_array(items_v) || !json_is_int(cap_v)) { set_err("input.items (array) and input.capacity (int) required"); return NULL; }
    int64_t capacity = json_int(cap_v);
    if (capacity < 0) { set_err("input.capacity must be >= 0"); return NULL; }
    size_t n = json_arr_len(items_v);
    FracKnapsackInput *in = xmalloc(sizeof(FracKnapsackInput));
    in->n = n;
    in->capacity = capacity;
    in->w = xmalloc(n * sizeof(int64_t));
    in->v = xmalloc(n * sizeof(int64_t));
    for (size_t i = 0; i < n; i++) {
        const JsonValue *e = json_arr_get(items_v, i);
        if (!json_is_array(e) || json_arr_len(e) != 2) { set_err("input.items[%zu] must be [weight,value]", i); free(in->w); free(in->v); free(in); return NULL; }
        in->w[i] = json_int(json_arr_get(e, 0));
        in->v[i] = json_int(json_arr_get(e, 1));
        if (in->w[i] < 0 || in->v[i] < 0) { set_err("input.items[%zu] weight/value must be >= 0", i); free(in->w); free(in->v); free(in); return NULL; }
    }
    return in;
}
static void frac_free_input(void *p) { FracKnapsackInput *in = p; free(in->w); free(in->v); free(in); }

typedef struct { const FracKnapsackInput *in; } FracSortCtx;
static FracSortCtx g_frac_ctx;

/* Higher value/weight ratio first, compared via cross-multiplication (in
 * __int128, since v[a]*w[b] can exceed 64 bits) so no floating point or
 * division is needed. Only ever called on the positive-weight subset -
 * zero-weight items (unboundedly good ratio) are pulled out and always
 * taken in full before this comparator runs at all. */
static int cmp_frac_ratio_desc(const void *pa, const void *pb) {
    int64_t a = *(const int64_t *)pa, b = *(const int64_t *)pb;
    const FracKnapsackInput *in = g_frac_ctx.in;
    __int128 lhs = (__int128)in->v[a] * in->w[b];
    __int128 rhs = (__int128)in->v[b] * in->w[a];
    if (lhs != rhs) return (lhs < rhs) - (lhs > rhs); /* descending ratio */
    return (a > b) - (a < b);
}

static int64_t frac_run(const void *vin, void **out) {
    const FracKnapsackInput *in = vin;
    int64_t t0 = now_ns();
    int64_t n = (int64_t)in->n;

    __int128 value_x1000 = 0;
    int64_t remaining = in->capacity;

    I64Vec positive_weight; i64v_init(&positive_weight);
    for (int64_t i = 0; i < n; i++) {
        if (in->w[i] == 0) {
            value_x1000 += (__int128)in->v[i] * 1000;
        } else {
            i64v_push(&positive_weight, i);
        }
    }
    g_frac_ctx.in = in;
    if (positive_weight.len > 1) qsort(positive_weight.data, positive_weight.len, sizeof(int64_t), cmp_frac_ratio_desc);

    for (size_t k = 0; k < positive_weight.len && remaining > 0; k++) {
        int64_t idx = positive_weight.data[k];
        if (in->w[idx] <= remaining) {
            value_x1000 += (__int128)in->v[idx] * 1000;
            remaining -= in->w[idx];
        } else {
            value_x1000 += ((__int128)in->v[idx] * 1000 * remaining) / in->w[idx];
            remaining = 0;
        }
    }
    i64v_free(&positive_weight);

    int64_t t1 = now_ns();
    FracKnapsackResult *r = xmalloc(sizeof(FracKnapsackResult));
    r->value_x1000 = (int64_t)value_x1000;
    *out = r;
    return t1 - t0;
}
static void frac_emit(JsonWriter *w, const void *vr) {
    const FracKnapsackResult *r = vr;
    jw_obj_begin(w);
    jw_sep(w); jw_key(w, "value_x1000"); jw_int(w, r->value_x1000);
    jw_obj_end(w);
}
static void frac_free_result(void *vr) { free(vr); }

void register_greedy(AlgoEntry *out, size_t *count) {
    out[(*count)++] = (AlgoEntry){"huffman", huffman_parse, huffman_free_input, huffman_run, huffman_emit, huffman_free_result};
    out[(*count)++] = (AlgoEntry){"interval-scheduling", interval_parse, interval_free_input, interval_run, interval_emit, interval_free_result};
    out[(*count)++] = (AlgoEntry){"fractional-knapsack", frac_parse, frac_free_input, frac_run, frac_emit, frac_free_result};
}
