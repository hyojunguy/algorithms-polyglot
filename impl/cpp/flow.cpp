// edmonds-karp -- spec/SCHEMAS.md "flow"
#include <algorithm>
#include <limits>
#include <queue>
#include <vector>

#include "common.hpp"

namespace algo {
namespace {

struct FlowInput {
    RawGraph graph;
    Int source = 0;
    Int sink = 0;
};

struct FlowResult {
    Int maxFlow = 0;
    std::vector<Int> minCut;
};

FlowInput parseFlowInput(const json::Value& input) {
    FlowInput in;
    in.graph = parseGraph(input.at("graph"));
    in.source = input.at("source").asInt();
    in.sink = input.at("sink").asInt();
    if (in.source < 0 || in.source >= in.graph.n) throw json::SchemaError("source out of range");
    if (in.sink < 0 || in.sink >= in.graph.n) throw json::SchemaError("sink out of range");
    for (const auto& e : in.graph.edges) {
        if (e.w < 0) throw json::SchemaError("edmonds-karp requires non-negative capacities");
    }
    return in;
}

struct ResidualEdge {
    int to;
    Int cap;
};

// Standard edge-list-plus-adjacency-of-indices residual graph: edge i and
// its reverse live at indices 2k and 2k+1, so `^1` flips between them.
FlowResult edmondsKarpBody(const FlowInput& in) {
    const std::size_t n = static_cast<std::size_t>(in.graph.n);
    std::vector<ResidualEdge> edgeList;
    std::vector<std::vector<std::size_t>> adj(n);
    edgeList.reserve(in.graph.edges.size() * 2);

    for (const auto& e : in.graph.edges) {
        adj[static_cast<std::size_t>(e.u)].push_back(edgeList.size());
        edgeList.push_back(ResidualEdge{static_cast<int>(e.v), e.w});
        adj[static_cast<std::size_t>(e.v)].push_back(edgeList.size());
        edgeList.push_back(ResidualEdge{static_cast<int>(e.u), 0});
    }

    const int source = static_cast<int>(in.source);
    const int sink = static_cast<int>(in.sink);
    FlowResult r;

    std::vector<std::size_t> parentEdge(n);
    std::vector<char> visited(n, 0);

    while (true) {
        std::fill(visited.begin(), visited.end(), 0);
        std::queue<int> q;
        visited[static_cast<std::size_t>(source)] = 1;
        q.push(source);
        while (!q.empty() && !visited[static_cast<std::size_t>(sink)]) {
            const int u = q.front();
            q.pop();
            for (const std::size_t edgeIdx : adj[static_cast<std::size_t>(u)]) {
                const ResidualEdge& e = edgeList[edgeIdx];
                if (e.cap > 0 && !visited[static_cast<std::size_t>(e.to)]) {
                    visited[static_cast<std::size_t>(e.to)] = 1;
                    parentEdge[static_cast<std::size_t>(e.to)] = edgeIdx;
                    q.push(e.to);
                }
            }
        }
        if (!visited[static_cast<std::size_t>(sink)]) break;

        Int bottleneck = std::numeric_limits<Int>::max();
        for (int v = sink; v != source;) {
            const std::size_t edgeIdx = parentEdge[static_cast<std::size_t>(v)];
            bottleneck = std::min(bottleneck, edgeList[edgeIdx].cap);
            v = edgeList[edgeIdx ^ 1].to;
        }
        for (int v = sink; v != source;) {
            const std::size_t edgeIdx = parentEdge[static_cast<std::size_t>(v)];
            edgeList[edgeIdx].cap -= bottleneck;
            edgeList[edgeIdx ^ 1].cap += bottleneck;
            v = edgeList[edgeIdx ^ 1].to;
        }
        r.maxFlow += bottleneck;
    }

    for (std::size_t v = 0; v < n; ++v) {
        if (visited[v]) r.minCut.push_back(static_cast<Int>(v));
    }
    return r;
}

json::Value serializeFlowResult(const FlowResult& r) {
    json::Value out = json::Value::object();
    out.set("max_flow", json::Value::integer(r.maxFlow));
    json::Value minCut = json::Value::array();
    for (const Int v : r.minCut) minCut.push(json::Value::integer(v));
    out.set("min_cut", std::move(minCut));
    return out;
}

}  // namespace

json::Value run_edmonds_karp(const json::Value& input, int repeat, int warmup, std::vector<Int>& ns) {
    return runTimed<FlowInput, FlowResult>(input, repeat, warmup, ns, parseFlowInput, edmondsKarpBody,
                                            serializeFlowResult);
}

}  // namespace algo
