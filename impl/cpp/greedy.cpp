// huffman / interval-scheduling / fractional-knapsack -- spec/SCHEMAS.md "greedy"
#include <algorithm>
#include <limits>
#include <numeric>
#include <queue>
#include <utility>
#include <vector>

#include "common.hpp"

namespace algo {
namespace {

// ---------------------------------------------------------------- huffman

struct HuffmanInput {
    std::vector<Int> symbol;
    std::vector<Int> count;
};

struct HuffmanResult {
    Int totalBits = 0;
    std::vector<std::pair<Int, Int>> lengths;  // (symbol, code length), symbol-ascending
};

HuffmanInput parseHuffmanInput(const json::Value& input) {
    HuffmanInput in;
    for (const auto& entry : input.at("freq").items()) {
        const auto& pair = entry.items();
        if (pair.size() != 2) throw json::SchemaError("huffman freq entry must be [symbol, count]");
        in.symbol.push_back(pair[0].asInt());
        const Int c = pair[1].asInt();
        if (c < 1) throw json::SchemaError("huffman count must be >= 1");
        in.count.push_back(c);
    }
    return in;
}

// A min-heap over (weight, insertion-order) node ids, merging the two
// lightest nodes at each step. depth[node] (accumulated on each merge)
// becomes each leaf's final code length once the heap drains to one node.
HuffmanResult huffmanBody(const HuffmanInput& in) {
    HuffmanResult r;
    const std::size_t n = in.symbol.size();
    if (n == 0) return r;
    if (n == 1) {
        r.lengths.emplace_back(in.symbol[0], 1);
        r.totalBits = in.count[0];
        return r;
    }

    struct HeapEntry {
        Int weight;
        std::size_t order;
        int nodeId;
    };
    struct Cmp {
        bool operator()(const HeapEntry& a, const HeapEntry& b) const {
            if (a.weight != b.weight) return a.weight > b.weight;
            return a.order > b.order;  // stable tie-break, doesn't affect length multiset
        }
    };
    std::priority_queue<HeapEntry, std::vector<HeapEntry>, Cmp> heap;

    std::vector<Int> weight(n);
    std::vector<int> left(n, -1);
    std::vector<int> right(n, -1);
    std::size_t order = 0;
    for (std::size_t i = 0; i < n; ++i) {
        weight[i] = in.count[i];
        heap.push(HeapEntry{weight[i], order++, static_cast<int>(i)});
    }

    while (heap.size() > 1) {
        const HeapEntry a = heap.top();
        heap.pop();
        const HeapEntry b = heap.top();
        heap.pop();
        const int newId = static_cast<int>(weight.size());
        weight.push_back(a.weight + b.weight);
        left.push_back(a.nodeId);
        right.push_back(b.nodeId);
        heap.push(HeapEntry{weight.back(), order++, newId});
    }

    std::vector<Int> depth(weight.size(), 0);
    std::vector<int> stack;
    stack.push_back(heap.top().nodeId);
    while (!stack.empty()) {
        const int node = stack.back();
        stack.pop_back();
        if (left[static_cast<std::size_t>(node)] == -1) continue;  // leaf
        depth[static_cast<std::size_t>(left[static_cast<std::size_t>(node)])] = depth[static_cast<std::size_t>(node)] + 1;
        depth[static_cast<std::size_t>(right[static_cast<std::size_t>(node)])] = depth[static_cast<std::size_t>(node)] + 1;
        stack.push_back(left[static_cast<std::size_t>(node)]);
        stack.push_back(right[static_cast<std::size_t>(node)]);
    }

    for (std::size_t i = 0; i < n; ++i) {
        const Int len = depth[i];
        r.lengths.emplace_back(in.symbol[i], len);
        r.totalBits += len * in.count[i];
    }
    std::sort(r.lengths.begin(), r.lengths.end());
    return r;
}

json::Value serializeHuffmanResult(const HuffmanResult& r) {
    json::Value out = json::Value::object();
    out.set("total_bits", json::Value::integer(r.totalBits));
    json::Value lengths = json::Value::array();
    for (const auto& [sym, len] : r.lengths) {
        json::Value entry = json::Value::array();
        entry.push(json::Value::integer(sym));
        entry.push(json::Value::integer(len));
        lengths.push(std::move(entry));
    }
    out.set("lengths", std::move(lengths));
    return out;
}

// --------------------------------------------------------- interval-scheduling

struct IntervalInput {
    std::vector<Int> start;
    std::vector<Int> end;
};

struct IntervalResult {
    std::vector<Int> chosen;  // original indices, ascending
};

IntervalInput parseIntervalInput(const json::Value& input) {
    IntervalInput in;
    for (const auto& entry : input.at("intervals").items()) {
        const auto& pair = entry.items();
        if (pair.size() != 2) throw json::SchemaError("interval must be [start, end]");
        const Int s = pair[0].asInt();
        const Int e = pair[1].asInt();
        if (s >= e) throw json::SchemaError("interval-scheduling requires start < end");
        in.start.push_back(s);
        in.end.push_back(e);
    }
    return in;
}

// Classic earliest-finish-time greedy. Order (end asc, start asc, original
// index asc) is exactly the tie-break SCHEMAS.md specifies, so a plain
// stable-by-construction sort of that key gives the right selection order
// with no further disambiguation needed.
IntervalResult intervalSchedulingBody(const IntervalInput& in) {
    const std::size_t n = in.start.size();
    std::vector<std::size_t> order(n);
    std::iota(order.begin(), order.end(), std::size_t{0});
    std::sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b) {
        if (in.end[a] != in.end[b]) return in.end[a] < in.end[b];
        if (in.start[a] != in.start[b]) return in.start[a] < in.start[b];
        return a < b;
    });

    IntervalResult r;
    Int lastEnd = std::numeric_limits<Int>::min();
    for (const std::size_t idx : order) {
        if (in.start[idx] >= lastEnd) {
            r.chosen.push_back(static_cast<Int>(idx));
            lastEnd = in.end[idx];
        }
    }
    std::sort(r.chosen.begin(), r.chosen.end());
    return r;
}

json::Value serializeIntervalResult(const IntervalResult& r) {
    json::Value out = json::Value::object();
    out.set("count", json::Value::integer(static_cast<Int>(r.chosen.size())));
    json::Value chosen = json::Value::array();
    for (const Int idx : r.chosen) chosen.push(json::Value::integer(idx));
    out.set("chosen", std::move(chosen));
    return out;
}

// ------------------------------------------------------- fractional-knapsack

struct FractionalKnapsackInput {
    std::vector<Int> weight;
    std::vector<Int> value;
    Int capacity = 0;
};

struct FractionalKnapsackResult {
    Int valueX1000 = 0;
};

FractionalKnapsackInput parseFractionalKnapsackInput(const json::Value& input) {
    FractionalKnapsackInput in;
    for (const auto& entry : input.at("items").items()) {
        const auto& pair = entry.items();
        if (pair.size() != 2) throw json::SchemaError("fractional-knapsack item must be [weight, value]");
        in.weight.push_back(pair[0].asInt());
        in.value.push_back(pair[1].asInt());
    }
    in.capacity = input.at("capacity").asInt();
    return in;
}

// Greedy-by-density fractional knapsack only ever splits a single item (the
// one where capacity runs out): every fully-taken item contributes an exact
// integer value*1000, and floor(sum) = (exact integer part) + floor(the one
// fractional term), so the *1000 scaling from CONTRACT.md's "no floats"
// rule is achieved with plain integer division -- no doubles anywhere,
// hence no last-bit cross-language drift.
FractionalKnapsackResult fractionalKnapsackBody(const FractionalKnapsackInput& in) {
    const std::size_t n = in.weight.size();
    std::vector<std::size_t> order(n);
    std::iota(order.begin(), order.end(), std::size_t{0});
    std::sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b) {
        // value[a]/weight[a] > value[b]/weight[b] via cross multiplication,
        // widened to avoid overflow (weights are positive per SCHEMAS.md).
        return static_cast<__int128>(in.value[a]) * in.weight[b] >
               static_cast<__int128>(in.value[b]) * in.weight[a];
    });

    Int totalX1000 = 0;
    Int remaining = in.capacity;
    for (const std::size_t idx : order) {
        if (remaining <= 0) break;
        if (in.weight[idx] <= remaining) {
            totalX1000 += in.value[idx] * 1000;
            remaining -= in.weight[idx];
        } else {
            const __int128 numerator =
                static_cast<__int128>(in.value[idx]) * 1000 * static_cast<__int128>(remaining);
            totalX1000 += static_cast<Int>(numerator / static_cast<__int128>(in.weight[idx]));
            remaining = 0;
        }
    }

    FractionalKnapsackResult r;
    r.valueX1000 = totalX1000;
    return r;
}

json::Value serializeFractionalKnapsackResult(const FractionalKnapsackResult& r) {
    json::Value out = json::Value::object();
    out.set("value_x1000", json::Value::integer(r.valueX1000));
    return out;
}

}  // namespace

json::Value run_huffman(const json::Value& input, int repeat, int warmup, std::vector<Int>& ns) {
    return runTimed<HuffmanInput, HuffmanResult>(input, repeat, warmup, ns, parseHuffmanInput,
                                                  huffmanBody, serializeHuffmanResult);
}

json::Value run_interval_scheduling(const json::Value& input, int repeat, int warmup,
                                     std::vector<Int>& ns) {
    return runTimed<IntervalInput, IntervalResult>(input, repeat, warmup, ns, parseIntervalInput,
                                                    intervalSchedulingBody, serializeIntervalResult);
}

json::Value run_fractional_knapsack(const json::Value& input, int repeat, int warmup,
                                     std::vector<Int>& ns) {
    return runTimed<FractionalKnapsackInput, FractionalKnapsackResult>(
        input, repeat, warmup, ns, parseFractionalKnapsackInput, fractionalKnapsackBody,
        serializeFractionalKnapsackResult);
}

}  // namespace algo
