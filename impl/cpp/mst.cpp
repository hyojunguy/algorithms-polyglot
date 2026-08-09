// kruskal / prim -- spec/SCHEMAS.md "mst"
#include <algorithm>
#include <numeric>
#include <queue>
#include <utility>
#include <vector>

#include "common.hpp"

namespace algo {
namespace {

struct MstInput {
    RawGraph graph;
};

struct MstResult {
    Int totalWeight = 0;
    Int components = 0;
};

MstInput parseMstInput(const json::Value& input) {
    MstInput in;
    in.graph = parseGraph(input.at("graph"));
    return in;
}

json::Value serializeMstResult(const MstResult& r) {
    json::Value out = json::Value::object();
    out.set("components", json::Value::integer(r.components));
    out.set("total_weight", json::Value::integer(r.totalWeight));
    return out;
}

class DisjointSet {
public:
    explicit DisjointSet(std::size_t n) : parent_(n), rank_(n, 0) {
        std::iota(parent_.begin(), parent_.end(), 0);
    }

    std::size_t find(std::size_t x) {
        while (parent_[x] != x) {
            parent_[x] = parent_[parent_[x]];  // path halving
            x = parent_[x];
        }
        return x;
    }

    // Returns true if x and y were in different sets (and are now merged).
    bool unite(std::size_t x, std::size_t y) {
        x = find(x);
        y = find(y);
        if (x == y) return false;
        if (rank_[x] < rank_[y]) std::swap(x, y);
        parent_[y] = x;
        if (rank_[x] == rank_[y]) ++rank_[x];
        return true;
    }

private:
    std::vector<std::size_t> parent_;
    std::vector<int> rank_;
};

MstResult kruskalBody(const MstInput& in) {
    const std::size_t n = static_cast<std::size_t>(in.graph.n);
    std::vector<Edge> edges = in.graph.edges;
    std::sort(edges.begin(), edges.end(), [](const Edge& a, const Edge& b) { return a.w < b.w; });

    DisjointSet dsu(n);
    MstResult r;
    r.components = static_cast<Int>(n);
    for (const auto& e : edges) {
        if (dsu.unite(static_cast<std::size_t>(e.u), static_cast<std::size_t>(e.v))) {
            r.totalWeight += e.w;
            --r.components;
        }
    }
    return r;
}

MstResult primBody(const MstInput& in) {
    const std::size_t n = static_cast<std::size_t>(in.graph.n);
    std::vector<std::vector<std::pair<int, Int>>> adj(n);
    for (const auto& e : in.graph.edges) {
        adj[static_cast<std::size_t>(e.u)].emplace_back(static_cast<int>(e.v), e.w);
        adj[static_cast<std::size_t>(e.v)].emplace_back(static_cast<int>(e.u), e.w);
    }

    std::vector<char> visited(n, 0);
    using HeapEntry = std::pair<Int, int>;  // (edge weight, vertex)
    MstResult r;

    for (std::size_t seed = 0; seed < n; ++seed) {
        if (visited[seed]) continue;
        ++r.components;
        std::priority_queue<HeapEntry, std::vector<HeapEntry>, std::greater<>> heap;
        visited[seed] = 1;
        for (const auto& [v, w] : adj[seed]) {
            if (!visited[static_cast<std::size_t>(v)]) heap.emplace(w, v);
        }
        while (!heap.empty()) {
            const auto [w, u] = heap.top();
            heap.pop();
            if (visited[static_cast<std::size_t>(u)]) continue;
            visited[static_cast<std::size_t>(u)] = 1;
            r.totalWeight += w;
            for (const auto& [v, vw] : adj[static_cast<std::size_t>(u)]) {
                if (!visited[static_cast<std::size_t>(v)]) heap.emplace(vw, v);
            }
        }
    }
    return r;
}

}  // namespace

json::Value run_kruskal(const json::Value& input, int repeat, int warmup, std::vector<Int>& ns) {
    return runTimed<MstInput, MstResult>(input, repeat, warmup, ns, parseMstInput, kruskalBody,
                                          serializeMstResult);
}

json::Value run_prim(const json::Value& input, int repeat, int warmup, std::vector<Int>& ns) {
    return runTimed<MstInput, MstResult>(input, repeat, warmup, ns, parseMstInput, primBody,
                                          serializeMstResult);
}

}  // namespace algo
