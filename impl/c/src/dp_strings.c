/* edit-distance, lcs — split out of dp.c to keep both files under the
 * 500-line budget (still the same "dp" group; dp.c's register_dp() pulls
 * these in via register_dp_strings so the group has one public entry
 * point per algos.h). */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "algos.h"
#include "common.h"

typedef struct { char *s, *t; size_t sn, tn; } TwoStringInput;

static void *twostring_parse(const JsonValue *input) {
    const JsonValue *s_v = json_obj_get(input, "s");
    const JsonValue *t_v = json_obj_get(input, "t");
    if (!json_is_string(s_v) || !json_is_string(t_v)) { set_err("input.s and input.t must be strings"); return NULL; }
    TwoStringInput *in = xmalloc(sizeof(TwoStringInput));
    in->sn = strlen(json_str(s_v));
    in->s = xmalloc(in->sn + 1); memcpy(in->s, json_str(s_v), in->sn + 1);
    in->tn = strlen(json_str(t_v));
    in->t = xmalloc(in->tn + 1); memcpy(in->t, json_str(t_v), in->tn + 1);
    return in;
}
static void twostring_free_input(void *p) { TwoStringInput *in = p; free(in->s); free(in->t); free(in); }

/* ================= edit-distance ================= */

typedef struct { int64_t distance; } EditDistanceResult;

static int64_t editdistance_run(const void *vin, void **out) {
    const TwoStringInput *in = vin;
    int64_t t0 = now_ns();
    size_t n = in->sn, m = in->tn;
    int64_t *dp = xmalloc((n + 1) * (m + 1) * sizeof(int64_t));
#define ED(i, j) dp[(i) * (m + 1) + (j)]
    for (size_t i = 0; i <= n; i++) ED(i, 0) = (int64_t)i;
    for (size_t j = 0; j <= m; j++) ED(0, j) = (int64_t)j;
    for (size_t i = 1; i <= n; i++) {
        for (size_t j = 1; j <= m; j++) {
            if (in->s[i - 1] == in->t[j - 1]) {
                ED(i, j) = ED(i - 1, j - 1);
            } else {
                int64_t sub = ED(i - 1, j - 1);
                int64_t del = ED(i - 1, j);
                int64_t ins = ED(i, j - 1);
                int64_t best = sub;
                if (del < best) best = del;
                if (ins < best) best = ins;
                ED(i, j) = best + 1;
            }
        }
    }
    int64_t distance = ED(n, m);
#undef ED
    free(dp);
    int64_t t1 = now_ns();
    EditDistanceResult *r = xmalloc(sizeof(EditDistanceResult));
    r->distance = distance;
    *out = r;
    return t1 - t0;
}
static void editdistance_emit(JsonWriter *w, const void *vr) {
    const EditDistanceResult *r = vr;
    jw_obj_begin(w);
    jw_sep(w); jw_key(w, "distance"); jw_int(w, r->distance);
    jw_obj_end(w);
}
static void editdistance_free_result(void *vr) { free(vr); }

/* ================= lcs ================= */

typedef struct { char *lcs; size_t len; } LcsResult;

/* ---- lexicographic tie-break machinery -----------------------------
 * suf[i][j] and nextchar[i][j] alone are NOT enough to reconstruct the
 * lexicographically smallest LCS: when a "skip s[i]" and a "skip t[j]"
 * transition tie on the immediate next character, which one to take
 * depends on what happens *after* that shared character too - and that
 * can genuinely differ (e.g. s="aab", t="daba": skipping t[0] keeps
 * both of s's 'a's available, giving "aa"; skipping s[0] forces the
 * second character to come from s's only remaining 'b', giving the
 * lexicographically larger "ab"). A fixed match>skip_s>skip_t priority
 * gets this wrong.
 *
 * The fix: resolve each cell's transition (trans[i][j]) at fill time by
 * comparing candidates' full remaining strings via a memoized recursive
 * comparator (cell_less), then reconstruction just follows trans - no
 * more guessing. To make the comparator itself O(1) amortized per step
 * instead of re-walking skip chains, peel[i][j] caches "the cell whose
 * suffix equals this cell's suffix with its first character removed"
 * (a match transition removes one for real; a skip transition's suffix
 * is byte-identical to its target's, so its peel is inherited from
 * there - exactly a union-find-style path already resolved by the time
 * this cell is filled, since targets always have larger i or j and this
 * is filled bottom-up). */

typedef struct {
    uint64_t *keys;
    bool *occupied;
    bool *vals;
    size_t cap, count;
} LcsMemo;

static void lcsmemo_init(LcsMemo *m, size_t hint) {
    m->cap = 64;
    while (m->cap < hint) m->cap *= 2;
    m->keys = xcalloc(m->cap, sizeof(uint64_t));
    m->occupied = xcalloc(m->cap, sizeof(bool));
    m->vals = xcalloc(m->cap, sizeof(bool));
    m->count = 0;
}
static void lcsmemo_free(LcsMemo *m) { free(m->keys); free(m->occupied); free(m->vals); }

static size_t lcsmemo_slot(uint64_t key, size_t cap) {
    uint64_t h = key;
    h ^= h >> 33; h *= 0xff51afd7ed558ccdULL; h ^= h >> 33;
    h *= 0xc4ceb9fe1a85ec53ULL; h ^= h >> 33;
    return (size_t)(h & (cap - 1)); /* cap is always a power of two */
}
static void lcsmemo_insert_raw(LcsMemo *m, uint64_t key, bool val) {
    size_t idx = lcsmemo_slot(key, m->cap);
    while (m->occupied[idx]) {
        if (m->keys[idx] == key) { m->vals[idx] = val; return; }
        idx = (idx + 1) & (m->cap - 1);
    }
    m->keys[idx] = key; m->occupied[idx] = true; m->vals[idx] = val; m->count++;
}
static void lcsmemo_rehash(LcsMemo *m, size_t new_cap) {
    uint64_t *ok = m->keys; bool *oo = m->occupied, *ov = m->vals; size_t oc = m->cap;
    m->cap = new_cap;
    m->keys = xcalloc(new_cap, sizeof(uint64_t));
    m->occupied = xcalloc(new_cap, sizeof(bool));
    m->vals = xcalloc(new_cap, sizeof(bool));
    m->count = 0;
    for (size_t i = 0; i < oc; i++) if (oo[i]) lcsmemo_insert_raw(m, ok[i], ov[i]);
    free(ok); free(oo); free(ov);
}
static void lcsmemo_put(LcsMemo *m, uint64_t key, bool val) {
    if ((m->count + 1) * 10 >= m->cap * 7) lcsmemo_rehash(m, m->cap * 2);
    lcsmemo_insert_raw(m, key, val);
}
static bool lcsmemo_get(const LcsMemo *m, uint64_t key, bool *out) {
    size_t idx = lcsmemo_slot(key, m->cap);
    while (m->occupied[idx]) {
        if (m->keys[idx] == key) { *out = m->vals[idx]; return true; }
        idx = (idx + 1) & (m->cap - 1);
    }
    return false;
}

typedef struct {
    const int *nxt;
    const int64_t *peel_i, *peel_j;
    int64_t stride, total_cells;
    LcsMemo memo;
} LcsCmpCtx;

/* Is the (already-resolved) remaining LCS suffix at (i1,j1) < the one at
 * (i2,j2)? Precondition: both have equal length. Each recursive step
 * strips exactly one shared leading character (via peel), so depth is
 * bounded by that shared length - safe without an explicit stack. */
static bool lcs_cell_less(LcsCmpCtx *ctx, int64_t i1, int64_t j1, int64_t i2, int64_t j2) {
    if (i1 == i2 && j1 == j2) return false;
    int64_t id1 = i1 * ctx->stride + j1, id2 = i2 * ctx->stride + j2;
    uint64_t key = (uint64_t)id1 * (uint64_t)ctx->total_cells + (uint64_t)id2;
    bool cached;
    if (lcsmemo_get(&ctx->memo, key, &cached)) return cached;
    int c1 = ctx->nxt[id1], c2 = ctx->nxt[id2];
    bool result;
    if (c1 == -1 && c2 == -1) {
        result = false;
    } else if (c1 != c2) {
        result = c1 < c2;
    } else {
        result = lcs_cell_less(ctx, ctx->peel_i[id1], ctx->peel_j[id1], ctx->peel_i[id2], ctx->peel_j[id2]);
    }
    lcsmemo_put(&ctx->memo, key, result);
    return result;
}

static int64_t lcs_run(const void *vin, void **out) {
    const TwoStringInput *in = vin;
    int64_t t0 = now_ns();
    int64_t n = (int64_t)in->sn, m = (int64_t)in->tn;
    int64_t stride = m + 1;
    int64_t total_cells = (n + 1) * stride;
    int64_t *suf = xmalloc((size_t)total_cells * sizeof(int64_t));
    int *nextchar = xmalloc((size_t)total_cells * sizeof(int)); /* -1 sentinel: no next char */
    int8_t *trans = xmalloc((size_t)total_cells * sizeof(int8_t)); /* 0=match 1=skip_s 2=skip_t, -1=n/a */
    int64_t *peel_i = xmalloc((size_t)total_cells * sizeof(int64_t));
    int64_t *peel_j = xmalloc((size_t)total_cells * sizeof(int64_t));
#define SUF(i, j) suf[(i) * stride + (j)]
#define NXT(i, j) nextchar[(i) * stride + (j)]
#define TRN(i, j) trans[(i) * stride + (j)]
#define PKI(i, j) peel_i[(i) * stride + (j)]
#define PKJ(i, j) peel_j[(i) * stride + (j)]

    for (int64_t j = 0; j <= m; j++) { SUF(n, j) = 0; NXT(n, j) = -1; TRN(n, j) = -1; }
    for (int64_t i = 0; i <= n; i++) { SUF(i, m) = 0; NXT(i, m) = -1; TRN(i, m) = -1; }

    LcsCmpCtx ctx = { .nxt = nextchar, .peel_i = peel_i, .peel_j = peel_j, .stride = stride, .total_cells = total_cells };
    lcsmemo_init(&ctx.memo, 1024);

    for (int64_t ii = n; ii-- > 0;) {
        for (int64_t jj = m; jj-- > 0;) {
            int64_t len_match = -1, len_skip_s = SUF(ii + 1, jj), len_skip_t = SUF(ii, jj + 1);
            int char_match = -1, char_skip_s = NXT(ii + 1, jj), char_skip_t = NXT(ii, jj + 1);
            if (in->s[ii] == in->t[jj]) {
                len_match = SUF(ii + 1, jj + 1) + 1;
                char_match = (unsigned char)in->s[ii];
            }
            int64_t best_len = len_skip_s;
            if (len_skip_t > best_len) best_len = len_skip_t;
            if (len_match > best_len) best_len = len_match;

            int best_char = -1;
            if (best_len > 0) {
                if (len_match == best_len) best_char = char_match;
                if (len_skip_s == best_len && (best_char < 0 || char_skip_s < best_char)) best_char = char_skip_s;
                if (len_skip_t == best_len && (best_char < 0 || char_skip_t < best_char)) best_char = char_skip_t;
            }
            SUF(ii, jj) = best_len;
            NXT(ii, jj) = best_char;

            if (best_len == 0) { TRN(ii, jj) = -1; continue; }

            int8_t chosen = -1;
            int64_t rest_i = -1, rest_j = -1;
            if (len_match == best_len && char_match == best_char) {
                int64_t ri = ii + 1, rj = jj + 1;
                if (chosen < 0 || lcs_cell_less(&ctx, ri, rj, rest_i, rest_j)) { chosen = 0; rest_i = ri; rest_j = rj; }
            }
            if (len_skip_s == best_len && char_skip_s == best_char) {
                int64_t ri = PKI(ii + 1, jj), rj = PKJ(ii + 1, jj);
                if (chosen < 0 || lcs_cell_less(&ctx, ri, rj, rest_i, rest_j)) { chosen = 1; rest_i = ri; rest_j = rj; }
            }
            if (len_skip_t == best_len && char_skip_t == best_char) {
                int64_t ri = PKI(ii, jj + 1), rj = PKJ(ii, jj + 1);
                if (chosen < 0 || lcs_cell_less(&ctx, ri, rj, rest_i, rest_j)) { chosen = 2; rest_i = ri; rest_j = rj; }
            }
            TRN(ii, jj) = chosen;
            if (chosen == 0) { PKI(ii, jj) = ii + 1; PKJ(ii, jj) = jj + 1; }
            else if (chosen == 1) { PKI(ii, jj) = PKI(ii + 1, jj); PKJ(ii, jj) = PKJ(ii + 1, jj); }
            else { PKI(ii, jj) = PKI(ii, jj + 1); PKJ(ii, jj) = PKJ(ii, jj + 1); }
        }
    }
    lcsmemo_free(&ctx.memo);

    int64_t length = SUF(0, 0);
    char *lcs_str = xmalloc((size_t)length + 1);
    int64_t ci = 0, cj = 0, out_pos = 0, remaining = length;
    while (remaining > 0) {
        switch (TRN(ci, cj)) {
            case 0: lcs_str[out_pos++] = in->s[ci]; ci++; cj++; remaining--; break;
            case 1: ci++; break;
            default: cj++; break;
        }
    }
    lcs_str[out_pos] = '\0';

#undef SUF
#undef NXT
#undef TRN
#undef PKI
#undef PKJ
    free(suf); free(nextchar); free(trans); free(peel_i); free(peel_j);
    int64_t t1 = now_ns();
    LcsResult *r = xmalloc(sizeof(LcsResult));
    r->lcs = lcs_str;
    r->len = (size_t)length;
    *out = r;
    return t1 - t0;
}
static void lcs_emit(JsonWriter *w, const void *vr) {
    const LcsResult *r = vr;
    jw_obj_begin(w);
    jw_sep(w); jw_key(w, "lcs"); jw_str(w, r->lcs);
    jw_sep(w); jw_key(w, "length"); jw_int(w, (int64_t)r->len);
    jw_obj_end(w);
}
static void lcs_free_result(void *vr) { LcsResult *r = vr; free(r->lcs); free(r); }

void register_dp_strings(AlgoEntry *out, size_t *count) {
    out[(*count)++] = (AlgoEntry){"edit-distance", twostring_parse, twostring_free_input, editdistance_run, editdistance_emit, editdistance_free_result};
    out[(*count)++] = (AlgoEntry){"lcs", twostring_parse, twostring_free_input, lcs_run, lcs_emit, lcs_free_result};
}
