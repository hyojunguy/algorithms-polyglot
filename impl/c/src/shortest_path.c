/* dijkstra, bellman-ford, floyd-warshall — spec/SCHEMAS.md
 * "shortest-path" group. */
#include <stdlib.h>
#include <string.h>

#include "algos.h"
#include "common.h"

#define SP_INF (INT64_MAX / 4) /* clamp sentinel: leaves headroom so INF+w never overflows */

/* ================= shared: graph+source+directed input (dijkstra, bellman-ford) ================= */

typedef struct { EdgeList el; bool directed; int64_t source; } SpSourceInput;

static void *spsource_parse(const JsonValue *input) {
    const JsonValue *graph_v = json_obj_get(input, "graph");
    const JsonValue *source_v = json_obj_get(input, "source");
    const JsonValue *directed_v = json_obj_get(input, "directed");
    if (!json_is_int(source_v) || !json_is_bool(directed_v)) { set_err("input.source (int) and input.directed (bool) required"); return NULL; }
    SpSourceInput *in = xmalloc(sizeof(SpSourceInput));
    if (!edgelist_parse(graph_v, &in->el)) { free(in); return NULL; }
    in->directed = json_bool(directed_v);
    in->source = json_int(source_v);
    if (in->source < 0 || in->source >= in->el.n) { set_err("input.source out of range"); edgelist_free(&in->el); free(in); return NULL; }
    return in;
}
static void spsource_free_input(void *p) { SpSourceInput *in = p; edgelist_free(&in->el); free(in); }

/* ================= dijkstra ================= */
/* Adjacency list + binary heap, O((V+E) log V) - the contract explicitly
 * forbids the O(V^2) adjacency-matrix shortcut. */

typedef struct { int64_t *dist; size_t n; } DistResult;

static void distresult_emit(JsonWriter *w, const void *vr) {
    const DistResult *r = vr;
    jw_obj_begin(w);
    jw_sep(w); jw_key(w, "dist");
    jw_arr_begin(w);
    for (size_t i = 0; i < r->n; i++) { jw_sep(w); jw_int(w, r->dist[i]); }
    jw_arr_end(w);
    jw_obj_end(w);
}
static void distresult_free(void *vr) { DistResult *r = vr; free(r->dist); free(r); }

typedef struct { int64_t dist, vertex; } HeapItem;

static void dheap_push(HeapItem *h, int64_t *size, HeapItem item) {
    int64_t i = (*size)++;
    h[i] = item;
    while (i > 0) {
        int64_t parent = (i - 1) / 2;
        if (h[parent].dist <= h[i].dist) break;
        HeapItem t = h[parent]; h[parent] = h[i]; h[i] = t;
        i = parent;
    }
}
static HeapItem dheap_pop(HeapItem *h, int64_t *size) {
    HeapItem top = h[0];
    h[0] = h[--(*size)];
    int64_t i = 0;
    for (;;) {
        int64_t l = 2 * i + 1, r = 2 * i + 2, smallest = i;
        if (l < *size && h[l].dist < h[smallest].dist) smallest = l;
        if (r < *size && h[r].dist < h[smallest].dist) smallest = r;
        if (smallest == i) break;
        HeapItem t = h[i]; h[i] = h[smallest]; h[smallest] = t;
        i = smallest;
    }
    return top;
}

static int64_t dijkstra_run(const void *vin, void **out) {
    const SpSourceInput *in = vin;
    int64_t t0 = now_ns();
    CSR g = csr_build(&in->el, in->directed);
    int64_t n = g.n;

    int64_t *dist = xmalloc((size_t)(n > 0 ? n : 1) * sizeof(int64_t));
    for (int64_t i = 0; i < n; i++) dist[i] = -1;
    int64_t *dist_or_inf = xmalloc((size_t)(n > 0 ? n : 1) * sizeof(int64_t));
    for (int64_t i = 0; i < n; i++) dist_or_inf[i] = SP_INF;
    dist_or_inf[in->source] = 0;

    /* Every arc can push at most once (lazy deletion instead of a
     * decrease-key), so a heap sized total_arcs+1 never overflows. */
    HeapItem *heap = xmalloc((size_t)(g.total_arcs + 1) * sizeof(HeapItem));
    int64_t heap_size = 0;
    dheap_push(heap, &heap_size, (HeapItem){0, in->source});

    while (heap_size > 0) {
        HeapItem top = dheap_pop(heap, &heap_size);
        if (top.dist > dist_or_inf[top.vertex]) continue; /* stale entry */
        int64_t u = top.vertex;
        for (int64_t e = g.head[u]; e < g.head[u + 1]; e++) {
            int64_t v = g.to[e], w = g.wt[e];
            int64_t nd = dist_or_inf[u] + w;
            if (nd < dist_or_inf[v]) {
                dist_or_inf[v] = nd;
                dheap_push(heap, &heap_size, (HeapItem){nd, v});
            }
        }
    }
    free(heap);
    csr_free(&g);

    for (int64_t i = 0; i < n; i++) dist[i] = (dist_or_inf[i] >= SP_INF) ? -1 : dist_or_inf[i];
    free(dist_or_inf);

    int64_t t1 = now_ns();
    DistResult *r = xmalloc(sizeof(DistResult));
    r->dist = dist;
    r->n = (size_t)n;
    *out = r;
    return t1 - t0;
}

/* ================= bellman-ford ================= */

typedef struct { bool has_negative_cycle; int64_t *dist; size_t n; } BellmanFordResult;

static int64_t bellmanford_run(const void *vin, void **out) {
    const SpSourceInput *in = vin;
    int64_t t0 = now_ns();
    int64_t n = in->el.n;

    /* Flatten to a plain directed edge list (duplicating both directions
     * when the graph is undirected); Bellman-Ford relaxes every edge
     * every round regardless of adjacency structure. */
    int64_t m_directed = in->directed ? in->el.m : in->el.m * 2;
    int64_t *eu = xmalloc((size_t)(m_directed > 0 ? m_directed : 1) * sizeof(int64_t));
    int64_t *ev = xmalloc((size_t)(m_directed > 0 ? m_directed : 1) * sizeof(int64_t));
    int64_t *ew = xmalloc((size_t)(m_directed > 0 ? m_directed : 1) * sizeof(int64_t));
    int64_t mi = 0;
    for (int64_t i = 0; i < in->el.m; i++) {
        eu[mi] = in->el.eu[i]; ev[mi] = in->el.ev[i]; ew[mi] = in->el.ew[i]; mi++;
        if (!in->directed) { eu[mi] = in->el.ev[i]; ev[mi] = in->el.eu[i]; ew[mi] = in->el.ew[i]; mi++; }
    }

    int64_t *dist = xmalloc((size_t)(n > 0 ? n : 1) * sizeof(int64_t));
    for (int64_t i = 0; i < n; i++) dist[i] = SP_INF;
    dist[in->source] = 0;

    for (int64_t round = 0; round < n - 1; round++) {
        bool changed = false;
        for (int64_t i = 0; i < m_directed; i++) {
            if (dist[eu[i]] == SP_INF) continue;
            int64_t nd = dist[eu[i]] + ew[i];
            if (nd < dist[ev[i]]) { dist[ev[i]] = nd; changed = true; }
        }
        if (!changed) break; /* converged early */
    }

    bool has_negative_cycle = false;
    for (int64_t i = 0; i < m_directed; i++) {
        if (dist[eu[i]] == SP_INF) continue;
        if (dist[eu[i]] + ew[i] < dist[ev[i]]) { has_negative_cycle = true; break; }
    }
    free(eu); free(ev); free(ew);

    if (has_negative_cycle) { free(dist); dist = NULL; n = 0; }
    else { for (int64_t i = 0; i < n; i++) if (dist[i] >= SP_INF) dist[i] = -1; }

    int64_t t1 = now_ns();
    BellmanFordResult *r = xmalloc(sizeof(BellmanFordResult));
    r->has_negative_cycle = has_negative_cycle;
    r->dist = dist;
    r->n = (size_t)n;
    *out = r;
    return t1 - t0;
}
static void bellmanford_emit(JsonWriter *w, const void *vr) {
    const BellmanFordResult *r = vr;
    jw_obj_begin(w);
    jw_sep(w); jw_key(w, "dist");
    jw_arr_begin(w);
    for (size_t i = 0; i < r->n; i++) { jw_sep(w); jw_int(w, r->dist[i]); }
    jw_arr_end(w);
    jw_sep(w); jw_key(w, "has_negative_cycle"); jw_bool(w, r->has_negative_cycle);
    jw_obj_end(w);
}
static void bellmanford_free_result(void *vr) { BellmanFordResult *r = vr; free(r->dist); free(r); }

/* ================= floyd-warshall ================= */

typedef struct { EdgeList el; bool directed; } FwInput;

static void *fw_parse(const JsonValue *input) {
    const JsonValue *graph_v = json_obj_get(input, "graph");
    const JsonValue *directed_v = json_obj_get(input, "directed");
    if (!json_is_bool(directed_v)) { set_err("input.directed (bool) required"); return NULL; }
    FwInput *in = xmalloc(sizeof(FwInput));
    if (!edgelist_parse(graph_v, &in->el)) { free(in); return NULL; }
    in->directed = json_bool(directed_v);
    return in;
}
static void fw_free_input(void *p) { FwInput *in = p; edgelist_free(&in->el); free(in); }

typedef struct { bool has_negative_cycle; int64_t *dist; size_t n; } FwResult; /* dist flattened n*n, or n==0 */

static int64_t fw_run(const void *vin, void **out) {
    const FwInput *in = vin;
    int64_t t0 = now_ns();
    int64_t n = in->el.n;
    size_t stride = (size_t)(n > 0 ? n : 1);
    int64_t *dist = xmalloc((size_t)(n > 0 ? n : 1) * stride * sizeof(int64_t));
#define D(i, j) dist[(size_t)(i) * stride + (size_t)(j)]
    for (int64_t i = 0; i < n; i++) for (int64_t j = 0; j < n; j++) D(i, j) = (i == j) ? 0 : SP_INF;
    for (int64_t e = 0; e < in->el.m; e++) {
        int64_t u = in->el.eu[e], v = in->el.ev[e], w = in->el.ew[e];
        if (w < D(u, v)) D(u, v) = w;
        if (!in->directed && w < D(v, u)) D(v, u) = w;
    }
    for (int64_t k = 0; k < n; k++) {
        for (int64_t i = 0; i < n; i++) {
            if (D(i, k) >= SP_INF) continue;
            for (int64_t j = 0; j < n; j++) {
                if (D(k, j) >= SP_INF) continue;
                int64_t via = D(i, k) + D(k, j);
                if (via < D(i, j)) D(i, j) = via;
            }
        }
    }
    bool has_negative_cycle = false;
    for (int64_t i = 0; i < n; i++) if (D(i, i) < 0) { has_negative_cycle = true; break; }
    if (!has_negative_cycle) {
        for (int64_t i = 0; i < n; i++) for (int64_t j = 0; j < n; j++) if (D(i, j) >= SP_INF) D(i, j) = -1;
    }
#undef D
    if (has_negative_cycle) { free(dist); dist = NULL; n = 0; }

    int64_t t1 = now_ns();
    FwResult *r = xmalloc(sizeof(FwResult));
    r->has_negative_cycle = has_negative_cycle;
    r->dist = dist;
    r->n = (size_t)n;
    *out = r;
    return t1 - t0;
}
static void fw_emit(JsonWriter *w, const void *vr) {
    const FwResult *r = vr;
    jw_obj_begin(w);
    jw_sep(w); jw_key(w, "dist");
    jw_arr_begin(w);
    for (size_t i = 0; i < r->n; i++) {
        jw_sep(w);
        jw_arr_begin(w);
        for (size_t j = 0; j < r->n; j++) { jw_sep(w); jw_int(w, r->dist[i * r->n + j]); }
        jw_arr_end(w);
    }
    jw_arr_end(w);
    jw_sep(w); jw_key(w, "has_negative_cycle"); jw_bool(w, r->has_negative_cycle);
    jw_obj_end(w);
}
static void fw_free_result(void *vr) { FwResult *r = vr; free(r->dist); free(r); }

void register_shortest_path(AlgoEntry *out, size_t *count) {
    out[(*count)++] = (AlgoEntry){"dijkstra", spsource_parse, spsource_free_input, dijkstra_run, distresult_emit, distresult_free};
    out[(*count)++] = (AlgoEntry){"bellman-ford", spsource_parse, spsource_free_input, bellmanford_run, bellmanford_emit, bellmanford_free_result};
    out[(*count)++] = (AlgoEntry){"floyd-warshall", fw_parse, fw_free_input, fw_run, fw_emit, fw_free_result};
}
