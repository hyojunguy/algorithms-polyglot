#include "common.hpp"

namespace algo {

std::vector<Int> parseIntArray(const json::Value& v) {
    const auto& items = v.items();
    std::vector<Int> out;
    out.reserve(items.size());
    for (const auto& e : items) out.push_back(e.asInt());
    return out;
}

std::vector<std::string> parseStringArray(const json::Value& v) {
    const auto& items = v.items();
    std::vector<std::string> out;
    out.reserve(items.size());
    for (const auto& e : items) out.push_back(e.asString());
    return out;
}

RawGraph parseGraph(const json::Value& graphVal) {
    RawGraph g;
    g.n = graphVal.at("n").asInt();
    if (g.n < 0) throw json::SchemaError("graph.n must be non-negative");
    const auto& edgeItems = graphVal.at("edges").items();
    g.edges.reserve(edgeItems.size());
    for (const auto& e : edgeItems) {
        const auto& triple = e.items();
        if (triple.size() != 3) throw json::SchemaError("edge must be [u, v, w]");
        const Int u = triple[0].asInt();
        const Int v = triple[1].asInt();
        const Int w = triple[2].asInt();
        if (u < 0 || u >= g.n || v < 0 || v >= g.n) {
            throw json::SchemaError("edge endpoint out of range for graph.n");
        }
        g.edges.push_back(Edge{u, v, w});
    }
    return g;
}

Int mulmod(Int a, Int b, Int m) {
    __int128 r = static_cast<__int128>(a) * static_cast<__int128>(b) % static_cast<__int128>(m);
    if (r < 0) r += m;
    return static_cast<Int>(r);
}

Int powmod(Int base, Int exp, Int mod) {
    Int result = (mod == 1) ? 0 : 1;
    Int b = ((base % mod) + mod) % mod;
    Int e = exp;
    while (e > 0) {
        if (e & 1) result = mulmod(result, b, mod);
        b = mulmod(b, b, mod);
        e >>= 1;
    }
    return result;
}

}  // namespace algo
