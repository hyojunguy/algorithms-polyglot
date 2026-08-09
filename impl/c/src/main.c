/* CLI + dispatch + timing loop. See spec/CONTRACT.md for the shape this
 * must produce. Everything algorithm-specific lives in the group files;
 * this file only knows the AlgoEntry interface (algos.h). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "algos.h"
#include "common.h"
#include "json.h"

#define MAX_ALGOS 48

static AlgoEntry g_table[MAX_ALGOS];
static size_t g_table_count = 0;

static void build_table(void) {
    register_sorting(g_table, &g_table_count);
    register_arithmetic(g_table, &g_table_count);
    register_backtracking(g_table, &g_table_count);
    register_dp(g_table, &g_table_count);
    register_greedy(g_table, &g_table_count);
    register_graph(g_table, &g_table_count);
    register_shortest_path(g_table, &g_table_count);
    register_mst(g_table, &g_table_count);
    register_flow(g_table, &g_table_count);
    register_reauthored(g_table, &g_table_count);
}

static const AlgoEntry *find_algo(const char *id) {
    for (size_t i = 0; i < g_table_count; i++) {
        if (strcmp(g_table[i].id, id) == 0) return &g_table[i];
    }
    return NULL;
}

/* Reads the whole file (or stdin, for path "-") into a NUL-terminated
 * buffer. Returns NULL on I/O failure (caller exits 1). */
static char *read_all(const char *path, size_t *out_len) {
    FILE *f = (strcmp(path, "-") == 0) ? stdin : fopen(path, "rb");
    if (!f) return NULL;
    size_t cap = 65536, len = 0;
    char *buf = xmalloc(cap);
    for (;;) {
        if (len == cap) { cap *= 2; buf = xrealloc(buf, cap); }
        size_t got = fread(buf + len, 1, cap - len, f);
        len += got;
        if (got == 0) break;
    }
    bool err = ferror(f) != 0;
    if (f != stdin) fclose(f);
    if (err) { free(buf); return NULL; }
    buf = xrealloc(buf, len + 1);
    buf[len] = '\0';
    *out_len = len;
    return buf;
}

/* C11 has no strdup (it's POSIX); avoid pulling in feature-test macros
 * just for one helper. */
static char *dupstr(const char *s) {
    size_t n = strlen(s) + 1;
    char *r = xmalloc(n);
    memcpy(r, s, n);
    return r;
}

static void usage(void) {
    fprintf(stderr, "usage: runner --algo <id> --input <path.json> [--repeat N] [--warmup N]\n");
}

int main(int argc, char **argv) {
    build_table();

    const char *algo_id = NULL;
    const char *input_path = NULL;
    long repeat = 1;
    long warmup = 0;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--algo") == 0 && i + 1 < argc) {
            algo_id = argv[++i];
        } else if (strcmp(argv[i], "--input") == 0 && i + 1 < argc) {
            input_path = argv[++i];
        } else if (strcmp(argv[i], "--repeat") == 0 && i + 1 < argc) {
            repeat = strtol(argv[++i], NULL, 10);
        } else if (strcmp(argv[i], "--warmup") == 0 && i + 1 < argc) {
            warmup = strtol(argv[++i], NULL, 10);
        } else {
            fprintf(stderr, "unrecognized argument: %s\n", argv[i]);
            usage();
            return 2;
        }
    }

    if (!algo_id || !input_path) {
        usage();
        return 2;
    }
    if (repeat < 0 || warmup < 0) {
        fprintf(stderr, "--repeat and --warmup must be non-negative\n");
        return 2;
    }

    const AlgoEntry *entry = find_algo(algo_id);
    if (!entry) {
        fprintf(stderr, "unsupported --algo: %s\n", algo_id);
        return 2;
    }

    size_t raw_len = 0;
    char *raw = read_all(input_path, &raw_len);
    if (!raw) {
        fprintf(stderr, "failed to read input: %s\n", input_path);
        return 1;
    }

    char errbuf[256];
    JsonValue *root = json_parse(raw, raw_len, errbuf, sizeof(errbuf));
    free(raw);
    if (!root) {
        fprintf(stderr, "invalid JSON input: %s\n", errbuf);
        return 3;
    }

    const JsonValue *case_id_v = json_obj_get(root, "case_id");
    const JsonValue *algo_v = json_obj_get(root, "algo");
    const JsonValue *input_v = json_obj_get(root, "input");
    if (!json_is_string(case_id_v) || !json_is_string(algo_v) || !input_v) {
        fprintf(stderr, "input file must have string \"case_id\", string \"algo\", and \"input\"\n");
        json_free(root);
        return 3;
    }
    char *case_id = dupstr(json_str(case_id_v));
    char *algo_name = dupstr(json_str(algo_v));

    void *parsed = entry->parse(input_v);
    if (!parsed) {
        fprintf(stderr, "input does not match schema for %s: %s\n", algo_id, g_err);
        json_free(root);
        free(case_id);
        free(algo_name);
        return 3;
    }
    json_free(root); /* not needed past this point; parse() copied what it needs */

    long measured = repeat > 0 ? repeat : 0;
    long total_runs = warmup + (repeat > 0 ? repeat : 1);
    int64_t *ns_arr = measured > 0 ? xmalloc((size_t)measured * sizeof(int64_t)) : NULL;
    void *final_result = NULL;

    for (long i = 0; i < total_runs; i++) {
        void *result = NULL;
        int64_t ns = entry->run(parsed, &result);
        bool is_last = (i == total_runs - 1);
        bool is_measured = (i >= warmup) && (repeat > 0);
        if (is_measured) ns_arr[i - warmup] = ns;
        if (is_last) {
            final_result = result;
        } else {
            entry->free_result(result);
        }
    }

    entry->free_input(parsed);

    JsonWriter w;
    jw_init(&w);
    jw_obj_begin(&w);
    jw_sep(&w); jw_key(&w, "algo"); jw_str(&w, algo_name);
    jw_sep(&w); jw_key(&w, "case_id"); jw_str(&w, case_id);
    jw_sep(&w); jw_key(&w, "lang"); jw_str(&w, "c");
    jw_sep(&w); jw_key(&w, "ns");
    jw_arr_begin(&w);
    for (long i = 0; i < measured; i++) { jw_sep(&w); jw_int(&w, ns_arr[i]); }
    jw_arr_end(&w);
    jw_sep(&w); jw_key(&w, "output");
    entry->emit(&w, final_result);
    jw_obj_end(&w);

    fwrite(jw_data(&w), 1, strlen(jw_data(&w)), stdout);
    fputc('\n', stdout);

    entry->free_result(final_result);
    jw_free(&w);
    free(ns_arr);
    free(case_id);
    free(algo_name);
    return 0;
}
