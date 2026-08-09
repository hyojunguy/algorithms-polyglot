/* n-queens, subset-sum-backtracking, text-segmentation —
 * spec/SCHEMAS.md "backtracking" group. n-queens and subset-sum use
 * explicit resumption-point stacks instead of recursive DFS (requirement:
 * avoid unbounded recursion; it also makes the schema's precise
 * tie-break falls out of the search order for free). text-segmentation is
 * bottom-up DP, no recursion at all. */
#include <stdlib.h>
#include <string.h>

#include "algos.h"
#include "common.h"

/* ================= n-queens ================= */

typedef struct { int64_t n; } NQueensInput;
typedef struct { int64_t count; int64_t *first; size_t first_len; } NQueensResult;

static void *nqueens_parse(const JsonValue *input) {
    const JsonValue *n_v = json_obj_get(input, "n");
    if (!json_is_int(n_v)) { set_err("input.n must be an integer"); return NULL; }
    int64_t n = json_int(n_v);
    if (n < 0) { set_err("input.n must be >= 0"); return NULL; }
    NQueensInput *in = xmalloc(sizeof(NQueensInput));
    in->n = n;
    return in;
}
static void nqueens_free_input(void *p) { free(p); }

static int64_t nqueens_run(const void *vin, void **out) {
    const NQueensInput *in = vin;
    int64_t n = in->n;
    int64_t t0 = now_ns();

    /* n == 0 has exactly one (vacuous, empty) placement - the standard
     * combinatorial convention (OEIS A000170: a(0) = 1) - and it is its
     * own lexicographically-first solution, represented by the empty
     * column array. */
    int64_t count = (n == 0) ? 1 : 0;
    int64_t *first = NULL;
    size_t first_len = 0;

    if (n > 0) {
        int64_t *col_at = xmalloc((size_t)n * sizeof(int64_t));
        /* size n+1: try_from[row+1] is written (as a reset-to-0 marker for
         * the next depth) even when row+1 == n, right before the loop
         * notices row == n and reports a solution. */
        int64_t *try_from = xcalloc((size_t)(n + 1), sizeof(int64_t));
        bool *col_used = xcalloc((size_t)n, sizeof(bool));
        bool *diag1 = xcalloc((size_t)(2 * n - 1), sizeof(bool)); /* row+col */
        bool *diag2 = xcalloc((size_t)(2 * n - 1), sizeof(bool)); /* row-col+n-1 */
        bool found_first = false;
        int64_t row = 0;

        while (row >= 0) {
            if (row == n) {
                count++;
                if (!found_first) {
                    first = xmalloc((size_t)n * sizeof(int64_t));
                    memcpy(first, col_at, (size_t)n * sizeof(int64_t));
                    first_len = (size_t)n;
                    found_first = true;
                }
                row--;
                int64_t c = col_at[row];
                col_used[c] = false; diag1[row + c] = false; diag2[row - c + n - 1] = false;
                try_from[row] = c + 1;
                continue;
            }
            int64_t c = try_from[row];
            bool placed = false;
            while (c < n) {
                if (!col_used[c] && !diag1[row + c] && !diag2[row - c + n - 1]) {
                    col_at[row] = c;
                    col_used[c] = true; diag1[row + c] = true; diag2[row - c + n - 1] = true;
                    try_from[row + 1] = 0;
                    row++;
                    placed = true;
                    break;
                }
                c++;
            }
            if (!placed) {
                row--;
                if (row >= 0) {
                    int64_t cc = col_at[row];
                    col_used[cc] = false; diag1[row + cc] = false; diag2[row - cc + n - 1] = false;
                    try_from[row] = cc + 1;
                }
            }
        }
        free(col_at); free(try_from); free(col_used); free(diag1); free(diag2);
    }

    int64_t t1 = now_ns();
    NQueensResult *r = xmalloc(sizeof(NQueensResult));
    r->count = count;
    r->first = first;
    r->first_len = first_len;
    *out = r;
    return t1 - t0;
}

static void nqueens_emit(JsonWriter *w, const void *vr) {
    const NQueensResult *r = vr;
    jw_obj_begin(w);
    jw_sep(w); jw_key(w, "count"); jw_int(w, r->count);
    jw_sep(w); jw_key(w, "first");
    jw_arr_begin(w);
    for (size_t i = 0; i < r->first_len; i++) { jw_sep(w); jw_int(w, r->first[i]); }
    jw_arr_end(w);
    jw_obj_end(w);
}
static void nqueens_free_result(void *vr) { NQueensResult *r = vr; free(r->first); free(r); }

/* ================= subset-sum-backtracking ================= */

typedef struct { int64_t *a; size_t n; int64_t target; } SubsetSumInput;
typedef struct { bool exists; int64_t *subset; size_t subset_len; } SubsetSumResult;

static void *subsetsum_parse(const JsonValue *input) {
    const JsonValue *a_v = json_obj_get(input, "a");
    const JsonValue *t_v = json_obj_get(input, "target");
    if (!json_is_array(a_v) || !json_is_int(t_v)) { set_err("input.a (array) and input.target (int) required"); return NULL; }
    size_t n = json_arr_len(a_v);
    SubsetSumInput *in = xmalloc(sizeof(SubsetSumInput));
    in->n = n;
    in->target = json_int(t_v);
    in->a = xmalloc(n * sizeof(int64_t));
    for (size_t i = 0; i < n; i++) {
        const JsonValue *e = json_arr_get(a_v, i);
        if (!json_is_int(e) || json_int(e) <= 0) { set_err("input.a[%zu] must be a positive integer", i); free(in->a); free(in); return NULL; }
        in->a[i] = json_int(e);
    }
    return in;
}
static void subsetsum_free_input(void *p) { SubsetSumInput *in = p; free(in->a); free(in); }

/* DFS via an explicit resumption stack: phase[i] in {0=try include,
 * 1=try exclude, 2=exhausted}. Since every a[i] > 0, trying "include"
 * before "exclude" in increasing index order always finds the subset
 * whose ascending index sequence is lexicographically smallest, the
 * moment any inclusion of index i can still be completed: any completion
 * that instead skips i must place its next chosen index at some j > i,
 * which loses to i at the first differing sequence position. */
static int64_t subsetsum_backtracking_run(const void *vin, void **out) {
    const SubsetSumInput *in = vin;
    int64_t t0 = now_ns();
    int64_t n = (int64_t)in->n;
    int64_t target = in->target;

    bool *chosen = xcalloc((size_t)n, sizeof(bool));
    int *phase = xcalloc((size_t)(n + 1), sizeof(int));
    int64_t sum = 0;
    bool success = false;
    int64_t i = 0;
    while (!success) {
        if (i < 0) break; /* exhausted the whole tree: no solution */
        if (i == n) {
            if (sum == target) { success = true; break; }
            i--;
            if (i >= 0 && chosen[i]) { sum -= in->a[i]; chosen[i] = false; }
            continue;
        }
        int ph = phase[i];
        if (ph == 0) {
            phase[i] = 1;
            if (sum + in->a[i] <= target) {
                chosen[i] = true;
                sum += in->a[i];
                phase[i + 1] = 0;
                i++;
            }
            continue;
        }
        if (ph == 1) {
            phase[i] = 2;
            phase[i + 1] = 0;
            i++;
            continue;
        }
        i--;
        if (i >= 0 && chosen[i]) { sum -= in->a[i]; chosen[i] = false; }
    }

    int64_t *subset = NULL;
    size_t subset_len = 0;
    if (success) {
        for (int64_t k = 0; k < n; k++) if (chosen[k]) subset_len++;
        if (subset_len > 0) {
            subset = xmalloc(subset_len * sizeof(int64_t));
            size_t p = 0;
            for (int64_t k = 0; k < n; k++) if (chosen[k]) subset[p++] = k;
        }
    }
    free(chosen);
    free(phase);

    int64_t t1 = now_ns();
    SubsetSumResult *r = xmalloc(sizeof(SubsetSumResult));
    r->exists = success;
    r->subset = subset;
    r->subset_len = subset_len;
    *out = r;
    return t1 - t0;
}

static void subsetsum_emit(JsonWriter *w, const void *vr) {
    const SubsetSumResult *r = vr;
    jw_obj_begin(w);
    jw_sep(w); jw_key(w, "exists"); jw_bool(w, r->exists);
    jw_sep(w); jw_key(w, "subset");
    jw_arr_begin(w);
    for (size_t i = 0; i < r->subset_len; i++) { jw_sep(w); jw_int(w, r->subset[i]); }
    jw_arr_end(w);
    jw_obj_end(w);
}
static void subsetsum_free_result(void *vr) { SubsetSumResult *r = vr; free(r->subset); free(r); }

/* ================= text-segmentation ================= */

typedef struct { char *text; size_t len; char **dict; size_t dict_len; } TextSegInput;
typedef struct { bool splittable; char **words; size_t words_len; } TextSegResult;

static void *textseg_parse(const JsonValue *input) {
    const JsonValue *text_v = json_obj_get(input, "text");
    const JsonValue *dict_v = json_obj_get(input, "dict");
    if (!json_is_string(text_v) || !json_is_array(dict_v)) { set_err("input.text (string) and input.dict (array) required"); return NULL; }
    TextSegInput *in = xmalloc(sizeof(TextSegInput));
    const char *text = json_str(text_v);
    in->len = strlen(text);
    in->text = xmalloc(in->len + 1);
    memcpy(in->text, text, in->len + 1);
    in->dict_len = json_arr_len(dict_v);
    in->dict = xmalloc(in->dict_len * sizeof(char *));
    for (size_t i = 0; i < in->dict_len; i++) {
        const JsonValue *e = json_arr_get(dict_v, i);
        if (!json_is_string(e)) {
            set_err("input.dict[%zu] must be a string", i);
            for (size_t k = 0; k < i; k++) free(in->dict[k]);
            free(in->dict); free(in->text); free(in);
            return NULL;
        }
        size_t wl = strlen(json_str(e));
        in->dict[i] = xmalloc(wl + 1);
        memcpy(in->dict[i], json_str(e), wl + 1);
    }
    return in;
}
static void textseg_free_input(void *p) {
    TextSegInput *in = p;
    for (size_t i = 0; i < in->dict_len; i++) free(in->dict[i]);
    free(in->dict);
    free(in->text);
    free(in);
}

static bool in_dict(const TextSegInput *in, const char *s, size_t len) {
    for (size_t i = 0; i < in->dict_len; i++) {
        if (strlen(in->dict[i]) == len && memcmp(in->dict[i], s, len) == 0) return true;
    }
    return false;
}

/* Bottom-up DP over suffix start positions. can[i] = can text[i..len) be
 * fully split using dict words. best_word_len[i] = length of the
 * shortest first word starting at i among all valid segmentations of the
 * suffix text[i..len) - applied recursively this is exactly the schema's
 * tie-break ("first word shortest, ties broken by the next word
 * shortest, and so on"). */
static int64_t textseg_run(const void *vin, void **out) {
    const TextSegInput *in = vin;
    int64_t t0 = now_ns();
    size_t len = in->len;
    bool *can = xmalloc((len + 1) * sizeof(bool));
    int64_t *best_word_len = xmalloc((len + 1) * sizeof(int64_t)); /* -1 = none */
    can[len] = true;
    best_word_len[len] = -1;
    for (size_t i = len; i-- > 0;) {
        can[i] = false;
        best_word_len[i] = -1;
        for (size_t wl = 1; i + wl <= len; wl++) {
            if (can[i + wl] && in_dict(in, in->text + i, wl)) {
                can[i] = true;
                if (best_word_len[i] == -1 || (int64_t)wl < best_word_len[i]) best_word_len[i] = (int64_t)wl;
            }
        }
    }
    bool splittable = can[0];
    char **words = NULL;
    size_t words_len = 0;
    if (splittable) {
        size_t cap = 8;
        words = xmalloc(cap * sizeof(char *));
        size_t pos = 0;
        while (pos < len) {
            size_t wl = (size_t)best_word_len[pos];
            if (words_len == cap) { cap *= 2; words = xrealloc(words, cap * sizeof(char *)); }
            char *word = xmalloc(wl + 1);
            memcpy(word, in->text + pos, wl);
            word[wl] = '\0';
            words[words_len++] = word;
            pos += wl;
        }
    }
    free(can);
    free(best_word_len);
    int64_t t1 = now_ns();

    TextSegResult *r = xmalloc(sizeof(TextSegResult));
    r->splittable = splittable;
    r->words = words;
    r->words_len = words_len;
    *out = r;
    return t1 - t0;
}

static void textseg_emit(JsonWriter *w, const void *vr) {
    const TextSegResult *r = vr;
    jw_obj_begin(w);
    jw_sep(w); jw_key(w, "splittable"); jw_bool(w, r->splittable);
    jw_sep(w); jw_key(w, "words");
    jw_arr_begin(w);
    for (size_t i = 0; i < r->words_len; i++) { jw_sep(w); jw_str(w, r->words[i]); }
    jw_arr_end(w);
    jw_obj_end(w);
}
static void textseg_free_result(void *vr) {
    TextSegResult *r = vr;
    for (size_t i = 0; i < r->words_len; i++) free(r->words[i]);
    free(r->words);
    free(r);
}

void register_backtracking(AlgoEntry *out, size_t *count) {
    out[(*count)++] = (AlgoEntry){"n-queens", nqueens_parse, nqueens_free_input, nqueens_run, nqueens_emit, nqueens_free_result};
    out[(*count)++] = (AlgoEntry){"subset-sum-backtracking", subsetsum_parse, subsetsum_free_input, subsetsum_backtracking_run, subsetsum_emit, subsetsum_free_result};
    out[(*count)++] = (AlgoEntry){"text-segmentation", textseg_parse, textseg_free_input, textseg_run, textseg_emit, textseg_free_result};
}
