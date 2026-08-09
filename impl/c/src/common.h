/* Shared plumbing for all 26 algorithm modules: allocation helpers, a
 * growable int64 vector, a CSR graph builder, the monotonic timer, and a
 * one-slot error message used to turn "input doesn't match the schema"
 * into exit code 3 (see spec/CONTRACT.md #5). */
#ifndef COMMON_H
#define COMMON_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "json.h"

/* Set by any parse step that rejects its input; main() reports it on
 * stderr and exits 3. Not thread-local: this runner is single-threaded. */
extern char g_err[256];
void set_err(const char *fmt, ...);

void *xmalloc(size_t n);
void *xrealloc(void *p, size_t n);
void *xcalloc(size_t n, size_t sz);

int64_t now_ns(void);

/* ---- growable int64 vector ---- */
typedef struct {
    int64_t *data;
    size_t len;
    size_t cap;
} I64Vec;

void i64v_init(I64Vec *v);
void i64v_push(I64Vec *v, int64_t x);
void i64v_free(I64Vec *v);

int cmp_i64_asc(const void *a, const void *b);

/* ---- raw edge list, as read straight off the wire ---- */
typedef struct {
    int64_t n;
    int64_t m;
    int64_t *eu, *ev, *ew; /* each length m */
} EdgeList;

/* Reads {"n": int, "edges": [[u,v,w], ...]} into `out`. Returns false and
 * sets g_err on shape mismatch. `out` must be zero-initialized by the
 * caller; on failure it is left in a freeable (possibly partial) state. */
bool edgelist_parse(const JsonValue *graph_json, EdgeList *out);
void edgelist_free(EdgeList *el);

/* ---- compressed sparse row adjacency, neighbors sorted ascending ---- */
typedef struct {
    int64_t n;
    int64_t *head;       /* size n+1 */
    int64_t *to;         /* size total_arcs */
    int64_t *wt;         /* size total_arcs */
    int64_t total_arcs;
} CSR;

/* Builds CSR adjacency from `el`. If `directed` is false each input edge
 * is materialized in both directions. Neighbors of every vertex are
 * sorted by target vertex ascending (spec/SCHEMAS.md requires this for
 * deterministic bfs/dfs traversal order). */
CSR csr_build(const EdgeList *el, bool directed);
void csr_free(CSR *g);

#endif /* COMMON_H */
