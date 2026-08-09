// p-transfer-fare (state-expanded Dijkstra) and p-typeset-lines (line-break
// DP). See problems.cpp for the shared module conventions.
#include <algorithm>
#include <cstdint>
#include <limits>
#include <map>
#include <queue>
#include <utility>
#include <vector>

#include "common.hpp"

namespace algo {
namespace {

// ------------------------------------------------------- p-transfer-fare

struct TransferFareEdge {
    Int u;
    Int v;
    Int line;
    Int cost;
};

struct TransferFareInput {
    Int n = 0;
    std::vector<TransferFareEdge> edges;
    Int transfer = 0;
    Int source = 0;
    Int target = 0;
};

struct TransferFareResult {
    Int cost = -1;
};

TransferFareInput parseTransferFareInput(const json::Value& input) {
    TransferFareInput in;
    in.n = input.at("n").asInt();
    if (in.n < 2) throw json::SchemaError("transfer-fare requires n >= 2");
    for (const auto& entry : input.at("edges").items()) {
        const auto& quad = entry.items();
        if (quad.size() != 4) throw json::SchemaError("transfer-fare edge must be [u, v, line, cost]");
        TransferFareEdge e;
        e.u = quad[0].asInt();
        e.v = quad[1].asInt();
        e.line = quad[2].asInt();
        e.cost = quad[3].asInt();
        if (e.u < 0 || e.u >= in.n || e.v < 0 || e.v >= in.n) {
            throw json::SchemaError("transfer-fare edge endpoint out of range");
        }
        in.edges.push_back(e);
    }
    in.transfer = input.at("transfer").asInt();
    in.source = input.at("source").asInt();
    in.target = input.at("target").asInt();
    if (in.source < 0 || in.source >= in.n || in.target < 0 || in.target >= in.n) {
        throw json::SchemaError("transfer-fare source/target out of range");
    }
    return in;
}

// problem.md's fix: plain Dijkstra over vertices breaks because "cheapest
// arrival at v" doesn't determine the rest of the trip -- which LINE you
// arrived on does (a cheaper ride on a different line can cost more overall
// once the next transfer fee is added). So the vertex set is expanded to
// (vertex, last line ridden) states, restoring Dijkstra's premise that
// cheapest-so-far is always safe to finalize.
//
// State count is kept proportional to edges (not vertices*lines, which
// would blow up memory per problem.md) by registering only the
// (endpoint, line) pairs that actually appear on some edge, via a map, plus
// one extra synthetic "at source, no line ridden yet" state -- so the first
// ride is never charged a transfer fee regardless of what line values
// happen to appear in the input (problem.md's trap: borrowing a real line
// id as the sentinel makes that line free on the first ride).
TransferFareResult transferFareBody(const TransferFareInput& in) {
    std::map<std::pair<Int, Int>, int> stateIndex;  // (vertex, line) -> compact id
    const auto getState = [&](Int vertex, Int line) -> int {
        const auto key = std::make_pair(vertex, line);
        const auto it = stateIndex.find(key);
        if (it != stateIndex.end()) return it->second;
        const int id = static_cast<int>(stateIndex.size());
        stateIndex.emplace(key, id);
        return id;
    };

    struct Step {
        int targetState;
        Int line;
        Int cost;
    };
    std::vector<std::vector<Step>> adjOut(static_cast<std::size_t>(in.n));

    for (const auto& e : in.edges) {
        const int stateAtVViaLine = getState(e.v, e.line);
        const int stateAtUViaLine = getState(e.u, e.line);
        adjOut[static_cast<std::size_t>(e.u)].push_back({stateAtVViaLine, e.line, e.cost});
        adjOut[static_cast<std::size_t>(e.v)].push_back({stateAtUViaLine, e.line, e.cost});
    }

    const int numRealStates = static_cast<int>(stateIndex.size());
    const int sourceState = numRealStates;  // synthetic "no line ridden yet"
    const int totalStates = numRealStates + 1;

    std::vector<Int> stateVertex(static_cast<std::size_t>(totalStates), -1);
    std::vector<Int> stateLine(static_cast<std::size_t>(totalStates), 0);
    for (const auto& [key, id] : stateIndex) {
        stateVertex[static_cast<std::size_t>(id)] = key.first;
        stateLine[static_cast<std::size_t>(id)] = key.second;
    }
    stateVertex[static_cast<std::size_t>(sourceState)] = in.source;

    constexpr Int kInf = std::numeric_limits<Int>::max() / 4;
    std::vector<Int> dist(static_cast<std::size_t>(totalStates), kInf);
    dist[static_cast<std::size_t>(sourceState)] = 0;

    using QueueEntry = std::pair<Int, int>;  // (dist, state)
    std::priority_queue<QueueEntry, std::vector<QueueEntry>, std::greater<>> heap;
    heap.emplace(0, sourceState);

    while (!heap.empty()) {
        const auto [d, s] = heap.top();
        heap.pop();
        if (d > dist[static_cast<std::size_t>(s)]) continue;
        const Int vertex = stateVertex[static_cast<std::size_t>(s)];
        for (const Step& step : adjOut[static_cast<std::size_t>(vertex)]) {
            const bool isFirstRide = (s == sourceState);
            const Int transferFee =
                (!isFirstRide && stateLine[static_cast<std::size_t>(s)] != step.line) ? in.transfer : 0;
            const Int nd = d + step.cost + transferFee;
            if (nd < dist[static_cast<std::size_t>(step.targetState)]) {
                dist[static_cast<std::size_t>(step.targetState)] = nd;
                heap.emplace(nd, step.targetState);
            }
        }
    }

    TransferFareResult r;
    Int best = kInf;
    for (int s = 0; s < totalStates; ++s) {
        if (stateVertex[static_cast<std::size_t>(s)] == in.target) {
            best = std::min(best, dist[static_cast<std::size_t>(s)]);
        }
    }
    r.cost = (best >= kInf) ? -1 : best;
    return r;
}

json::Value serializeTransferFareResult(const TransferFareResult& r) {
    json::Value out = json::Value::object();
    out.set("cost", json::Value::integer(r.cost));
    return out;
}

// -------------------------------------------------------- p-typeset-lines

struct TypesetLinesInput {
    std::vector<Int> widths;
    Int lineWidth = 0;
};

struct TypesetLinesResult {
    Int cost = 0;
    std::vector<Int> breaks;
};

TypesetLinesInput parseTypesetLinesInput(const json::Value& input) {
    TypesetLinesInput in;
    in.widths = parseIntArray(input.at("widths"));
    in.lineWidth = input.at("line_width").asInt();
    for (const Int w : in.widths) {
        if (w <= 0 || w > in.lineWidth) throw json::SchemaError("typeset-lines word width out of range");
    }
    return in;
}

// best[i] = minimum cost to typeset words i..n-1, defined backward (best[n]
// = 0) precisely because "is this line the last one" is only knowable once
// a break decision is made -- problem.md's point that forcing the rule in
// forward-only terms is awkward. best[i] = min over j in (i,n] of
// (j == n ? 0 : slack(i,j)^3) + best[j], where slack(i,j) is for the line
// holding words i..j-1.
//
// Tie-break: scan j ascending and only replace on a STRICT improvement, so
// the first (smallest) j achieving the minimum for this i is the one that
// sticks -- problem.md's "one character" (`<` vs `<=`) that decides the
// lexicographically-smallest `breaks` across languages.
TypesetLinesResult typesetLinesBody(const TypesetLinesInput& in) {
    const std::size_t n = in.widths.size();
    TypesetLinesResult r;
    if (n == 0) return r;

    std::vector<Int> prefix(n + 1, 0);
    for (std::size_t k = 0; k < n; ++k) prefix[k + 1] = prefix[k] + in.widths[k];

    std::vector<Int> best(n + 1, 0);
    std::vector<std::size_t> nextBreak(n + 1, n);
    for (std::size_t i = n; i-- > 0;) {
        Int bestCost = std::numeric_limits<Int>::max();
        std::size_t bestJ = n;
        for (std::size_t j = i + 1; j <= n; ++j) {
            const Int wordsWidth = prefix[j] - prefix[i];
            const Int gaps = static_cast<Int>(j - i - 1);
            const Int lineWidthUsed = wordsWidth + gaps;
            if (lineWidthUsed > in.lineWidth) break;  // widths only grow as j grows
            const Int slack = in.lineWidth - lineWidthUsed;
            const Int lineCost = (j == n) ? 0 : slack * slack * slack;
            const Int total = lineCost + best[j];
            if (total < bestCost) {
                bestCost = total;
                bestJ = j;
            }
        }
        best[i] = bestCost;
        nextBreak[i] = bestJ;
    }

    r.cost = best[0];
    std::size_t cur = 0;
    while (cur < n) {
        r.breaks.push_back(static_cast<Int>(cur));
        cur = nextBreak[cur];
    }
    return r;
}

json::Value serializeTypesetLinesResult(const TypesetLinesResult& r) {
    json::Value out = json::Value::object();
    out.set("cost", json::Value::integer(r.cost));
    json::Value breaks = json::Value::array();
    for (const Int b : r.breaks) breaks.push(json::Value::integer(b));
    out.set("breaks", std::move(breaks));
    return out;
}

}  // namespace

json::Value run_transfer_fare(const json::Value& input, int repeat, int warmup, std::vector<Int>& ns) {
    return runTimed<TransferFareInput, TransferFareResult>(
        input, repeat, warmup, ns, parseTransferFareInput, transferFareBody, serializeTransferFareResult);
}

json::Value run_typeset_lines(const json::Value& input, int repeat, int warmup, std::vector<Int>& ns) {
    return runTimed<TypesetLinesInput, TypesetLinesResult>(
        input, repeat, warmup, ns, parseTypesetLinesInput, typesetLinesBody, serializeTypesetLinesResult);
}

}  // namespace algo
