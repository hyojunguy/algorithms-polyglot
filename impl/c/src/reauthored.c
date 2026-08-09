/* Re-authored problem set (spec/problem-schemas.md is the authority on
 * shape/tie-break for everything in this file, not problems/<slug>/problem.md
 * prose where they differ).
 *
 * Batch 1: p-tower-shadow (monotonic stack), p-ribbon-cut (binary search
 * on the answer). More problems are appended in later batches. */
#include <stdlib.h>
#include <string.h>

#include "algos.h"
#include "common.h"

/* ================= p-tower-shadow ================= */
/* {"heights":[int]} -> {"blocked":[int]}. blocked[i] = distance to the
 * nearest j>i with heights[j] STRICTLY greater than heights[i], else 0.
 * Equal height must NOT block (spec trap: pop condition must be `<`,
 * never `<=`, so equal-height indices stay on the stack). */

typedef struct { int64_t *heights; size_t n; } TowerInput;
typedef struct { int64_t *blocked; size_t n; } TowerResult;

static void *tower_parse(const JsonValue *input) {
    const JsonValue *hv = json_obj_get(input, "heights");
    if (!json_is_array(hv)) { set_err("input.heights must be an array of ints"); return NULL; }
    size_t n = json_arr_len(hv);
    TowerInput *in = xmalloc(sizeof(TowerInput));
    in->n = n;
    in->heights = n > 0 ? xmalloc(n * sizeof(int64_t)) : NULL;
    for (size_t i = 0; i < n; i++) {
        const JsonValue *e = json_arr_get(hv, i);
        if (!json_is_int(e)) { set_err("input.heights[%zu] must be an int", i); free(in->heights); free(in); return NULL; }
        in->heights[i] = json_int(e);
    }
    return in;
}
static void tower_free_input(void *p) { TowerInput *in = p; free(in->heights); free(in); }

static int64_t tower_run(const void *vin, void **out) {
    const TowerInput *in = vin;
    int64_t t0 = now_ns();
    int64_t n = (int64_t)in->n;

    int64_t *blocked = n > 0 ? xcalloc((size_t)n, sizeof(int64_t)) : NULL;
    int64_t *stack = n > 0 ? xmalloc((size_t)n * sizeof(int64_t)) : NULL;
    int64_t sp = 0;

    for (int64_t j = 0; j < n; j++) {
        while (sp > 0 && in->heights[stack[sp - 1]] < in->heights[j]) {
            int64_t k = stack[--sp];
            blocked[k] = j - k;
        }
        stack[sp++] = j;
    }
    /* Anything left on the stack has no strictly-taller tower to its
     * right; blocked[] was xcalloc'd to 0, so those entries are already
     * correct and need no further writes. */
    free(stack);

    int64_t t1 = now_ns();
    TowerResult *r = xmalloc(sizeof(TowerResult));
    r->blocked = blocked;
    r->n = (size_t)n;
    *out = r;
    return t1 - t0;
}
static void tower_emit(JsonWriter *w, const void *vr) {
    const TowerResult *r = vr;
    jw_obj_begin(w);
    jw_sep(w); jw_key(w, "blocked");
    jw_arr_begin(w);
    for (size_t i = 0; i < r->n; i++) { jw_sep(w); jw_int(w, r->blocked[i]); }
    jw_arr_end(w);
    jw_obj_end(w);
}
static void tower_free_result(void *vr) { TowerResult *r = vr; free(r->blocked); free(r); }

/* ================= p-ribbon-cut ================= */
/* {"ribbons":[int],"pieces":int} -> {"length":int}. Binary search on the
 * answer L: feasible(L) = sum(floor(ribbons[i]/L)) >= pieces is monotone
 * non-increasing in L, so the feasible set is a prefix [1, best]. `pieces`
 * can be up to 1e12 and the piece-count sum can reach ~1e14 at L=1 with
 * n=1e5 ribbons of 1e9 each - both need int64_t, never int. */

typedef struct { int64_t *ribbons; size_t n; int64_t pieces; } RibbonInput;
typedef struct { int64_t length; } RibbonResult;

static void *ribbon_parse(const JsonValue *input) {
    const JsonValue *rv = json_obj_get(input, "ribbons");
    const JsonValue *pv = json_obj_get(input, "pieces");
    if (!json_is_array(rv) || !json_is_int(pv)) { set_err("input.ribbons (array) and input.pieces (int) required"); return NULL; }
    int64_t pieces = json_int(pv);
    if (pieces < 1) { set_err("input.pieces must be >= 1"); return NULL; }
    size_t n = json_arr_len(rv);
    if (n == 0) { set_err("input.ribbons must be non-empty"); return NULL; }
    RibbonInput *in = xmalloc(sizeof(RibbonInput));
    in->n = n;
    in->pieces = pieces;
    in->ribbons = xmalloc(n * sizeof(int64_t));
    for (size_t i = 0; i < n; i++) {
        const JsonValue *e = json_arr_get(rv, i);
        if (!json_is_int(e)) { set_err("input.ribbons[%zu] must be an int", i); free(in->ribbons); free(in); return NULL; }
        int64_t len = json_int(e);
        if (len < 1) { set_err("input.ribbons[%zu] must be >= 1", i); free(in->ribbons); free(in); return NULL; }
        in->ribbons[i] = len;
    }
    return in;
}
static void ribbon_free_input(void *p) { RibbonInput *in = p; free(in->ribbons); free(in); }

/* Total piece count at cut length `len`, short-circuiting the moment it
 * reaches `pieces` (the count alone can hit ~5e10 in the trap vector -
 * bail out instead of summing the rest). */
static int64_t ribbon_feasible_count(const RibbonInput *in, int64_t len, int64_t pieces) {
    int64_t total = 0;
    for (size_t i = 0; i < in->n; i++) {
        total += in->ribbons[i] / len;
        if (total >= pieces) return total;
    }
    return total;
}

static int64_t ribbon_run(const void *vin, void **out) {
    const RibbonInput *in = vin;
    int64_t t0 = now_ns();

    int64_t hi = 0;
    for (size_t i = 0; i < in->n; i++) if (in->ribbons[i] > hi) hi = in->ribbons[i];
    int64_t lo = 1;
    int64_t best = 0;
    while (lo <= hi) {
        int64_t mid = lo + (hi - lo) / 2;
        if (ribbon_feasible_count(in, mid, in->pieces) >= in->pieces) {
            best = mid;
            lo = mid + 1;
        } else {
            hi = mid - 1;
        }
    }

    int64_t t1 = now_ns();
    RibbonResult *r = xmalloc(sizeof(RibbonResult));
    r->length = best;
    *out = r;
    return t1 - t0;
}
static void ribbon_emit(JsonWriter *w, const void *vr) {
    const RibbonResult *r = vr;
    jw_obj_begin(w);
    jw_sep(w); jw_key(w, "length"); jw_int(w, r->length);
    jw_obj_end(w);
}
static void ribbon_free_result(void *vr) { free(vr); }

/* ================= p-signal-decay ================= */
/* {"strength":[int]} -> {"pairs":int}. pairs = count of i<j with
 * strength[i] >= 2*strength[j]. Merge-sort-based counting: the cross
 * comparison predicate (>= 2x) is NOT the same predicate merge uses to
 * order elements (plain >), so the count is accumulated in a dedicated
 * two-pointer pass BEFORE the ordinary merge, not folded into it. */

typedef struct { int64_t *strength; size_t n; } SignalInput;
typedef struct { int64_t pairs; } SignalResult;

static void *signal_parse(const JsonValue *input) {
    const JsonValue *sv = json_obj_get(input, "strength");
    if (!json_is_array(sv)) { set_err("input.strength must be an array of ints"); return NULL; }
    size_t n = json_arr_len(sv);
    SignalInput *in = xmalloc(sizeof(SignalInput));
    in->n = n;
    in->strength = n > 0 ? xmalloc(n * sizeof(int64_t)) : NULL;
    for (size_t i = 0; i < n; i++) {
        const JsonValue *e = json_arr_get(sv, i);
        if (!json_is_int(e)) { set_err("input.strength[%zu] must be an int", i); free(in->strength); free(in); return NULL; }
        in->strength[i] = json_int(e);
    }
    return in;
}
static void signal_free_input(void *p) { SignalInput *in = p; free(in->strength); free(in); }

/* Counts decay pairs entirely within arr[lo,hi) and sorts that range
 * ascending in place (using tmp as merge scratch), recursively. */
static int64_t signal_count_and_sort(int64_t *arr, int64_t *tmp, int64_t lo, int64_t hi) {
    if (hi - lo <= 1) return 0;
    int64_t mid = lo + (hi - lo) / 2;
    int64_t count = signal_count_and_sort(arr, tmp, lo, mid);
    count += signal_count_and_sort(arr, tmp, mid, hi);

    /* Cross-count: both [lo,mid) and [mid,hi) are sorted ascending now.
     * As the left pointer i advances, the qualifying right-side count
     * (right[b] with 2*right[b] <= left[i]) is monotone non-decreasing,
     * so j only ever moves forward - O(hi-lo) total for this level. */
    int64_t j = mid;
    for (int64_t i = lo; i < mid; i++) {
        while (j < hi && 2 * arr[j] <= arr[i]) j++;
        count += j - mid;
    }

    /* Ordinary merge (this is where '>' - not '>=2x' - governs order). */
    int64_t i = lo, k = lo;
    j = mid;
    while (i < mid && j < hi) {
        if (arr[i] <= arr[j]) tmp[k++] = arr[i++];
        else tmp[k++] = arr[j++];
    }
    while (i < mid) tmp[k++] = arr[i++];
    while (j < hi) tmp[k++] = arr[j++];
    memcpy(arr + lo, tmp + lo, (size_t)(hi - lo) * sizeof(int64_t));
    return count;
}

static int64_t signal_run(const void *vin, void **out) {
    const SignalInput *in = vin;
    int64_t t0 = now_ns();
    int64_t n = (int64_t)in->n;

    int64_t pairs = 0;
    if (n > 1) {
        int64_t *arr = xmalloc((size_t)n * sizeof(int64_t));
        memcpy(arr, in->strength, (size_t)n * sizeof(int64_t));
        int64_t *tmp = xmalloc((size_t)n * sizeof(int64_t));
        pairs = signal_count_and_sort(arr, tmp, 0, n);
        free(arr);
        free(tmp);
    }

    int64_t t1 = now_ns();
    SignalResult *r = xmalloc(sizeof(SignalResult));
    r->pairs = pairs;
    *out = r;
    return t1 - t0;
}
static void signal_emit(JsonWriter *w, const void *vr) {
    const SignalResult *r = vr;
    jw_obj_begin(w);
    jw_sep(w); jw_key(w, "pairs"); jw_int(w, r->pairs);
    jw_obj_end(w);
}
static void signal_free_result(void *vr) { free(vr); }

/* ================= p-ledger-merge ================= */
/* {"aliases":[string],"links":[[int,int]]} -> {"groups":[[string]]}.
 * Union-find over alias indices; output sort is a presentation contract,
 * not something the union-find data structure itself provides (the
 * elected root is whichever index the algorithm happens to pick). */

typedef struct { char **aliases; size_t n; int64_t *link_a, *link_b; size_t m; } LedgerInput;

static char *ledger_dupstr(const char *s) {
    size_t n = strlen(s) + 1;
    char *r = xmalloc(n);
    memcpy(r, s, n);
    return r;
}

static void *ledger_parse(const JsonValue *input) {
    const JsonValue *av = json_obj_get(input, "aliases");
    const JsonValue *lv = json_obj_get(input, "links");
    if (!json_is_array(av) || !json_is_array(lv)) { set_err("input.aliases (array) and input.links (array) required"); return NULL; }
    size_t n = json_arr_len(av);
    if (n == 0) { set_err("input.aliases must be non-empty"); return NULL; }
    char **aliases = xmalloc(n * sizeof(char *));
    for (size_t i = 0; i < n; i++) {
        const JsonValue *e = json_arr_get(av, i);
        if (!json_is_string(e)) {
            set_err("input.aliases[%zu] must be a string", i);
            for (size_t k = 0; k < i; k++) free(aliases[k]);
            free(aliases);
            return NULL;
        }
        aliases[i] = ledger_dupstr(json_str(e));
    }

    size_t m = json_arr_len(lv);
    int64_t *link_a = m > 0 ? xmalloc(m * sizeof(int64_t)) : NULL;
    int64_t *link_b = m > 0 ? xmalloc(m * sizeof(int64_t)) : NULL;
    for (size_t i = 0; i < m; i++) {
        const JsonValue *e = json_arr_get(lv, i);
        if (!json_is_array(e) || json_arr_len(e) != 2) {
            set_err("input.links[%zu] must be [a,b]", i);
            for (size_t k = 0; k < n; k++) free(aliases[k]);
            free(aliases); free(link_a); free(link_b);
            return NULL;
        }
        int64_t a = json_int(json_arr_get(e, 0));
        int64_t b = json_int(json_arr_get(e, 1));
        if (a < 0 || a >= (int64_t)n || b < 0 || b >= (int64_t)n) {
            set_err("input.links[%zu] index out of range", i);
            for (size_t k = 0; k < n; k++) free(aliases[k]);
            free(aliases); free(link_a); free(link_b);
            return NULL;
        }
        link_a[i] = a;
        link_b[i] = b;
    }

    LedgerInput *in = xmalloc(sizeof(LedgerInput));
    in->aliases = aliases;
    in->n = n;
    in->link_a = link_a;
    in->link_b = link_b;
    in->m = m;
    return in;
}
static void ledger_free_input(void *p) {
    LedgerInput *in = p;
    for (size_t i = 0; i < in->n; i++) free(in->aliases[i]);
    free(in->aliases);
    free(in->link_a);
    free(in->link_b);
    free(in);
}

/* Iterative find with full path compression (two passes: no recursion,
 * so a 50000-deep alias chain cannot blow the call stack). */
static int64_t ledger_find(int64_t *parent, int64_t x) {
    int64_t root = x;
    while (parent[root] != root) root = parent[root];
    while (parent[x] != root) {
        int64_t next = parent[x];
        parent[x] = root;
        x = next;
    }
    return root;
}
static void ledger_union(int64_t *parent, int64_t *rank_, int64_t a, int64_t b) {
    int64_t ra = ledger_find(parent, a);
    int64_t rb = ledger_find(parent, b);
    if (ra == rb) return;
    if (rank_[ra] < rank_[rb]) { int64_t t = ra; ra = rb; rb = t; }
    parent[rb] = ra;
    if (rank_[ra] == rank_[rb]) rank_[ra]++;
}

static int cmp_cstr(const void *pa, const void *pb) {
    return strcmp(*(const char *const *)pa, *(const char *const *)pb);
}

typedef struct { char **strs; size_t len; } LedgerGroup;
static int cmp_ledger_group(const void *pa, const void *pb) {
    const LedgerGroup *a = pa, *b = pb;
    return strcmp(a->strs[0], b->strs[0]);
}

typedef struct { LedgerGroup *groups; size_t n; } LedgerResult;

static int64_t ledger_run(const void *vin, void **out) {
    const LedgerInput *in = vin;
    int64_t t0 = now_ns();
    int64_t n = (int64_t)in->n;

    int64_t *parent = xmalloc((size_t)n * sizeof(int64_t));
    int64_t *rank_ = xcalloc((size_t)n, sizeof(int64_t));
    for (int64_t i = 0; i < n; i++) parent[i] = i;
    for (size_t k = 0; k < in->m; k++) ledger_union(parent, rank_, in->link_a[k], in->link_b[k]);

    int64_t *root_of = xmalloc((size_t)n * sizeof(int64_t));
    for (int64_t i = 0; i < n; i++) root_of[i] = ledger_find(parent, i);

    /* bucket[root] = list of member indices, root ranges over [0,n). */
    I64Vec *buckets = xmalloc((size_t)n * sizeof(I64Vec));
    for (int64_t i = 0; i < n; i++) i64v_init(&buckets[i]);
    for (int64_t i = 0; i < n; i++) i64v_push(&buckets[root_of[i]], i);

    size_t group_count = 0;
    for (int64_t i = 0; i < n; i++) if (buckets[i].len > 0) group_count++;
    LedgerGroup *groups = group_count > 0 ? xmalloc(group_count * sizeof(LedgerGroup)) : NULL;
    size_t gi = 0;
    for (int64_t i = 0; i < n; i++) {
        if (buckets[i].len == 0) continue;
        size_t len = buckets[i].len;
        char **strs = xmalloc(len * sizeof(char *));
        for (size_t k = 0; k < len; k++) strs[k] = ledger_dupstr(in->aliases[buckets[i].data[k]]);
        qsort(strs, len, sizeof(char *), cmp_cstr);
        groups[gi].strs = strs;
        groups[gi].len = len;
        gi++;
    }
    for (int64_t i = 0; i < n; i++) i64v_free(&buckets[i]);
    free(buckets);
    free(root_of);
    free(parent);
    free(rank_);

    if (group_count > 1) qsort(groups, group_count, sizeof(LedgerGroup), cmp_ledger_group);

    int64_t t1 = now_ns();
    LedgerResult *r = xmalloc(sizeof(LedgerResult));
    r->groups = groups;
    r->n = group_count;
    *out = r;
    return t1 - t0;
}
static void ledger_emit(JsonWriter *w, const void *vr) {
    const LedgerResult *r = vr;
    jw_obj_begin(w);
    jw_sep(w); jw_key(w, "groups");
    jw_arr_begin(w);
    for (size_t i = 0; i < r->n; i++) {
        jw_sep(w);
        jw_arr_begin(w);
        for (size_t k = 0; k < r->groups[i].len; k++) { jw_sep(w); jw_str(w, r->groups[i].strs[k]); }
        jw_arr_end(w);
    }
    jw_arr_end(w);
    jw_obj_end(w);
}
static void ledger_free_result(void *vr) {
    LedgerResult *r = vr;
    for (size_t i = 0; i < r->n; i++) {
        for (size_t k = 0; k < r->groups[i].len; k++) free(r->groups[i].strs[k]);
        free(r->groups[i].strs);
    }
    free(r->groups);
    free(r);
}

/* ================= p-kiln-schedule ================= */
/* {"jobs":[[start,end]],"cooldown":int} -> {"count":int,"chosen":[int]}.
 * Tie-break is PROCEDURAL (spec/problem-schemas.md, not true lex-min of
 * the chosen index sequence - the two differ, with a documented
 * counterexample): sort by (end, start, index) ascending, greedily take
 * whenever start >= lastEnd + cooldown, output taken indices ascending.
 * end/cooldown are up to 1e12, so end+cooldown (~2e12) needs int64_t. */

typedef struct { int64_t *start, *end; size_t n; int64_t cooldown; } KilnInput;
typedef struct { int64_t count; int64_t *chosen; size_t chosen_len; } KilnResult;

static void *kiln_parse(const JsonValue *input) {
    const JsonValue *jv = json_obj_get(input, "jobs");
    const JsonValue *cv = json_obj_get(input, "cooldown");
    if (!json_is_array(jv) || !json_is_int(cv)) { set_err("input.jobs (array) and input.cooldown (int) required"); return NULL; }
    int64_t cooldown = json_int(cv);
    if (cooldown < 0) { set_err("input.cooldown must be >= 0"); return NULL; }
    size_t n = json_arr_len(jv);
    KilnInput *in = xmalloc(sizeof(KilnInput));
    in->n = n;
    in->cooldown = cooldown;
    in->start = xmalloc(n * sizeof(int64_t));
    in->end = xmalloc(n * sizeof(int64_t));
    for (size_t i = 0; i < n; i++) {
        const JsonValue *e = json_arr_get(jv, i);
        if (!json_is_array(e) || json_arr_len(e) != 2) { set_err("input.jobs[%zu] must be [start,end]", i); free(in->start); free(in->end); free(in); return NULL; }
        in->start[i] = json_int(json_arr_get(e, 0));
        in->end[i] = json_int(json_arr_get(e, 1));
        if (in->start[i] >= in->end[i]) { set_err("input.jobs[%zu] must have start < end", i); free(in->start); free(in->end); free(in); return NULL; }
    }
    return in;
}
static void kiln_free_input(void *p) { KilnInput *in = p; free(in->start); free(in->end); free(in); }

typedef struct { const KilnInput *in; } KilnSortCtx;
static KilnSortCtx g_kiln_ctx;

static int cmp_kiln_order(const void *pa, const void *pb) {
    int64_t a = *(const int64_t *)pa, b = *(const int64_t *)pb;
    const KilnInput *in = g_kiln_ctx.in;
    if (in->end[a] != in->end[b]) return (in->end[a] > in->end[b]) - (in->end[a] < in->end[b]);
    if (in->start[a] != in->start[b]) return (in->start[a] > in->start[b]) - (in->start[a] < in->start[b]);
    return (a > b) - (a < b);
}

static int64_t kiln_run(const void *vin, void **out) {
    const KilnInput *in = vin;
    int64_t t0 = now_ns();
    int64_t n = (int64_t)in->n;

    int64_t *order = n > 0 ? xmalloc((size_t)n * sizeof(int64_t)) : NULL;
    for (int64_t i = 0; i < n; i++) order[i] = i;
    g_kiln_ctx.in = in;
    if (n > 1) qsort(order, (size_t)n, sizeof(int64_t), cmp_kiln_order);

    I64Vec chosen; i64v_init(&chosen);
    int64_t last_end = 0;
    bool have_last = false;
    for (int64_t k = 0; k < n; k++) {
        int64_t idx = order[k];
        if (!have_last || in->start[idx] >= last_end + in->cooldown) {
            i64v_push(&chosen, idx);
            last_end = in->end[idx];
            have_last = true;
        }
    }
    free(order);
    qsort(chosen.data, chosen.len, sizeof(int64_t), cmp_i64_asc);

    int64_t t1 = now_ns();
    KilnResult *r = xmalloc(sizeof(KilnResult));
    r->count = (int64_t)chosen.len;
    r->chosen = chosen.data;
    r->chosen_len = chosen.len;
    *out = r;
    return t1 - t0;
}
static void kiln_emit(JsonWriter *w, const void *vr) {
    const KilnResult *r = vr;
    jw_obj_begin(w);
    jw_sep(w); jw_key(w, "chosen");
    jw_arr_begin(w);
    for (size_t i = 0; i < r->chosen_len; i++) { jw_sep(w); jw_int(w, r->chosen[i]); }
    jw_arr_end(w);
    jw_sep(w); jw_key(w, "count"); jw_int(w, r->count);
    jw_obj_end(w);
}
static void kiln_free_result(void *vr) { KilnResult *r = vr; free(r->chosen); free(r); }

/* ================= p-warehouse-pack ================= */
/* {"items":[[weight,value,category]],"capacity":int} -> {"value":int,"chosen":[int]}.
 * Group knapsack: at most one item per category. Tie-break is index-
 * lexicographically smallest, under this repo's "longer wins on a
 * prefix tie" rule (spec/problem-schemas.md top section explicitly
 * names this problem) - so a zero-marginal-value item that still fits
 * must be greedily included, and the forward scan runs to n-1
 * unconditionally (no early stop once the target value hits 0).
 *
 * The hazard (already broken 3 languages here): a forward-greedy
 * candidacy check for item i must ask "is the target still achievable
 * using items after i, with EVERY already-committed category AND item
 * i's own category excluded" - not just one or the other. We answer
 * that literally: each candidacy check re-solves a fresh, filtered
 * group-knapsack instance (excluding used categories + the category
 * under test) via the standard category-batched "prev" DP. That is
 * O(n) instances each O(n*capacity) in the worst case, which is fine
 * at this problem's scale (n<=2000, capacity<=10000) and, crucially,
 * is straightforwardly and demonstrably correct - no bookkeeping about
 * scattered same-category items across a shared incremental table. */

typedef struct { int64_t weight, value, category; } WarehouseItem;
typedef struct { WarehouseItem *items; size_t n; int64_t capacity; } WarehouseInput;
typedef struct { int64_t value; int64_t *chosen; size_t chosen_len; } WarehouseResult;

static void *warehouse_parse(const JsonValue *input) {
    const JsonValue *items_v = json_obj_get(input, "items");
    const JsonValue *cap_v = json_obj_get(input, "capacity");
    if (!json_is_array(items_v) || !json_is_int(cap_v)) { set_err("input.items (array) and input.capacity (int) required"); return NULL; }
    int64_t capacity = json_int(cap_v);
    if (capacity < 0) { set_err("input.capacity must be >= 0"); return NULL; }
    size_t n = json_arr_len(items_v);
    if (n == 0) { set_err("input.items must be non-empty"); return NULL; }
    WarehouseItem *items = xmalloc(n * sizeof(WarehouseItem));
    for (size_t i = 0; i < n; i++) {
        const JsonValue *e = json_arr_get(items_v, i);
        if (!json_is_array(e) || json_arr_len(e) != 3) { set_err("input.items[%zu] must be [weight,value,category]", i); free(items); return NULL; }
        int64_t w = json_int(json_arr_get(e, 0));
        int64_t v = json_int(json_arr_get(e, 1));
        int64_t c = json_int(json_arr_get(e, 2));
        if (w < 1) { set_err("input.items[%zu].weight must be >= 1", i); free(items); return NULL; }
        if (v < 0) { set_err("input.items[%zu].value must be >= 0", i); free(items); return NULL; }
        if (c < 0) { set_err("input.items[%zu].category must be >= 0", i); free(items); return NULL; }
        items[i].weight = w;
        items[i].value = v;
        items[i].category = c;
    }
    WarehouseInput *in = xmalloc(sizeof(WarehouseInput));
    in->items = items;
    in->n = n;
    in->capacity = capacity;
    return in;
}
static void warehouse_free_input(void *p) { WarehouseInput *in = p; free(in->items); free(in); }

typedef struct { int64_t catIdx, weight, value; } WQItem;
static int cmp_wqitem_cat(const void *pa, const void *pb) {
    int64_t a = ((const WQItem *)pa)->catIdx, b = ((const WQItem *)pb)->catIdx;
    return (a > b) - (a < b);
}

/* Group-knapsack value (not reconstruction) over an arbitrary bag of
 * (category, weight, value) triples, respecting at most one per
 * category, capacity `cap`. Categories are batched via a sort + the
 * standard "prev snapshot per category" technique so scattered/repeated
 * categories inside `arr` can never contribute more than once. */
static int64_t warehouse_group_value(WQItem *arr, size_t m, int64_t cap) {
    if (m == 0 || cap < 0) return cap < 0 ? 0 : 0;
    qsort(arr, m, sizeof(WQItem), cmp_wqitem_cat);
    size_t stride = (size_t)cap + 1;
    int64_t *dp = xcalloc(stride, sizeof(int64_t));
    int64_t *prev = xmalloc(stride * sizeof(int64_t));
    size_t i = 0;
    while (i < m) {
        size_t j = i;
        int64_t cat = arr[i].catIdx;
        while (j < m && arr[j].catIdx == cat) j++;
        memcpy(prev, dp, stride * sizeof(int64_t));
        for (size_t k = i; k < j; k++) {
            int64_t w = arr[k].weight, v = arr[k].value;
            if (w <= cap) {
                for (int64_t c = w; c <= cap; c++) {
                    int64_t cand = prev[c - w] + v;
                    if (cand > dp[c]) dp[c] = cand;
                }
            }
        }
        i = j;
    }
    int64_t result = dp[cap];
    free(dp);
    free(prev);
    return result;
}

static int64_t warehouse_run(const void *vin, void **out) {
    const WarehouseInput *in = vin;
    int64_t t0 = now_ns();
    int64_t n = (int64_t)in->n;
    int64_t capacity = in->capacity;

    /* Compact arbitrary (possibly sparse/large) category ids to [0,k). */
    int64_t *cats_sorted = xmalloc((size_t)n * sizeof(int64_t));
    for (int64_t i = 0; i < n; i++) cats_sorted[i] = in->items[i].category;
    qsort(cats_sorted, (size_t)n, sizeof(int64_t), cmp_i64_asc);
    int64_t k = 0;
    for (int64_t i = 0; i < n; i++) {
        if (i == 0 || cats_sorted[i] != cats_sorted[k - 1]) cats_sorted[k++] = cats_sorted[i];
    }
    int64_t *catIdx = xmalloc((size_t)n * sizeof(int64_t));
    for (int64_t i = 0; i < n; i++) {
        int64_t lo = 0, hi = k - 1, found = -1;
        int64_t target = in->items[i].category;
        while (lo <= hi) {
            int64_t mid = lo + (hi - lo) / 2;
            if (cats_sorted[mid] == target) { found = mid; break; }
            else if (cats_sorted[mid] < target) lo = mid + 1;
            else hi = mid - 1;
        }
        catIdx[i] = found;
    }
    free(cats_sorted);

    /* Global optimum value V. */
    WQItem *all = xmalloc((size_t)n * sizeof(WQItem));
    for (int64_t i = 0; i < n; i++) { all[i].catIdx = catIdx[i]; all[i].weight = in->items[i].weight; all[i].value = in->items[i].value; }
    int64_t V = warehouse_group_value(all, (size_t)n, capacity);
    free(all);

    /* Forward reconstruction: for each item in original index order,
     * accept it iff doing so still leaves the exact remaining target
     * achievable using later items, with every already-committed
     * category AND this item's own category excluded from that check. */
    bool *used = xcalloc((size_t)k, sizeof(bool));
    I64Vec chosen; i64v_init(&chosen);
    int64_t rem_cap = capacity, rem_val = V;
    WQItem *buf = xmalloc((size_t)n * sizeof(WQItem));

    for (int64_t i = 0; i < n; i++) {
        int64_t ci = catIdx[i];
        if (used[ci]) continue;
        int64_t w = in->items[i].weight, v = in->items[i].value;
        if (w > rem_cap) continue;
        int64_t target = rem_val - v;
        if (target < 0) continue;
        int64_t new_cap = rem_cap - w;

        size_t m = 0;
        for (int64_t j = i + 1; j < n; j++) {
            int64_t cj = catIdx[j];
            if (cj == ci || used[cj]) continue;
            buf[m].catIdx = cj;
            buf[m].weight = in->items[j].weight;
            buf[m].value = in->items[j].value;
            m++;
        }
        int64_t achievable = warehouse_group_value(buf, m, new_cap);
        if (achievable == target) {
            i64v_push(&chosen, i);
            rem_cap = new_cap;
            rem_val = target;
            used[ci] = true;
        }
    }
    free(buf);
    free(used);
    free(catIdx);

    int64_t t1 = now_ns();
    WarehouseResult *r = xmalloc(sizeof(WarehouseResult));
    r->value = V;
    r->chosen = chosen.data;
    r->chosen_len = chosen.len;
    *out = r;
    return t1 - t0;
}
static void warehouse_emit(JsonWriter *w, const void *vr) {
    const WarehouseResult *r = vr;
    jw_obj_begin(w);
    jw_sep(w); jw_key(w, "chosen");
    jw_arr_begin(w);
    for (size_t i = 0; i < r->chosen_len; i++) { jw_sep(w); jw_int(w, r->chosen[i]); }
    jw_arr_end(w);
    jw_sep(w); jw_key(w, "value"); jw_int(w, r->value);
    jw_obj_end(w);
}
static void warehouse_free_result(void *vr) { WarehouseResult *r = vr; free(r->chosen); free(r); }

/* ================= p-transfer-fare ================= */
/* {"n":int,"edges":[[u,v,line,cost]],"transfer":int,"source":int,"target":int}
 * -> {"cost":int}. Plain dijkstra's premise (cheapest arrival at a
 * vertex determines the best future) is broken here - arriving cheaper
 * on the "wrong" line can cost more overall once the next transfer fee
 * is charged. Fix: expand the state to (vertex, line just ridden), not
 * the vertex alone. State count is O(edges), not O(vertices*lines) -
 * each directed edge only ever needs ONE state at its (destination,
 * line). The very first ride from `source` needs a fake "no line yet"
 * previous-line marker that is guaranteed to differ from every real
 * (compacted, non-negative) line index - we use -1 for that, and
 * compact real line ids to [0,L) precisely so -1 can never collide. */

typedef struct {
    int64_t n;
    int64_t *eu, *ev, *eline, *ecost;
    size_t m;
    int64_t transfer, source, target;
} FareInput;
typedef struct { int64_t cost; } FareResult;

static void *fare_parse(const JsonValue *input) {
    const JsonValue *n_v = json_obj_get(input, "n");
    const JsonValue *edges_v = json_obj_get(input, "edges");
    const JsonValue *transfer_v = json_obj_get(input, "transfer");
    const JsonValue *source_v = json_obj_get(input, "source");
    const JsonValue *target_v = json_obj_get(input, "target");
    if (!json_is_int(n_v) || !json_is_array(edges_v) || !json_is_int(transfer_v) || !json_is_int(source_v) || !json_is_int(target_v)) {
        set_err("input.n, input.edges, input.transfer, input.source, input.target required");
        return NULL;
    }
    int64_t n = json_int(n_v);
    if (n < 1) { set_err("input.n must be >= 1"); return NULL; }
    int64_t transfer = json_int(transfer_v);
    int64_t source = json_int(source_v);
    int64_t target = json_int(target_v);
    if (transfer < 0) { set_err("input.transfer must be >= 0"); return NULL; }
    if (source < 0 || source >= n || target < 0 || target >= n) { set_err("input.source/target out of range"); return NULL; }

    size_t m = json_arr_len(edges_v);
    int64_t *eu = m > 0 ? xmalloc(m * sizeof(int64_t)) : NULL;
    int64_t *ev = m > 0 ? xmalloc(m * sizeof(int64_t)) : NULL;
    int64_t *eline = m > 0 ? xmalloc(m * sizeof(int64_t)) : NULL;
    int64_t *ecost = m > 0 ? xmalloc(m * sizeof(int64_t)) : NULL;
    for (size_t i = 0; i < m; i++) {
        const JsonValue *e = json_arr_get(edges_v, i);
        if (!json_is_array(e) || json_arr_len(e) != 4) { set_err("input.edges[%zu] must be [u,v,line,cost]", i); free(eu); free(ev); free(eline); free(ecost); return NULL; }
        int64_t u = json_int(json_arr_get(e, 0));
        int64_t v = json_int(json_arr_get(e, 1));
        int64_t line = json_int(json_arr_get(e, 2));
        int64_t cost = json_int(json_arr_get(e, 3));
        if (u < 0 || u >= n || v < 0 || v >= n) { set_err("input.edges[%zu] endpoint out of range", i); free(eu); free(ev); free(eline); free(ecost); return NULL; }
        if (cost < 0) { set_err("input.edges[%zu].cost must be >= 0", i); free(eu); free(ev); free(eline); free(ecost); return NULL; }
        eu[i] = u; ev[i] = v; eline[i] = line; ecost[i] = cost;
    }

    FareInput *in = xmalloc(sizeof(FareInput));
    in->n = n; in->eu = eu; in->ev = ev; in->eline = eline; in->ecost = ecost; in->m = m;
    in->transfer = transfer; in->source = source; in->target = target;
    return in;
}
static void fare_free_input(void *p) {
    FareInput *in = p;
    free(in->eu); free(in->ev); free(in->eline); free(in->ecost);
    free(in);
}

typedef struct { int64_t dist, state; } FareHeapItem;
static void fare_heap_push(FareHeapItem *h, int64_t *size, FareHeapItem item) {
    int64_t i = (*size)++;
    h[i] = item;
    while (i > 0) {
        int64_t parent = (i - 1) / 2;
        if (h[parent].dist <= h[i].dist) break;
        FareHeapItem t = h[parent]; h[parent] = h[i]; h[i] = t;
        i = parent;
    }
}
static FareHeapItem fare_heap_pop(FareHeapItem *h, int64_t *size) {
    FareHeapItem top = h[0];
    h[0] = h[--(*size)];
    int64_t i = 0;
    for (;;) {
        int64_t l = 2 * i + 1, r = 2 * i + 2, smallest = i;
        if (l < *size && h[l].dist < h[smallest].dist) smallest = l;
        if (r < *size && h[r].dist < h[smallest].dist) smallest = r;
        if (smallest == i) break;
        FareHeapItem t = h[i]; h[i] = h[smallest]; h[smallest] = t;
        i = smallest;
    }
    return top;
}

static int cmp_i64_pair_asc(const void *pa, const void *pb) {
    const int64_t *a = pa, *b = pb;
    if (a[0] != b[0]) return (a[0] > b[0]) - (a[0] < b[0]);
    return (a[1] > b[1]) - (a[1] < b[1]);
}

static int64_t fare_run(const void *vin, void **out) {
    const FareInput *in = vin;
    int64_t t0 = now_ns();
    int64_t n = in->n;
    int64_t m = (int64_t)in->m;

    /* Compact raw line ids -> [0,L). */
    int64_t *lines_sorted = m > 0 ? xmalloc((size_t)m * sizeof(int64_t)) : NULL;
    for (int64_t i = 0; i < m; i++) lines_sorted[i] = in->eline[i];
    if (m > 0) qsort(lines_sorted, (size_t)m, sizeof(int64_t), cmp_i64_asc);
    int64_t nl = 0;
    for (int64_t i = 0; i < m; i++) if (i == 0 || lines_sorted[i] != lines_sorted[nl - 1]) lines_sorted[nl++] = lines_sorted[i];
    int64_t *lineIdx = m > 0 ? xmalloc((size_t)m * sizeof(int64_t)) : NULL;
    for (int64_t i = 0; i < m; i++) {
        int64_t lo = 0, hi = nl - 1, found = -1, tgt = in->eline[i];
        while (lo <= hi) { int64_t mid = lo + (hi - lo) / 2; if (lines_sorted[mid] == tgt) { found = mid; break; } else if (lines_sorted[mid] < tgt) lo = mid + 1; else hi = mid - 1; }
        lineIdx[i] = found;
    }
    free(lines_sorted);

    /* Directed edges (undirected input -> both directions). */
    int64_t dm = 2 * m;
    int64_t *du = dm > 0 ? xmalloc((size_t)dm * sizeof(int64_t)) : NULL;
    int64_t *dv = dm > 0 ? xmalloc((size_t)dm * sizeof(int64_t)) : NULL;
    int64_t *dl = dm > 0 ? xmalloc((size_t)dm * sizeof(int64_t)) : NULL;
    int64_t *dc = dm > 0 ? xmalloc((size_t)dm * sizeof(int64_t)) : NULL;
    for (int64_t i = 0; i < m; i++) {
        du[2 * i] = in->eu[i]; dv[2 * i] = in->ev[i]; dl[2 * i] = lineIdx[i]; dc[2 * i] = in->ecost[i];
        du[2 * i + 1] = in->ev[i]; dv[2 * i + 1] = in->eu[i]; dl[2 * i + 1] = lineIdx[i]; dc[2 * i + 1] = in->ecost[i];
    }
    free(lineIdx);

    /* CSR-style adjacency by source node u: head[u..u+1) into (dv,dl,dc)
     * via a stable order array `order`, sorted by du. */
    int64_t *head = xmalloc((size_t)(n + 1) * sizeof(int64_t));
    for (int64_t i = 0; i <= n; i++) head[i] = 0;
    for (int64_t i = 0; i < dm; i++) head[du[i] + 1]++;
    for (int64_t i = 0; i < n; i++) head[i + 1] += head[i];
    int64_t *order = dm > 0 ? xmalloc((size_t)dm * sizeof(int64_t)) : NULL;
    int64_t *cursor = xmalloc((size_t)n * sizeof(int64_t));
    memcpy(cursor, head, (size_t)n * sizeof(int64_t));
    for (int64_t i = 0; i < dm; i++) order[cursor[du[i]]++] = i;
    free(cursor);

    /* Distinct (v, lineIdx) arrival-state pairs, compacted. */
    int64_t *pairs = dm > 0 ? xmalloc((size_t)dm * 2 * sizeof(int64_t)) : NULL;
    for (int64_t i = 0; i < dm; i++) { pairs[2 * i] = dv[i]; pairs[2 * i + 1] = dl[i]; }
    if (dm > 0) qsort(pairs, (size_t)dm, 2 * sizeof(int64_t), cmp_i64_pair_asc);
    int64_t ns = 0;
    for (int64_t i = 0; i < dm; i++) {
        if (i == 0 || pairs[2 * i] != pairs[2 * (ns - 1)] || pairs[2 * i + 1] != pairs[2 * (ns - 1) + 1]) {
            pairs[2 * ns] = pairs[2 * i]; pairs[2 * ns + 1] = pairs[2 * i + 1]; ns++;
        }
    }
    /* state ns (one extra slot) = START state at `source`, line = -1. */
    int64_t total_states = ns + 1;
    int64_t START = ns;

    int64_t *st_node = xmalloc((size_t)total_states * sizeof(int64_t));
    int64_t *st_line = xmalloc((size_t)total_states * sizeof(int64_t));
    for (int64_t i = 0; i < ns; i++) { st_node[i] = pairs[2 * i]; st_line[i] = pairs[2 * i + 1]; }
    st_node[START] = in->source;
    st_line[START] = -1;

    const int64_t FARE_INF = INT64_MAX / 4;
    int64_t *dist = xmalloc((size_t)total_states * sizeof(int64_t));
    for (int64_t i = 0; i < total_states; i++) dist[i] = FARE_INF;
    dist[START] = 0;

    FareHeapItem *heap = xmalloc((size_t)(dm + 1) * sizeof(FareHeapItem));
    int64_t heap_size = 0;
    fare_heap_push(heap, &heap_size, (FareHeapItem){0, START});

    int64_t answer = -1;
    while (heap_size > 0) {
        FareHeapItem top = fare_heap_pop(heap, &heap_size);
        if (top.dist > dist[top.state]) continue;
        int64_t u = st_node[top.state];
        if (u == in->target) { answer = top.dist; break; }
        bool is_start = (top.state == START);
        for (int64_t idx = head[u]; idx < head[u + 1]; idx++) {
            int64_t e = order[idx];
            int64_t v = dv[e], line = dl[e], cost = dc[e];
            int64_t tcost = is_start ? 0 : (st_line[top.state] == line ? 0 : in->transfer);
            int64_t nd = top.dist + cost + tcost;
            /* binary search pairs for (v,line) -> state id */
            int64_t lo = 0, hi = ns - 1, found = -1;
            while (lo <= hi) {
                int64_t mid = lo + (hi - lo) / 2;
                int64_t mv = pairs[2 * mid], ml = pairs[2 * mid + 1];
                if (mv == v && ml == line) { found = mid; break; }
                else if (mv < v || (mv == v && ml < line)) lo = mid + 1;
                else hi = mid - 1;
            }
            if (found >= 0 && nd < dist[found]) {
                dist[found] = nd;
                fare_heap_push(heap, &heap_size, (FareHeapItem){nd, found});
            }
        }
    }

    free(heap);
    free(dist);
    free(st_node);
    free(st_line);
    free(pairs);
    free(order);
    free(head);
    free(du); free(dv); free(dl); free(dc);

    int64_t t1 = now_ns();
    FareResult *r = xmalloc(sizeof(FareResult));
    r->cost = answer;
    *out = r;
    return t1 - t0;
}
static void fare_emit(JsonWriter *w, const void *vr) {
    const FareResult *r = vr;
    jw_obj_begin(w);
    jw_sep(w); jw_key(w, "cost"); jw_int(w, r->cost);
    jw_obj_end(w);
}
static void fare_free_result(void *vr) { free(vr); }

/* ================= p-typeset-lines ================= */
/* {"widths":[int],"line_width":int} -> {"cost":int,"breaks":[int]}.
 * Suffix DP: best[i] = min cost typesetting words i..n-1, computed from
 * n down to 0. best[n]=0. For each i, try every feasible line [i,j):
 * cost = (j==n ? 0 : slack^3) + best[j] - the "last line free" rule
 * only resolves once you know whether j reaches n, hence the suffix
 * direction (problem.md is explicit that a forward/prefix formulation
 * cannot cleanly express this). Ties broken by preferring the SMALLEST
 * j (strict '<' update while scanning j ascending) - the standard
 * lexicographically-smallest tie-break, which coincides with this
 * repo's "longer wins on an exact prefix tie" rule here because that
 * situation can never arise for this cost function (a tying "extra"
 * split would need a zero-slack line that, by definition, could not
 * have been merged back into one line in the first place). slack can be
 * up to 1e4, so slack^3 ~1e12 - int64_t required throughout. */

typedef struct { int64_t *widths; size_t n; int64_t line_width; } TypesetInput;
typedef struct { int64_t cost; int64_t *breaks; size_t breaks_len; } TypesetResult;

static void *typeset_parse(const JsonValue *input) {
    const JsonValue *wv = json_obj_get(input, "widths");
    const JsonValue *lwv = json_obj_get(input, "line_width");
    if (!json_is_array(wv) || !json_is_int(lwv)) { set_err("input.widths (array) and input.line_width (int) required"); return NULL; }
    int64_t line_width = json_int(lwv);
    if (line_width < 1) { set_err("input.line_width must be >= 1"); return NULL; }
    size_t n = json_arr_len(wv);
    TypesetInput *in = xmalloc(sizeof(TypesetInput));
    in->n = n;
    in->line_width = line_width;
    in->widths = n > 0 ? xmalloc(n * sizeof(int64_t)) : NULL;
    for (size_t i = 0; i < n; i++) {
        const JsonValue *e = json_arr_get(wv, i);
        if (!json_is_int(e)) { set_err("input.widths[%zu] must be an int", i); free(in->widths); free(in); return NULL; }
        int64_t w = json_int(e);
        if (w < 1 || w > line_width) { set_err("input.widths[%zu] must satisfy 0 < w <= line_width", i); free(in->widths); free(in); return NULL; }
        in->widths[i] = w;
    }
    return in;
}
static void typeset_free_input(void *p) { TypesetInput *in = p; free(in->widths); free(in); }

static int64_t typeset_run(const void *vin, void **out) {
    const TypesetInput *in = vin;
    int64_t t0 = now_ns();
    int64_t n = (int64_t)in->n;

    if (n == 0) {
        int64_t t1 = now_ns();
        TypesetResult *r = xmalloc(sizeof(TypesetResult));
        r->cost = 0;
        r->breaks = NULL;
        r->breaks_len = 0;
        *out = r;
        return t1 - t0;
    }

    int64_t *prefix = xmalloc((size_t)(n + 1) * sizeof(int64_t));
    prefix[0] = 0;
    for (int64_t i = 0; i < n; i++) prefix[i + 1] = prefix[i] + in->widths[i];

    const int64_t TS_INF = INT64_MAX / 4;
    int64_t *best = xmalloc((size_t)(n + 1) * sizeof(int64_t));
    int64_t *choice = xmalloc((size_t)(n + 1) * sizeof(int64_t));
    best[n] = 0;
    choice[n] = -1;

    for (int64_t i = n - 1; i >= 0; i--) {
        best[i] = TS_INF;
        choice[i] = -1;
        for (int64_t j = i + 1; j <= n; j++) {
            int64_t width_used = (prefix[j] - prefix[i]) + (j - i - 1);
            if (width_used > in->line_width) break; /* only grows as j increases */
            int64_t slack = in->line_width - width_used;
            int64_t line_cost = (j == n) ? 0 : slack * slack * slack;
            int64_t total = line_cost + best[j];
            if (total < best[i]) {
                best[i] = total;
                choice[i] = j;
            }
        }
    }

    I64Vec breaks; i64v_init(&breaks);
    int64_t i = 0;
    while (i < n) {
        i64v_push(&breaks, i);
        i = choice[i];
    }
    int64_t total_cost = best[0];

    free(prefix);
    free(best);
    free(choice);

    int64_t t1 = now_ns();
    TypesetResult *r = xmalloc(sizeof(TypesetResult));
    r->cost = total_cost;
    r->breaks = breaks.data;
    r->breaks_len = breaks.len;
    *out = r;
    return t1 - t0;
}
static void typeset_emit(JsonWriter *w, const void *vr) {
    const TypesetResult *r = vr;
    jw_obj_begin(w);
    jw_sep(w); jw_key(w, "breaks");
    jw_arr_begin(w);
    for (size_t i = 0; i < r->breaks_len; i++) { jw_sep(w); jw_int(w, r->breaks[i]); }
    jw_arr_end(w);
    jw_sep(w); jw_key(w, "cost"); jw_int(w, r->cost);
    jw_obj_end(w);
}
static void typeset_free_result(void *vr) { TypesetResult *r = vr; free(r->breaks); free(r); }

void register_reauthored(AlgoEntry *out, size_t *count) {
    out[(*count)++] = (AlgoEntry){"p-tower-shadow", tower_parse, tower_free_input, tower_run, tower_emit, tower_free_result};
    out[(*count)++] = (AlgoEntry){"p-ribbon-cut", ribbon_parse, ribbon_free_input, ribbon_run, ribbon_emit, ribbon_free_result};
    out[(*count)++] = (AlgoEntry){"p-signal-decay", signal_parse, signal_free_input, signal_run, signal_emit, signal_free_result};
    out[(*count)++] = (AlgoEntry){"p-ledger-merge", ledger_parse, ledger_free_input, ledger_run, ledger_emit, ledger_free_result};
    out[(*count)++] = (AlgoEntry){"p-kiln-schedule", kiln_parse, kiln_free_input, kiln_run, kiln_emit, kiln_free_result};
    out[(*count)++] = (AlgoEntry){"p-warehouse-pack", warehouse_parse, warehouse_free_input, warehouse_run, warehouse_emit, warehouse_free_result};
    out[(*count)++] = (AlgoEntry){"p-transfer-fare", fare_parse, fare_free_input, fare_run, fare_emit, fare_free_result};
    out[(*count)++] = (AlgoEntry){"p-typeset-lines", typeset_parse, typeset_free_input, typeset_run, typeset_emit, typeset_free_result};
}
