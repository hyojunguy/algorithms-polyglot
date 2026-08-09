/* edmonds-karp — spec/SCHEMAS.md "flow" group. */
#include <stdlib.h>
#include <string.h>

#include "algos.h"
#include "common.h"

typedef struct { EdgeList el; int64_t source, sink; } FlowInput;

static void *flow_parse(const JsonValue *input) {
    const JsonValue *graph_v = json_obj_get(input, "graph");
    const JsonValue *source_v = json_obj_get(input, "source");
    const JsonValue *sink_v = json_obj_get(input, "sink");
    if (!json_is_int(source_v) || !json_is_int(sink_v)) { set_err("input.source and input.sink must be integers"); return NULL; }
    FlowInput *in = xmalloc(sizeof(FlowInput));
    if (!edgelist_parse(graph_v, &in->el)) { free(in); return NULL; }
    in->source = json_int(source_v);
    in->sink = json_int(sink_v);
    if (in->source < 0 || in->source >= in->el.n || in->sink < 0 || in->sink >= in->el.n) {
        set_err("input.source/input.sink out of range");
        edgelist_free(&in->el);
        free(in);
        return NULL;
    }
    for (int64_t i = 0; i < in->el.m; i++) {
        if (in->el.ew[i] < 0) { set_err("input.graph.edges[%lld] capacity must be >= 0", (long long)i); edgelist_free(&in->el); free(in); return NULL; }
    }
    return in;
}
static void flow_free_input(void *p) { FlowInput *in = p; edgelist_free(&in->el); free(in); }

typedef struct { int64_t max_flow; int64_t *min_cut; size_t min_cut_len; } FlowResult;

/* Residual network: arcs stored in pairs (2*i = forward, 2*i+1 = the
 * paired reverse arc with initial capacity 0), adjacency as a simple
 * per-vertex linked list of arc indices (built once, capacities mutate). */
static int64_t edmondskarp_run(const void *vin, void **out) {
    const FlowInput *in = vin;
    int64_t t0 = now_ns();
    int64_t n = in->el.n, m = in->el.m;

    int64_t total_arcs = 2 * m;
    int64_t *arc_to = total_arcs > 0 ? xmalloc((size_t)total_arcs * sizeof(int64_t)) : NULL;
    int64_t *arc_cap = total_arcs > 0 ? xmalloc((size_t)total_arcs * sizeof(int64_t)) : NULL;
    int64_t *arc_next = total_arcs > 0 ? xmalloc((size_t)total_arcs * sizeof(int64_t)) : NULL;
    int64_t *adj_head = xmalloc((size_t)(n > 0 ? n : 1) * sizeof(int64_t));
    for (int64_t i = 0; i < n; i++) adj_head[i] = -1;

    for (int64_t i = 0; i < m; i++) {
        int64_t u = in->el.eu[i], v = in->el.ev[i], cap = in->el.ew[i];
        int64_t fwd = 2 * i, bwd = 2 * i + 1;
        arc_to[fwd] = v; arc_cap[fwd] = cap; arc_next[fwd] = adj_head[u]; adj_head[u] = fwd;
        arc_to[bwd] = u; arc_cap[bwd] = 0; arc_next[bwd] = adj_head[v]; adj_head[v] = bwd;
    }

    int64_t *parent_arc = xmalloc((size_t)(n > 0 ? n : 1) * sizeof(int64_t));
    int64_t *bfs_queue = xmalloc((size_t)(n > 0 ? n : 1) * sizeof(int64_t));
    bool *seen = xmalloc((size_t)(n > 0 ? n : 1) * sizeof(bool));

    int64_t max_flow = 0;
    /* source == sink is degenerate: max flow is trivially 0, and the
     * "shortest augmenting path ends at the sink" loop below would never
     * terminate (the sink, being the source, is already marked seen
     * before each BFS even starts). Skip straight to a single
     * reachability pass for min_cut. */
    if (in->source != in->sink) {
        for (;;) {
            for (int64_t i = 0; i < n; i++) { seen[i] = false; parent_arc[i] = -1; }
            size_t qh = 0, qt = 0;
            seen[in->source] = true;
            bfs_queue[qt++] = in->source;
            while (qh < qt && !seen[in->sink]) {
                int64_t u = bfs_queue[qh++];
                for (int64_t a = adj_head[u]; a != -1; a = arc_next[a]) {
                    int64_t v = arc_to[a];
                    if (!seen[v] && arc_cap[a] > 0) {
                        seen[v] = true;
                        parent_arc[v] = a;
                        bfs_queue[qt++] = v;
                    }
                }
            }
            if (!seen[in->sink]) break; /* no augmenting path left */

            int64_t bottleneck = INT64_MAX;
            for (int64_t v = in->sink; v != in->source;) {
                int64_t a = parent_arc[v];
                if (arc_cap[a] < bottleneck) bottleneck = arc_cap[a];
                v = arc_to[a ^ 1];
            }
            for (int64_t v = in->sink; v != in->source;) {
                int64_t a = parent_arc[v];
                arc_cap[a] -= bottleneck;
                arc_cap[a ^ 1] += bottleneck;
                v = arc_to[a ^ 1];
            }
            max_flow += bottleneck;
        }
    } else {
        for (int64_t i = 0; i < n; i++) seen[i] = false;
        size_t qh = 0, qt = 0;
        seen[in->source] = true;
        bfs_queue[qt++] = in->source;
        while (qh < qt) {
            int64_t u = bfs_queue[qh++];
            for (int64_t a = adj_head[u]; a != -1; a = arc_next[a]) {
                int64_t v = arc_to[a];
                if (!seen[v] && arc_cap[a] > 0) { seen[v] = true; bfs_queue[qt++] = v; }
            }
        }
    }

    /* min_cut: vertices reachable from source in the final residual
     * graph (`seen` from the last BFS attempt already IS this, since the
     * loop only exits once the sink - and thus no further growth - is
     * unreachable). */
    I64Vec min_cut; i64v_init(&min_cut);
    for (int64_t i = 0; i < n; i++) if (seen[i]) i64v_push(&min_cut, i);

    free(seen);
    free(bfs_queue);
    free(parent_arc);
    free(adj_head);
    free(arc_to); free(arc_cap); free(arc_next);

    int64_t t1 = now_ns();
    FlowResult *r = xmalloc(sizeof(FlowResult));
    r->max_flow = max_flow;
    r->min_cut = min_cut.data;
    r->min_cut_len = min_cut.len;
    *out = r;
    return t1 - t0;
}
static void flow_emit(JsonWriter *w, const void *vr) {
    const FlowResult *r = vr;
    jw_obj_begin(w);
    jw_sep(w); jw_key(w, "max_flow"); jw_int(w, r->max_flow);
    jw_sep(w); jw_key(w, "min_cut");
    jw_arr_begin(w);
    for (size_t i = 0; i < r->min_cut_len; i++) { jw_sep(w); jw_int(w, r->min_cut[i]); }
    jw_arr_end(w);
    jw_obj_end(w);
}
static void flow_free_result(void *vr) { FlowResult *r = vr; free(r->min_cut); free(r); }

void register_flow(AlgoEntry *out, size_t *count) {
    out[(*count)++] = (AlgoEntry){"edmonds-karp", flow_parse, flow_free_input, edmondskarp_run, flow_emit, flow_free_result};
}
