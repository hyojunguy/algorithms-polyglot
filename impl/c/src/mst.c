/* kruskal, prim — spec/SCHEMAS.md "mst" group. Undirected, may be
 * disconnected: both compute the minimum spanning *forest*'s total
 * weight plus the connected-component count, and must always agree. */
#include <stdlib.h>
#include <string.h>

#include "algos.h"
#include "common.h"

typedef struct { EdgeList el; } MstInput;

static void *mst_parse(const JsonValue *input) {
    const JsonValue *graph_v = json_obj_get(input, "graph");
    MstInput *in = xmalloc(sizeof(MstInput));
    if (!edgelist_parse(graph_v, &in->el)) { free(in); return NULL; }
    return in;
}
static void mst_free_input(void *p) { MstInput *in = p; edgelist_free(&in->el); free(in); }

typedef struct { int64_t total_weight; int64_t components; } MstResult;

static void mst_emit(JsonWriter *w, const void *vr) {
    const MstResult *r = vr;
    jw_obj_begin(w);
    jw_sep(w); jw_key(w, "components"); jw_int(w, r->components);
    jw_sep(w); jw_key(w, "total_weight"); jw_int(w, r->total_weight);
    jw_obj_end(w);
}
static void mst_free_result(void *vr) { free(vr); }

/* ---- union-find, path compression + union by size ---- */
static int64_t uf_find(int64_t *parent, int64_t x) {
    while (parent[x] != x) { parent[x] = parent[parent[x]]; x = parent[x]; }
    return x;
}
static bool uf_union(int64_t *parent, int64_t *size, int64_t a, int64_t b) {
    a = uf_find(parent, a); b = uf_find(parent, b);
    if (a == b) return false;
    if (size[a] < size[b]) { int64_t t = a; a = b; b = t; }
    parent[b] = a; size[a] += size[b];
    return true;
}

/* ================= kruskal ================= */

static const EdgeList *g_kruskal_el; /* qsort has no user-data parameter in C11 */
static int cmp_kruskal_edge(const void *pa, const void *pb) {
    int64_t a = *(const int64_t *)pa, b = *(const int64_t *)pb;
    int64_t wa = g_kruskal_el->ew[a], wb = g_kruskal_el->ew[b];
    if (wa != wb) return (wa > wb) - (wa < wb);
    return (a > b) - (a < b);
}

static int64_t kruskal_run(const void *vin, void **out) {
    const MstInput *in = vin;
    int64_t t0 = now_ns();
    int64_t n = in->el.n, m = in->el.m;

    int64_t *order = m > 0 ? xmalloc((size_t)m * sizeof(int64_t)) : NULL;
    for (int64_t i = 0; i < m; i++) order[i] = i;
    g_kruskal_el = &in->el;
    if (m > 1) qsort(order, (size_t)m, sizeof(int64_t), cmp_kruskal_edge);

    int64_t *parent = xmalloc((size_t)(n > 0 ? n : 1) * sizeof(int64_t));
    int64_t *size_ = xmalloc((size_t)(n > 0 ? n : 1) * sizeof(int64_t));
    for (int64_t i = 0; i < n; i++) { parent[i] = i; size_[i] = 1; }

    int64_t total_weight = 0;
    int64_t components = n;
    for (int64_t i = 0; i < m; i++) {
        int64_t e = order[i];
        if (uf_union(parent, size_, in->el.eu[e], in->el.ev[e])) {
            total_weight += in->el.ew[e];
            components--;
        }
    }
    free(order);
    free(parent);
    free(size_);

    int64_t t1 = now_ns();
    MstResult *r = xmalloc(sizeof(MstResult));
    r->total_weight = total_weight;
    r->components = components;
    *out = r;
    return t1 - t0;
}

/* ================= prim ================= */
/* Disconnected graphs need Prim run once per component; a lazy binary
 * heap (push candidate edges, skip stale entries on pop) keyed by edge
 * weight gives O((V+E) log V) overall, matching the contract. */

typedef struct { int64_t weight, vertex; } PHeapItem;

static void pheap_push(PHeapItem *h, int64_t *size, PHeapItem item) {
    int64_t i = (*size)++;
    h[i] = item;
    while (i > 0) {
        int64_t parent = (i - 1) / 2;
        if (h[parent].weight <= h[i].weight) break;
        PHeapItem t = h[parent]; h[parent] = h[i]; h[i] = t;
        i = parent;
    }
}
static PHeapItem pheap_pop(PHeapItem *h, int64_t *size) {
    PHeapItem top = h[0];
    h[0] = h[--(*size)];
    int64_t i = 0;
    for (;;) {
        int64_t l = 2 * i + 1, r = 2 * i + 2, smallest = i;
        if (l < *size && h[l].weight < h[smallest].weight) smallest = l;
        if (r < *size && h[r].weight < h[smallest].weight) smallest = r;
        if (smallest == i) break;
        PHeapItem t = h[i]; h[i] = h[smallest]; h[smallest] = t;
        i = smallest;
    }
    return top;
}

static int64_t prim_run(const void *vin, void **out) {
    const MstInput *in = vin;
    int64_t t0 = now_ns();
    CSR g = csr_build(&in->el, false);
    int64_t n = g.n;

    bool *visited = xcalloc((size_t)(n > 0 ? n : 1), sizeof(bool));
    /* Exact upper bound on total pushes over the whole run: one per
     * component start (<= n) plus at most one per arc (each vertex is
     * popped/visited exactly once, so its outgoing arcs are scanned - and
     * potentially pushed - exactly once, ever). */
    PHeapItem *heap = xmalloc((size_t)(n + g.total_arcs + 1) * sizeof(PHeapItem));
    int64_t heap_size = 0;

    int64_t total_weight = 0;
    int64_t components = 0;
    for (int64_t start = 0; start < n; start++) {
        if (visited[start]) continue;
        components++;
        heap_size = 0;
        pheap_push(heap, &heap_size, (PHeapItem){0, start});
        while (heap_size > 0) {
            PHeapItem top = pheap_pop(heap, &heap_size);
            if (visited[top.vertex]) continue;
            visited[top.vertex] = true;
            total_weight += top.weight;
            for (int64_t e = g.head[top.vertex]; e < g.head[top.vertex + 1]; e++) {
                int64_t v = g.to[e];
                if (!visited[v]) pheap_push(heap, &heap_size, (PHeapItem){g.wt[e], v});
            }
        }
    }
    free(heap);
    free(visited);
    csr_free(&g);

    int64_t t1 = now_ns();
    MstResult *r = xmalloc(sizeof(MstResult));
    r->total_weight = total_weight;
    r->components = components;
    *out = r;
    return t1 - t0;
}

void register_mst(AlgoEntry *out, size_t *count) {
    out[(*count)++] = (AlgoEntry){"kruskal", mst_parse, mst_free_input, kruskal_run, mst_emit, mst_free_result};
    out[(*count)++] = (AlgoEntry){"prim", mst_parse, mst_free_input, prim_run, mst_emit, mst_free_result};
}
