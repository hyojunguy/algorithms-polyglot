#include "common.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

char g_err[256] = {0};

void set_err(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(g_err, sizeof(g_err), fmt, ap);
    va_end(ap);
}

void *xmalloc(size_t n) {
    if (n == 0) n = 1;
    void *p = malloc(n);
    if (!p) { fprintf(stderr, "out of memory (%zu bytes)\n", n); exit(1); }
    return p;
}

void *xrealloc(void *p, size_t n) {
    if (n == 0) n = 1;
    void *r = realloc(p, n);
    if (!r) { fprintf(stderr, "out of memory (%zu bytes)\n", n); exit(1); }
    return r;
}

void *xcalloc(size_t n, size_t sz) {
    if (n == 0) n = 1;
    void *p = calloc(n, sz);
    if (!p) { fprintf(stderr, "out of memory (%zu * %zu bytes)\n", n, sz); exit(1); }
    return p;
}

int64_t now_ns(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000000000LL + (int64_t)ts.tv_nsec;
}

void i64v_init(I64Vec *v) { v->data = NULL; v->len = 0; v->cap = 0; }

void i64v_push(I64Vec *v, int64_t x) {
    if (v->len == v->cap) {
        v->cap = v->cap ? v->cap * 2 : 8;
        v->data = xrealloc(v->data, v->cap * sizeof(int64_t));
    }
    v->data[v->len++] = x;
}

void i64v_free(I64Vec *v) { free(v->data); v->data = NULL; v->len = v->cap = 0; }

int cmp_i64_asc(const void *a, const void *b) {
    int64_t x = *(const int64_t *)a, y = *(const int64_t *)b;
    return (x > y) - (x < y);
}

bool edgelist_parse(const JsonValue *graph_json, EdgeList *out) {
    memset(out, 0, sizeof(*out));
    if (!json_is_object(graph_json)) { set_err("graph must be an object"); return false; }
    const JsonValue *n_v = json_obj_get(graph_json, "n");
    const JsonValue *edges_v = json_obj_get(graph_json, "edges");
    if (!json_is_int(n_v)) { set_err("graph.n must be an integer"); return false; }
    if (!json_is_array(edges_v)) { set_err("graph.edges must be an array"); return false; }
    out->n = json_int(n_v);
    if (out->n < 0) { set_err("graph.n must be non-negative"); return false; }
    out->m = (int64_t)json_arr_len(edges_v);
    out->eu = xmalloc((size_t)out->m * sizeof(int64_t));
    out->ev = xmalloc((size_t)out->m * sizeof(int64_t));
    out->ew = xmalloc((size_t)out->m * sizeof(int64_t));
    for (int64_t i = 0; i < out->m; i++) {
        const JsonValue *e = json_arr_get(edges_v, (size_t)i);
        if (!json_is_array(e) || json_arr_len(e) != 3) {
            set_err("graph.edges[%lld] must be a [u,v,w] triple", (long long)i);
            return false;
        }
        int64_t u = json_int(json_arr_get(e, 0));
        int64_t v = json_int(json_arr_get(e, 1));
        int64_t w = json_int(json_arr_get(e, 2));
        if (u < 0 || u >= out->n || v < 0 || v >= out->n) {
            set_err("graph.edges[%lld] endpoint out of range", (long long)i);
            return false;
        }
        out->eu[i] = u;
        out->ev[i] = v;
        out->ew[i] = w;
    }
    return true;
}

void edgelist_free(EdgeList *el) {
    free(el->eu);
    free(el->ev);
    free(el->ew);
    el->eu = el->ev = el->ew = NULL;
}

typedef struct { int64_t to, wt; } Arc;

static int cmp_arc_to_asc(const void *a, const void *b) {
    const Arc *x = a, *y = b;
    return (x->to > y->to) - (x->to < y->to);
}

CSR csr_build(const EdgeList *el, bool directed) {
    CSR g;
    g.n = el->n;
    g.head = xcalloc((size_t)(el->n + 1), sizeof(int64_t));
    int64_t total = directed ? el->m : el->m * 2;
    g.total_arcs = total;
    g.to = xmalloc((size_t)total * sizeof(int64_t));
    g.wt = xmalloc((size_t)total * sizeof(int64_t));

    /* Counting-sort into CSR: first tally out-degree per vertex. */
    int64_t *deg = xcalloc((size_t)el->n, sizeof(int64_t));
    for (int64_t i = 0; i < el->m; i++) {
        deg[el->eu[i]]++;
        if (!directed) deg[el->ev[i]]++;
    }
    for (int64_t v = 0; v < el->n; v++) g.head[v + 1] = g.head[v] + deg[v];

    int64_t *cursor = xmalloc((size_t)el->n * sizeof(int64_t));
    memcpy(cursor, g.head, (size_t)el->n * sizeof(int64_t));

    Arc *tmp = total > 0 ? xmalloc((size_t)total * sizeof(Arc)) : NULL;
    for (int64_t i = 0; i < el->m; i++) {
        int64_t u = el->eu[i], v = el->ev[i], w = el->ew[i];
        tmp[cursor[u]].to = v;
        tmp[cursor[u]].wt = w;
        cursor[u]++;
        if (!directed) {
            tmp[cursor[v]].to = u;
            tmp[cursor[v]].wt = w;
            cursor[v]++;
        }
    }
    free(cursor);
    free(deg);

    for (int64_t v = 0; v < el->n; v++) {
        int64_t lo = g.head[v], hi = g.head[v + 1];
        if (hi - lo > 1) qsort(tmp + lo, (size_t)(hi - lo), sizeof(Arc), cmp_arc_to_asc);
        for (int64_t i = lo; i < hi; i++) { g.to[i] = tmp[i].to; g.wt[i] = tmp[i].wt; }
    }
    free(tmp);
    return g;
}

void csr_free(CSR *g) {
    free(g->head);
    free(g->to);
    free(g->wt);
    g->head = g->to = g->wt = NULL;
}
