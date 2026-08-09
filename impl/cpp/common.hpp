// Shared types and the timed-run harness every algorithm module plugs into.
//
// CONTRACT.md §2 draws the parsing/algorithm boundary at "raw values out of
// JSON" vs. "the data structure the algorithm actually needs" (e.g. an
// adjacency list). We honor that split structurally: each module's
// `parseXInput` pulls plain vectors/ints out of a json::Value (untimed,
// that's "JSON parsing"), and `xBody` builds whatever structure the
// algorithm needs from scratch and runs to completion (timed, that's
// "algorithm body"). `runTimed` below is the only place that owns the
// clock, so every algorithm times the same way.
#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "json.hpp"

namespace algo {

using Int = std::int64_t;

struct Edge {
    Int u;
    Int v;
    Int w;
};

// A graph exactly as JSON describes it: vertex count + edge triples. Turning
// this into an adjacency list is left to each algorithm's timed body.
struct RawGraph {
    Int n = 0;
    std::vector<Edge> edges;
};

RawGraph parseGraph(const json::Value& graphVal);
std::vector<Int> parseIntArray(const json::Value& v);
std::vector<std::string> parseStringArray(const json::Value& v);

// a*b mod m without 64-bit overflow, and modular exponentiation built on it.
Int mulmod(Int a, Int b, Int m);
Int powmod(Int base, Int exp, Int mod);

// Runs `bodyFn` (warmup + repeat) times, keeping only the last `repeat`
// timings. Each call to bodyFn starts from the untouched `parsed` value, so
// repeated runs measure the same cold-start work every time (e.g. sorting
// re-copies the input array per CONTRACT.md's "정렬 함수 호출 전체" note).
template <typename Parsed, typename Result>
json::Value runTimed(const json::Value& input, int repeat, int warmup, std::vector<Int>& ns,
                      Parsed (*parseFn)(const json::Value&), Result (*bodyFn)(const Parsed&),
                      json::Value (*serializeFn)(const Result&)) {
    const Parsed parsed = parseFn(input);
    Result result{};
    const int total = warmup + repeat;
    ns.clear();
    if (repeat > 0) ns.reserve(static_cast<std::size_t>(repeat));
    for (int iter = 0; iter < total; ++iter) {
        const auto t0 = std::chrono::steady_clock::now();
        result = bodyFn(parsed);
        const auto t1 = std::chrono::steady_clock::now();
        if (iter >= warmup) {
            ns.push_back(std::chrono::duration_cast<std::chrono::nanoseconds>(t1 - t0).count());
        }
    }
    if (total == 0) {
        // --repeat 0 --warmup 0: still produce a valid `output`, just an
        // empty `ns` array, instead of serializing a default-constructed
        // Result.
        result = bodyFn(parsed);
    }
    return serializeFn(result);
}

}  // namespace algo
