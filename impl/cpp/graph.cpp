// bfs / dfs / topological-sort / scc-tarjan -- spec/SCHEMAS.md "graph"
#include <algorithm>
#include <functional>
#include <queue>
#include <vector>

#include "common.hpp"

namespace algo {
namespace {

std::vector<std::vector<int>> buildAdjacency(const RawGraph& g, bool directed) {
    std::vector<std::vector<int>> adj(static_cast<std::size_t>(g.n));
    for (const auto& e : g.edges) {
        adj[static_cast<std::size_t>(e.u)].push_back(static_cast<int>(e.v));
        if (!directed) adj[static_cast<std::size_t>(e.v)].push_back(static_cast<int>(e.u));
    }
    // "정점 번호 오름차순" traversal order -- without this, visit order is
    // whatever order edges happened to be listed in.
    for (auto& neighbors : adj) std::sort(neighbors.begin(), neighbors.end());
    return adj;
}

// ------------------------------------------------------------- bfs / dfs

struct TraversalInput {
    RawGraph graph;
    Int source = 0;
    bool directed = false;
};

struct TraversalResult {
    std::vector<Int> order;
    std::vector<Int> dist;
};

TraversalInput parseTraversalInput(const json::Value& input) {
    TraversalInput in;
    in.graph = parseGraph(input.at("graph"));
    in.source = input.at("source").asInt();
    in.directed = input.at("directed").asBool();
    if (in.source < 0 || in.source >= in.graph.n) {
        throw json::SchemaError("source out of range for graph.n");
    }
    return in;
}

json::Value serializeTraversalResult(const TraversalResult& r) {
    json::Value out = json::Value::object();
    json::Value order = json::Value::array();
    for (const Int v : r.order) order.push(json::Value::integer(v));
    json::Value dist = json::Value::array();
    for (const Int d : r.dist) dist.push(json::Value::integer(d));
    out.set("dist", std::move(dist));
    out.set("order", std::move(order));
    return out;
}

TraversalResult bfsBody(const TraversalInput& in) {
    const std::size_t n = static_cast<std::size_t>(in.graph.n);
    const auto adj = buildAdjacency(in.graph, in.directed);
    TraversalResult r;
    r.dist.assign(n, -1);
    r.order.reserve(n);

    std::queue<int> frontier;
    const int src = static_cast<int>(in.source);
    r.dist[static_cast<std::size_t>(src)] = 0;
    frontier.push(src);
    while (!frontier.empty()) {
        const int u = frontier.front();
        frontier.pop();
        r.order.push_back(u);
        for (const int v : adj[static_cast<std::size_t>(u)]) {
            if (r.dist[static_cast<std::size_t>(v)] == -1) {
                r.dist[static_cast<std::size_t>(v)] = r.dist[static_cast<std::size_t>(u)] + 1;
                frontier.push(v);
            }
        }
    }
    return r;
}

// Explicit call-stack frames (node, index of the next neighbor to try)
// reproduce exactly what a recursive DFS would do -- preorder visitation in
// ascending-neighbor order, and tree depth as `dist`. Every stack slot is
// accessed by fresh index lookups rather than a held reference, so a
// push_back reallocating the frame vector never invalidates anything we're
// still using.
TraversalResult dfsBody(const TraversalInput& in) {
    const std::size_t n = static_cast<std::size_t>(in.graph.n);
    const auto adj = buildAdjacency(in.graph, in.directed);
    TraversalResult r;
    r.dist.assign(n, -1);
    r.order.reserve(n);
    std::vector<char> visited(n, 0);

    struct Frame {
        int node;
        std::size_t nextIdx;
    };
    std::vector<Frame> callStack;

    const int src = static_cast<int>(in.source);
    visited[static_cast<std::size_t>(src)] = 1;
    r.dist[static_cast<std::size_t>(src)] = 0;
    r.order.push_back(src);
    callStack.push_back(Frame{src, 0});

    while (!callStack.empty()) {
        const std::size_t top = callStack.size() - 1;
        const int node = callStack[top].node;
        const auto& neighbors = adj[static_cast<std::size_t>(node)];
        if (callStack[top].nextIdx < neighbors.size()) {
            const int nxt = neighbors[callStack[top].nextIdx];
            ++callStack[top].nextIdx;
            if (!visited[static_cast<std::size_t>(nxt)]) {
                visited[static_cast<std::size_t>(nxt)] = 1;
                r.dist[static_cast<std::size_t>(nxt)] = r.dist[static_cast<std::size_t>(node)] + 1;
                r.order.push_back(nxt);
                callStack.push_back(Frame{nxt, 0});
            }
        } else {
            callStack.pop_back();
        }
    }
    return r;
}

// ------------------------------------------------------- topological-sort

struct TopoInput {
    RawGraph graph;
};

struct TopoResult {
    bool acyclic = false;
    std::vector<Int> order;
};

TopoInput parseTopoInput(const json::Value& input) {
    TopoInput in;
    in.graph = parseGraph(input.at("graph"));
    return in;
}

// Kahn's algorithm, but the ready set is a min-heap instead of a plain
// queue: SCHEMAS.md wants the lexicographically smallest valid order, and
// that means always releasing the smallest-numbered zero-indegree vertex
// next, not just any of them (see algorithms.json's note on why this
// algorithm is O(V + E log V) here instead of the usual O(V+E)).
TopoResult topoBody(const TopoInput& in) {
    const std::size_t n = static_cast<std::size_t>(in.graph.n);
    std::vector<std::vector<int>> adj(n);
    std::vector<int> indegree(n, 0);
    for (const auto& e : in.graph.edges) {
        adj[static_cast<std::size_t>(e.u)].push_back(static_cast<int>(e.v));
        ++indegree[static_cast<std::size_t>(e.v)];
    }

    std::priority_queue<int, std::vector<int>, std::greater<>> ready;
    for (std::size_t i = 0; i < n; ++i) {
        if (indegree[i] == 0) ready.push(static_cast<int>(i));
    }

    TopoResult r;
    r.order.reserve(n);
    while (!ready.empty()) {
        const int u = ready.top();
        ready.pop();
        r.order.push_back(u);
        for (const int v : adj[static_cast<std::size_t>(u)]) {
            if (--indegree[static_cast<std::size_t>(v)] == 0) ready.push(v);
        }
    }

    r.acyclic = r.order.size() == n;
    if (!r.acyclic) r.order.clear();
    return r;
}

json::Value serializeTopoResult(const TopoResult& r) {
    json::Value out = json::Value::object();
    out.set("acyclic", json::Value::boolean(r.acyclic));
    json::Value order = json::Value::array();
    for (const Int v : r.order) order.push(json::Value::integer(v));
    out.set("order", std::move(order));
    return out;
}

// ------------------------------------------------------------- scc-tarjan

struct SccInput {
    RawGraph graph;
};

struct SccResult {
    std::vector<std::vector<Int>> components;
};

SccInput parseSccInput(const json::Value& input) {
    SccInput in;
    in.graph = parseGraph(input.at("graph"));
    return in;
}

// Iterative Tarjan: an explicit (node, nextChildIndex) call stack stands in
// for the recursion, and low-link updates that a recursive version would
// make "after the recursive call returns" happen here right after a frame
// is popped, against whatever frame is newly on top (its parent). Output
// order doesn't need to match any particular discovery order since the
// caller sorts components and their members afterward.
SccResult sccBody(const SccInput& in) {
    const std::size_t n = static_cast<std::size_t>(in.graph.n);
    std::vector<std::vector<int>> adj(n);
    for (const auto& e : in.graph.edges) {
        adj[static_cast<std::size_t>(e.u)].push_back(static_cast<int>(e.v));
    }

    std::vector<int> disc(n, -1);
    std::vector<int> low(n, 0);
    std::vector<char> onStack(n, 0);
    std::vector<int> tarjanStack;
    int nextIndex = 0;

    struct Frame {
        int node;
        std::size_t nextIdx;
    };
    std::vector<Frame> callStack;

    SccResult r;

    for (std::size_t start = 0; start < n; ++start) {
        if (disc[start] != -1) continue;
        callStack.push_back(Frame{static_cast<int>(start), 0});

        while (!callStack.empty()) {
            const std::size_t top = callStack.size() - 1;
            const int v = callStack[top].node;
            if (callStack[top].nextIdx == 0) {
                disc[static_cast<std::size_t>(v)] = nextIndex;
                low[static_cast<std::size_t>(v)] = nextIndex;
                ++nextIndex;
                tarjanStack.push_back(v);
                onStack[static_cast<std::size_t>(v)] = 1;
            }

            const auto& neighbors = adj[static_cast<std::size_t>(v)];
            if (callStack[top].nextIdx < neighbors.size()) {
                const int w = neighbors[callStack[top].nextIdx];
                ++callStack[top].nextIdx;
                if (disc[static_cast<std::size_t>(w)] == -1) {
                    callStack.push_back(Frame{w, 0});
                } else if (onStack[static_cast<std::size_t>(w)]) {
                    low[static_cast<std::size_t>(v)] =
                        std::min(low[static_cast<std::size_t>(v)], disc[static_cast<std::size_t>(w)]);
                }
            } else {
                callStack.pop_back();
                if (!callStack.empty()) {
                    const int parent = callStack[callStack.size() - 1].node;
                    low[static_cast<std::size_t>(parent)] =
                        std::min(low[static_cast<std::size_t>(parent)], low[static_cast<std::size_t>(v)]);
                }
                if (low[static_cast<std::size_t>(v)] == disc[static_cast<std::size_t>(v)]) {
                    std::vector<Int> component;
                    while (true) {
                        const int w = tarjanStack.back();
                        tarjanStack.pop_back();
                        onStack[static_cast<std::size_t>(w)] = 0;
                        component.push_back(w);
                        if (w == v) break;
                    }
                    std::sort(component.begin(), component.end());
                    r.components.push_back(std::move(component));
                }
            }
        }
    }

    std::sort(r.components.begin(), r.components.end(),
              [](const std::vector<Int>& a, const std::vector<Int>& b) { return a.front() < b.front(); });
    return r;
}

json::Value serializeSccResult(const SccResult& r) {
    json::Value out = json::Value::object();
    out.set("count", json::Value::integer(static_cast<Int>(r.components.size())));
    json::Value components = json::Value::array();
    for (const auto& comp : r.components) {
        json::Value entry = json::Value::array();
        for (const Int v : comp) entry.push(json::Value::integer(v));
        components.push(std::move(entry));
    }
    out.set("components", std::move(components));
    return out;
}

}  // namespace

json::Value run_bfs(const json::Value& input, int repeat, int warmup, std::vector<Int>& ns) {
    return runTimed<TraversalInput, TraversalResult>(input, repeat, warmup, ns, parseTraversalInput,
                                                       bfsBody, serializeTraversalResult);
}

json::Value run_dfs(const json::Value& input, int repeat, int warmup, std::vector<Int>& ns) {
    return runTimed<TraversalInput, TraversalResult>(input, repeat, warmup, ns, parseTraversalInput,
                                                       dfsBody, serializeTraversalResult);
}

json::Value run_topological_sort(const json::Value& input, int repeat, int warmup,
                                  std::vector<Int>& ns) {
    return runTimed<TopoInput, TopoResult>(input, repeat, warmup, ns, parseTopoInput, topoBody,
                                            serializeTopoResult);
}

json::Value run_scc_tarjan(const json::Value& input, int repeat, int warmup, std::vector<Int>& ns) {
    return runTimed<SccInput, SccResult>(input, repeat, warmup, ns, parseSccInput, sccBody,
                                          serializeSccResult);
}

}  // namespace algo
