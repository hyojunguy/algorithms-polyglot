/* bfs, dfs, topological-sort, scc-tarjan — spec/SCHEMAS.md "graph" group.
 * All four build a CSR adjacency (common.h) with neighbors sorted
 * ascending, per the contract's determinism requirement. */
#include <stdlib.h>
#include <string.h>

#include "algos.h"
#include "common.h"

/* ================= shared: graph+source+directed input (bfs, dfs) ================= */

typedef struct { EdgeList el; bool directed; int64_t source; } GraphSourceInput;

static void *graphsource_parse(const JsonValue *input) {
    const JsonValue *graph_v = json_obj_get(input, "graph");
    const JsonValue *source_v = json_obj_get(input, "source");
    const JsonValue *directed_v = json_obj_get(input, "directed");
    if (!json_is_int(source_v) || !json_is_bool(directed_v)) { set_err("input.source (int) and input.directed (bool) required"); return NULL; }
    GraphSourceInput *in = xmalloc(sizeof(GraphSourceInput));
    if (!edgelist_parse(graph_v, &in->el)) { free(in); return NULL; }
    in->directed = json_bool(directed_v);
    in->source = json_int(source_v);
    if (in->source < 0 || in->source >= in->el.n) { set_err("input.source out of range"); edgelist_free(&in->el); free(in); return NULL; }
    return in;
}
static void graphsource_free_input(void *p) { GraphSourceInput *in = p; edgelist_free(&in->el); free(in); }

typedef struct { int64_t *order; size_t order_len; int64_t *dist; size_t n; } TraversalResult;

static void traversal_emit(JsonWriter *w, const void *vr) {
    const TraversalResult *r = vr;
    jw_obj_begin(w);
    jw_sep(w); jw_key(w, "dist");
    jw_arr_begin(w);
    for (size_t i = 0; i < r->n; i++) { jw_sep(w); jw_int(w, r->dist[i]); }
    jw_arr_end(w);
    jw_sep(w); jw_key(w, "order");
    jw_arr_begin(w);
    for (size_t i = 0; i < r->order_len; i++) { jw_sep(w); jw_int(w, r->order[i]); }
    jw_arr_end(w);
    jw_obj_end(w);
}
static void traversal_free_result(void *vr) { TraversalResult *r = vr; free(r->order); free(r->dist); free(r); }

/* ================= bfs ================= */

static int64_t bfs_run(const void *vin, void **out) {
    const GraphSourceInput *in = vin;
    int64_t t0 = now_ns();
    CSR g = csr_build(&in->el, in->directed);
    int64_t n = g.n;

    int64_t *dist = xmalloc((size_t)(n > 0 ? n : 1) * sizeof(int64_t));
    for (int64_t i = 0; i < n; i++) dist[i] = -1;
    int64_t *order = xmalloc((size_t)(n > 0 ? n : 1) * sizeof(int64_t));
    size_t order_len = 0;
    int64_t *queue = xmalloc((size_t)(n > 0 ? n : 1) * sizeof(int64_t));
    size_t qhead = 0, qtail = 0;

    dist[in->source] = 0;
    queue[qtail++] = in->source;
    order[order_len++] = in->source;
    while (qhead < qtail) {
        int64_t u = queue[qhead++];
        for (int64_t e = g.head[u]; e < g.head[u + 1]; e++) {
            int64_t v = g.to[e];
            if (dist[v] == -1) {
                dist[v] = dist[u] + 1;
                queue[qtail++] = v;
                order[order_len++] = v;
            }
        }
    }
    free(queue);
    csr_free(&g);

    int64_t t1 = now_ns();
    TraversalResult *r = xmalloc(sizeof(TraversalResult));
    r->order = order; r->order_len = order_len;
    r->dist = dist; r->n = (size_t)n;
    *out = r;
    return t1 - t0;
}

/* ================= dfs ================= */
/* Explicit stack (no recursion: n scales to 500k in bench_n), pushing
 * neighbors in descending order so the ascending-order neighbor is
 * popped - and thus visited - first, matching recursive DFS's preorder.
 * dist here means "depth in the DFS tree" (the DFS-native analogue of
 * bfs's shortest-hop dist; DFS does not compute shortest paths). */

static int64_t dfs_run(const void *vin, void **out) {
    const GraphSourceInput *in = vin;
    int64_t t0 = now_ns();
    CSR g = csr_build(&in->el, in->directed);
    int64_t n = g.n;

    int64_t *dist = xmalloc((size_t)(n > 0 ? n : 1) * sizeof(int64_t));
    for (int64_t i = 0; i < n; i++) dist[i] = -1;
    bool *visited = xcalloc((size_t)(n > 0 ? n : 1), sizeof(bool));
    int64_t *order = xmalloc((size_t)(n > 0 ? n : 1) * sizeof(int64_t));
    size_t order_len = 0;

    typedef struct { int64_t node, depth; } StackFrame;
    StackFrame *stack = xmalloc((size_t)(g.total_arcs + 1) * sizeof(StackFrame));
    int64_t sp = 0;
    stack[sp++] = (StackFrame){in->source, 0};
    while (sp > 0) {
        StackFrame f = stack[--sp];
        if (visited[f.node]) continue;
        visited[f.node] = true;
        dist[f.node] = f.depth;
        order[order_len++] = f.node;
        for (int64_t e = g.head[f.node + 1] - 1; e >= g.head[f.node]; e--) {
            int64_t v = g.to[e];
            if (!visited[v]) stack[sp++] = (StackFrame){v, f.depth + 1};
        }
    }
    free(stack);
    free(visited);
    csr_free(&g);

    int64_t t1 = now_ns();
    TraversalResult *r = xmalloc(sizeof(TraversalResult));
    r->order = order; r->order_len = order_len;
    r->dist = dist; r->n = (size_t)n;
    *out = r;
    return t1 - t0;
}

/* ================= shared: graph+directed input (topological-sort, scc-tarjan) ================= */

typedef struct { EdgeList el; bool directed; } GraphOnlyInput;

static void *graphonly_parse(const JsonValue *input) {
    const JsonValue *graph_v = json_obj_get(input, "graph");
    const JsonValue *directed_v = json_obj_get(input, "directed");
    if (!json_is_bool(directed_v)) { set_err("input.directed (bool) required"); return NULL; }
    GraphOnlyInput *in = xmalloc(sizeof(GraphOnlyInput));
    if (!edgelist_parse(graph_v, &in->el)) { free(in); return NULL; }
    in->directed = json_bool(directed_v);
    return in;
}
static void graphonly_free_input(void *p) { GraphOnlyInput *in = p; edgelist_free(&in->el); free(in); }

/* ================= topological-sort ================= */
/* Kahn's algorithm with a min-heap of zero-indegree vertices (instead of
 * a FIFO queue) so ties always resolve to the smallest available vertex
 * number, giving the schema's "lexicographically smallest order". */

typedef struct { bool acyclic; int64_t *order; size_t n; } TopoResult;

static void heap_push_min(int64_t *h, int64_t *size, int64_t v) {
    int64_t i = (*size)++;
    h[i] = v;
    while (i > 0) {
        int64_t parent = (i - 1) / 2;
        if (h[parent] <= h[i]) break;
        int64_t t = h[parent]; h[parent] = h[i]; h[i] = t;
        i = parent;
    }
}
static int64_t heap_pop_min(int64_t *h, int64_t *size) {
    int64_t top = h[0];
    h[0] = h[--(*size)];
    int64_t i = 0;
    for (;;) {
        int64_t l = 2 * i + 1, r = 2 * i + 2, smallest = i;
        if (l < *size && h[l] < h[smallest]) smallest = l;
        if (r < *size && h[r] < h[smallest]) smallest = r;
        if (smallest == i) break;
        int64_t t = h[i]; h[i] = h[smallest]; h[smallest] = t;
        i = smallest;
    }
    return top;
}

static int64_t toposort_run(const void *vin, void **out) {
    const GraphOnlyInput *in = vin;
    int64_t t0 = now_ns();
    CSR g = csr_build(&in->el, in->directed);
    int64_t n = g.n;

    int64_t *indegree = xcalloc((size_t)(n > 0 ? n : 1), sizeof(int64_t));
    for (int64_t i = 0; i < g.total_arcs; i++) indegree[g.to[i]]++;

    int64_t *heap = xmalloc((size_t)(n > 0 ? n : 1) * sizeof(int64_t));
    int64_t heap_size = 0;
    for (int64_t v = 0; v < n; v++) if (indegree[v] == 0) heap_push_min(heap, &heap_size, v);

    int64_t *order = xmalloc((size_t)(n > 0 ? n : 1) * sizeof(int64_t));
    size_t order_len = 0;
    while (heap_size > 0) {
        int64_t u = heap_pop_min(heap, &heap_size);
        order[order_len++] = u;
        for (int64_t e = g.head[u]; e < g.head[u + 1]; e++) {
            int64_t v = g.to[e];
            if (--indegree[v] == 0) heap_push_min(heap, &heap_size, v);
        }
    }
    free(heap);
    free(indegree);
    csr_free(&g);

    bool acyclic = ((int64_t)order_len == n);
    if (!acyclic) { free(order); order = NULL; order_len = 0; }

    int64_t t1 = now_ns();
    TopoResult *r = xmalloc(sizeof(TopoResult));
    r->acyclic = acyclic;
    r->order = order;
    r->n = order_len;
    *out = r;
    return t1 - t0;
}
static void toposort_emit(JsonWriter *w, const void *vr) {
    const TopoResult *r = vr;
    jw_obj_begin(w);
    jw_sep(w); jw_key(w, "acyclic"); jw_bool(w, r->acyclic);
    jw_sep(w); jw_key(w, "order");
    jw_arr_begin(w);
    for (size_t i = 0; i < r->n; i++) { jw_sep(w); jw_int(w, r->order[i]); }
    jw_arr_end(w);
    jw_obj_end(w);
}
static void toposort_free_result(void *vr) { TopoResult *r = vr; free(r->order); free(r); }

/* ================= scc-tarjan ================= */
/* Iterative Tarjan: an explicit "call stack" of {vertex, next-edge-index}
 * frames simulates the recursion (n scales to 500k in bench_n, far past
 * any safe implicit stack depth for a skewed/chain-like graph). */

typedef struct { int64_t *data; size_t n_components; size_t total_ints; } SccResult; /* flattened: [len, v0..v(len-1)]* */

static const I64Vec *g_scc_comps; /* qsort has no user-data parameter in C11 */
static int cmp_scc_perm(const void *pa, const void *pb) {
    int64_t a = g_scc_comps[*(const size_t *)pa].data[0];
    int64_t b = g_scc_comps[*(const size_t *)pb].data[0];
    return (a > b) - (a < b);
}

static int64_t scc_run(const void *vin, void **out) {
    const GraphOnlyInput *in = vin;
    int64_t t0 = now_ns();
    CSR g = csr_build(&in->el, in->directed);
    int64_t n = g.n;

    int64_t *idx = xmalloc((size_t)(n > 0 ? n : 1) * sizeof(int64_t));
    int64_t *lowlink = xmalloc((size_t)(n > 0 ? n : 1) * sizeof(int64_t));
    bool *on_stack = xcalloc((size_t)(n > 0 ? n : 1), sizeof(bool));
    for (int64_t i = 0; i < n; i++) idx[i] = -1;
    int64_t *tstack = xmalloc((size_t)(n > 0 ? n : 1) * sizeof(int64_t));
    int64_t tstack_sp = 0;
    int64_t counter = 0;

    typedef struct { int64_t v, edge_ptr; } Frame;
    Frame *call_stack = xmalloc((size_t)(n > 0 ? n : 1) * sizeof(Frame));
    int64_t call_sp = 0;

    I64Vec *comps = NULL;
    size_t n_comps = 0, comps_cap = 0;

    for (int64_t s = 0; s < n; s++) {
        if (idx[s] != -1) continue;
        idx[s] = lowlink[s] = counter++;
        tstack[tstack_sp++] = s; on_stack[s] = true;
        call_stack[call_sp++] = (Frame){s, g.head[s]};

        while (call_sp > 0) {
            Frame *f = &call_stack[call_sp - 1];
            int64_t v = f->v;
            if (f->edge_ptr < g.head[v + 1]) {
                int64_t w = g.to[f->edge_ptr++];
                if (idx[w] == -1) {
                    idx[w] = lowlink[w] = counter++;
                    tstack[tstack_sp++] = w; on_stack[w] = true;
                    call_stack[call_sp++] = (Frame){w, g.head[w]};
                } else if (on_stack[w] && idx[w] < lowlink[v]) {
                    lowlink[v] = idx[w];
                }
            } else {
                call_sp--;
                if (call_sp > 0 && lowlink[v] < lowlink[call_stack[call_sp - 1].v]) {
                    lowlink[call_stack[call_sp - 1].v] = lowlink[v];
                }
                if (lowlink[v] == idx[v]) {
                    I64Vec comp; i64v_init(&comp);
                    for (;;) {
                        int64_t w = tstack[--tstack_sp];
                        on_stack[w] = false;
                        i64v_push(&comp, w);
                        if (w == v) break;
                    }
                    qsort(comp.data, comp.len, sizeof(int64_t), cmp_i64_asc);
                    if (n_comps == comps_cap) { comps_cap = comps_cap ? comps_cap * 2 : 8; comps = xrealloc(comps, comps_cap * sizeof(I64Vec)); }
                    comps[n_comps++] = comp;
                }
            }
        }
    }
    free(call_stack);
    free(tstack);
    free(on_stack);
    free(lowlink);
    free(idx);
    csr_free(&g);

    /* Sort components by first (= smallest, since each is already sorted
     * ascending) element. Sorting an index permutation with qsort keeps
     * this O(n_comps log n_comps) - up to n_comps == n singleton
     * components is realistic (an edgeless graph), so this must not be
     * the quadratic insertion sort it started as. */
    size_t *perm = n_comps > 0 ? xmalloc(n_comps * sizeof(size_t)) : NULL;
    for (size_t i = 0; i < n_comps; i++) perm[i] = i;
    if (n_comps > 1) {
        g_scc_comps = comps;
        qsort(perm, n_comps, sizeof(size_t), cmp_scc_perm);
    }

    size_t total_ints = n_comps; /* one length slot per component */
    for (size_t i = 0; i < n_comps; i++) total_ints += comps[i].len;
    int64_t *flat = total_ints > 0 ? xmalloc(total_ints * sizeof(int64_t)) : NULL;
    size_t p = 0;
    for (size_t i = 0; i < n_comps; i++) {
        I64Vec *c = &comps[perm[i]];
        flat[p++] = (int64_t)c->len;
        for (size_t k = 0; k < c->len; k++) flat[p++] = c->data[k];
    }
    for (size_t i = 0; i < n_comps; i++) i64v_free(&comps[i]);
    free(comps);
    free(perm);

    int64_t t1 = now_ns();
    SccResult *r = xmalloc(sizeof(SccResult));
    r->data = flat;
    r->n_components = n_comps;
    r->total_ints = total_ints;
    *out = r;
    return t1 - t0;
}
static void scc_emit(JsonWriter *w, const void *vr) {
    const SccResult *r = vr;
    jw_obj_begin(w);
    jw_sep(w); jw_key(w, "components");
    jw_arr_begin(w);
    size_t p = 0;
    for (size_t i = 0; i < r->n_components; i++) {
        int64_t len = r->data[p++];
        jw_sep(w);
        jw_arr_begin(w);
        for (int64_t k = 0; k < len; k++) { jw_sep(w); jw_int(w, r->data[p++]); }
        jw_arr_end(w);
    }
    jw_arr_end(w);
    jw_sep(w); jw_key(w, "count"); jw_int(w, (int64_t)r->n_components);
    jw_obj_end(w);
}
static void scc_free_result(void *vr) { SccResult *r = vr; free(r->data); free(r); }

void register_graph(AlgoEntry *out, size_t *count) {
    out[(*count)++] = (AlgoEntry){"bfs", graphsource_parse, graphsource_free_input, bfs_run, traversal_emit, traversal_free_result};
    out[(*count)++] = (AlgoEntry){"dfs", graphsource_parse, graphsource_free_input, dfs_run, traversal_emit, traversal_free_result};
    out[(*count)++] = (AlgoEntry){"topological-sort", graphonly_parse, graphonly_free_input, toposort_run, toposort_emit, toposort_free_result};
    out[(*count)++] = (AlgoEntry){"scc-tarjan", graphonly_parse, graphonly_free_input, scc_run, scc_emit, scc_free_result};
}
