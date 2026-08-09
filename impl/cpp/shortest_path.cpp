// dijkstra / bellman-ford / floyd-warshall -- spec/SCHEMAS.md "shortest-path"
#include <algorithm>
#include <limits>
#include <queue>
#include <utility>
#include <vector>

#include "common.hpp"

namespace algo {
namespace {

constexpr Int kInf = std::numeric_limits<Int>::max() / 4;  // room to add an edge weight without overflow

std::vector<std::vector<std::pair<int, Int>>> buildWeightedAdjacency(const RawGraph& g, bool directed) {
    std::vector<std::vector<std::pair<int, Int>>> adj(static_cast<std::size_t>(g.n));
    for (const auto& e : g.edges) {
        adj[static_cast<std::size_t>(e.u)].emplace_back(static_cast<int>(e.v), e.w);
        if (!directed) adj[static_cast<std::size_t>(e.v)].emplace_back(static_cast<int>(e.u), e.w);
    }
    return adj;
}

// ---------------------------------------------------------------- dijkstra

struct DijkstraInput {
    RawGraph graph;
    Int source = 0;
    bool directed = false;
};

struct DijkstraResult {
    std::vector<Int> dist;
};

DijkstraInput parseDijkstraInput(const json::Value& input) {
    DijkstraInput in;
    in.graph = parseGraph(input.at("graph"));
    in.source = input.at("source").asInt();
    in.directed = input.at("directed").asBool();
    if (in.source < 0 || in.source >= in.graph.n) throw json::SchemaError("source out of range");
    for (const auto& e : in.graph.edges) {
        if (e.w < 0) throw json::SchemaError("dijkstra requires non-negative edge weights");
    }
    return in;
}

DijkstraResult dijkstraBody(const DijkstraInput& in) {
    const std::size_t n = static_cast<std::size_t>(in.graph.n);
    const auto adj = buildWeightedAdjacency(in.graph, in.directed);

    DijkstraResult r;
    r.dist.assign(n, kInf);
    r.dist[static_cast<std::size_t>(in.source)] = 0;

    using QueueEntry = std::pair<Int, int>;  // (dist, vertex)
    std::priority_queue<QueueEntry, std::vector<QueueEntry>, std::greater<>> heap;
    heap.emplace(0, static_cast<int>(in.source));

    while (!heap.empty()) {
        const auto [d, u] = heap.top();
        heap.pop();
        if (d > r.dist[static_cast<std::size_t>(u)]) continue;  // stale entry
        for (const auto& [v, w] : adj[static_cast<std::size_t>(u)]) {
            const Int nd = d + w;
            if (nd < r.dist[static_cast<std::size_t>(v)]) {
                r.dist[static_cast<std::size_t>(v)] = nd;
                heap.emplace(nd, v);
            }
        }
    }
    for (Int& d : r.dist) {
        if (d == kInf) d = -1;
    }
    return r;
}

json::Value serializeDijkstraResult(const DijkstraResult& r) {
    json::Value out = json::Value::object();
    json::Value dist = json::Value::array();
    for (const Int d : r.dist) dist.push(json::Value::integer(d));
    out.set("dist", std::move(dist));
    return out;
}

// ------------------------------------------------------------- bellman-ford

struct BellmanFordInput {
    RawGraph graph;
    Int source = 0;
    bool directed = true;
};

struct BellmanFordResult {
    bool hasNegativeCycle = false;
    std::vector<Int> dist;
};

BellmanFordInput parseBellmanFordInput(const json::Value& input) {
    BellmanFordInput in;
    in.graph = parseGraph(input.at("graph"));
    in.source = input.at("source").asInt();
    if (const json::Value* d = input.find("directed")) in.directed = d->asBool();
    if (in.source < 0 || in.source >= in.graph.n) throw json::SchemaError("source out of range");
    return in;
}

BellmanFordResult bellmanFordBody(const BellmanFordInput& in) {
    const std::size_t n = static_cast<std::size_t>(in.graph.n);

    std::vector<Edge> edges = in.graph.edges;
    if (!in.directed) {
        for (const auto& e : in.graph.edges) edges.push_back(Edge{e.v, e.u, e.w});
    }

    std::vector<Int> dist(n, kInf);
    dist[static_cast<std::size_t>(in.source)] = 0;

    for (std::size_t iter = 0; iter + 1 < n; ++iter) {
        bool changed = false;
        for (const auto& e : edges) {
            const Int du = dist[static_cast<std::size_t>(e.u)];
            if (du == kInf) continue;
            const Int nd = du + e.w;
            if (nd < dist[static_cast<std::size_t>(e.v)]) {
                dist[static_cast<std::size_t>(e.v)] = nd;
                changed = true;
            }
        }
        if (!changed) break;  // converged early, no point relaxing further
    }

    BellmanFordResult r;
    for (const auto& e : edges) {
        const Int du = dist[static_cast<std::size_t>(e.u)];
        if (du != kInf && du + e.w < dist[static_cast<std::size_t>(e.v)]) {
            r.hasNegativeCycle = true;
            break;
        }
    }

    if (!r.hasNegativeCycle) {
        r.dist = std::move(dist);
        for (Int& d : r.dist) {
            if (d == kInf) d = -1;
        }
    }
    return r;
}

json::Value serializeBellmanFordResult(const BellmanFordResult& r) {
    json::Value out = json::Value::object();
    out.set("has_negative_cycle", json::Value::boolean(r.hasNegativeCycle));
    json::Value dist = json::Value::array();
    for (const Int d : r.dist) dist.push(json::Value::integer(d));
    out.set("dist", std::move(dist));
    return out;
}

// ----------------------------------------------------------- floyd-warshall

struct FloydWarshallInput {
    RawGraph graph;
    bool directed = true;
};

struct FloydWarshallResult {
    bool hasNegativeCycle = false;
    std::vector<std::vector<Int>> dist;
};

FloydWarshallInput parseFloydWarshallInput(const json::Value& input) {
    FloydWarshallInput in;
    in.graph = parseGraph(input.at("graph"));
    if (const json::Value* d = input.find("directed")) in.directed = d->asBool();
    return in;
}

FloydWarshallResult floydWarshallBody(const FloydWarshallInput& in) {
    const std::size_t n = static_cast<std::size_t>(in.graph.n);
    std::vector<Int> dist(n * n, kInf);
    const auto at = [&](std::size_t i, std::size_t j) -> Int& { return dist[i * n + j]; };
    for (std::size_t i = 0; i < n; ++i) at(i, i) = 0;
    for (const auto& e : in.graph.edges) {
        const std::size_t u = static_cast<std::size_t>(e.u);
        const std::size_t v = static_cast<std::size_t>(e.v);
        at(u, v) = std::min(at(u, v), e.w);
        if (!in.directed) at(v, u) = std::min(at(v, u), e.w);
    }

    for (std::size_t k = 0; k < n; ++k) {
        for (std::size_t i = 0; i < n; ++i) {
            const Int dik = at(i, k);
            if (dik == kInf) continue;
            for (std::size_t j = 0; j < n; ++j) {
                const Int dkj = at(k, j);
                if (dkj == kInf) continue;
                const Int candidate = dik + dkj;
                if (candidate < at(i, j)) at(i, j) = candidate;
            }
        }
    }

    FloydWarshallResult r;
    for (std::size_t i = 0; i < n; ++i) {
        if (at(i, i) < 0) {
            r.hasNegativeCycle = true;
            break;
        }
    }

    if (!r.hasNegativeCycle) {
        r.dist.assign(n, std::vector<Int>(n));
        for (std::size_t i = 0; i < n; ++i) {
            for (std::size_t j = 0; j < n; ++j) {
                r.dist[i][j] = (at(i, j) == kInf) ? -1 : at(i, j);
            }
        }
    }
    return r;
}

json::Value serializeFloydWarshallResult(const FloydWarshallResult& r) {
    json::Value out = json::Value::object();
    out.set("has_negative_cycle", json::Value::boolean(r.hasNegativeCycle));
    json::Value dist = json::Value::array();
    for (const auto& row : r.dist) {
        json::Value rowVal = json::Value::array();
        for (const Int d : row) rowVal.push(json::Value::integer(d));
        dist.push(std::move(rowVal));
    }
    out.set("dist", std::move(dist));
    return out;
}

}  // namespace

json::Value run_dijkstra(const json::Value& input, int repeat, int warmup, std::vector<Int>& ns) {
    return runTimed<DijkstraInput, DijkstraResult>(input, repeat, warmup, ns, parseDijkstraInput,
                                                    dijkstraBody, serializeDijkstraResult);
}

json::Value run_bellman_ford(const json::Value& input, int repeat, int warmup, std::vector<Int>& ns) {
    return runTimed<BellmanFordInput, BellmanFordResult>(
        input, repeat, warmup, ns, parseBellmanFordInput, bellmanFordBody, serializeBellmanFordResult);
}

json::Value run_floyd_warshall(const json::Value& input, int repeat, int warmup, std::vector<Int>& ns) {
    return runTimed<FloydWarshallInput, FloydWarshallResult>(input, repeat, warmup, ns,
                                                              parseFloydWarshallInput, floydWarshallBody,
                                                              serializeFloydWarshallResult);
}

}  // namespace algo
