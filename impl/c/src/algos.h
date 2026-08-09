/* Uniform interface every algorithm module implements, so main.c can time
 * and dispatch all 26 algorithms through one loop instead of 26 special
 * cases. See spec/CONTRACT.md #3 for what the `run` phase must and must
 * not include. */
#ifndef ALGOS_H
#define ALGOS_H

#include <stdint.h>

#include "json.h"

/* Extracts the algorithm's typed input from the parsed "input" JSON value.
 * Excluded from timing (this is deserialization, not algorithm work).
 * Returns NULL and sets g_err on schema mismatch. */
typedef void *(*ParseFn)(const JsonValue *input);
typedef void (*FreeInputFn)(void *input);

/* Builds working structures from `input` and runs the algorithm, timing
 * exactly that span with clock_gettime(CLOCK_MONOTONIC). Allocates a
 * fresh `*out_result` and returns elapsed nanoseconds. Must not mutate
 * `input` (it is reused across --repeat iterations). */
typedef int64_t (*RunFn)(const void *input, void **out_result);

/* Serializes `result` into the "output" object. Excluded from timing. */
typedef void (*EmitFn)(JsonWriter *w, const void *result);
typedef void (*FreeResultFn)(void *result);

typedef struct {
    const char *id;
    ParseFn parse;
    FreeInputFn free_input;
    RunFn run;
    EmitFn emit;
    FreeResultFn free_result;
} AlgoEntry;

/* Each group file appends its algorithms to `out` and advances `*count`.
 * Keeps main.c from needing ~130 individual extern declarations. */
void register_sorting(AlgoEntry *out, size_t *count);
void register_arithmetic(AlgoEntry *out, size_t *count);
void register_backtracking(AlgoEntry *out, size_t *count);
void register_dp(AlgoEntry *out, size_t *count);
void register_greedy(AlgoEntry *out, size_t *count);
void register_graph(AlgoEntry *out, size_t *count);
void register_shortest_path(AlgoEntry *out, size_t *count);
void register_mst(AlgoEntry *out, size_t *count);
void register_flow(AlgoEntry *out, size_t *count);
void register_reauthored(AlgoEntry *out, size_t *count);

#endif /* ALGOS_H */
