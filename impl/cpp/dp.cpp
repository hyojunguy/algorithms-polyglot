// lis / edit-distance / lcs / matrix-chain / knapsack-01 / subset-sum-dp
// -- spec/SCHEMAS.md "dp"
#include <algorithm>
#include <array>
#include <cstdint>
#include <limits>
#include <string>
#include <vector>

#include "common.hpp"

namespace algo {
namespace {

// -------------------------------------------------------------------- lis

// Point-update / prefix-max Fenwick tree, used twice below: once to get,
// for each index, the length of the longest increasing run ending there,
// and once (over "flipped" ranks) for the longest run starting there.
class FenwickMax {
public:
    explicit FenwickMax(std::size_t n) : tree_(n + 1, 0) {}

    void update(std::size_t rank, Int value) {
        for (std::size_t i = rank + 1; i < tree_.size(); i += (i & (~i + 1))) {
            tree_[i] = std::max(tree_[i], value);
        }
    }

    // Max over ranks [0, countFromBottom).
    Int queryPrefix(std::size_t countFromBottom) const {
        Int result = 0;
        for (std::size_t i = countFromBottom; i > 0; i -= (i & (~i + 1))) {
            result = std::max(result, tree_[i]);
        }
        return result;
    }

private:
    std::vector<Int> tree_;
};

struct LisInput {
    std::vector<Int> a;
};

struct LisResult {
    Int length = 0;
    std::vector<Int> sequence;
};

LisInput parseLisInput(const json::Value& input) {
    LisInput in;
    in.a = parseIntArray(input.at("a"));
    return in;
}

// `lenEnd[i]` / `lenStart[i]` are the lengths of the longest strictly
// increasing run ending / starting at i. Any index on SOME longest overall
// run satisfies lenEnd[i] + lenStart[i] - 1 == L, and (a stronger,
// necessary fact) any run that actually achieves length L must use, at its
// k-th position, an index with lenEnd == k and lenStart == L-k+1 -- using a
// longer or shorter ending run there would let it be spliced with the
// unused half to beat L, contradicting L being the maximum. That lets a
// single left-to-right scan reconstruct the lexicographically smallest
// index sequence: at each step, take the first index that fits into the
// next required "slot".
LisResult lisBody(const LisInput& in) {
    LisResult r;
    const std::size_t n = in.a.size();
    if (n == 0) return r;

    std::vector<Int> sortedVals = in.a;
    std::sort(sortedVals.begin(), sortedVals.end());
    sortedVals.erase(std::unique(sortedVals.begin(), sortedVals.end()), sortedVals.end());
    const std::size_t m = sortedVals.size();
    const auto rankOf = [&](Int v) -> std::size_t {
        return static_cast<std::size_t>(std::lower_bound(sortedVals.begin(), sortedVals.end(), v) -
                                         sortedVals.begin());
    };

    std::vector<Int> lenEnd(n, 0);
    std::vector<Int> lenStart(n, 0);

    {
        FenwickMax fwd(m);
        for (std::size_t i = 0; i < n; ++i) {
            const std::size_t rk = rankOf(in.a[i]);
            lenEnd[i] = fwd.queryPrefix(rk) + 1;
            fwd.update(rk, lenEnd[i]);
        }
    }

    Int length = 0;
    for (const Int v : lenEnd) length = std::max(length, v);

    {
        FenwickMax bwd(m);
        for (std::size_t idx = n; idx-- > 0;) {
            const std::size_t rk = rankOf(in.a[idx]);
            const std::size_t flipped = (m - 1) - rk;
            lenStart[idx] = bwd.queryPrefix(flipped) + 1;
            bwd.update(flipped, lenStart[idx]);
        }
    }

    r.length = length;
    Int need = 1;
    Int lastVal = 0;
    bool haveLast = false;
    for (std::size_t i = 0; i < n && need <= length; ++i) {
        if (lenEnd[i] == need && lenStart[i] == length - need + 1 && (!haveLast || in.a[i] > lastVal)) {
            r.sequence.push_back(in.a[i]);
            lastVal = in.a[i];
            haveLast = true;
            ++need;
        }
    }
    return r;
}

json::Value serializeLisResult(const LisResult& r) {
    json::Value out = json::Value::object();
    out.set("length", json::Value::integer(r.length));
    json::Value seq = json::Value::array();
    for (const Int v : r.sequence) seq.push(json::Value::integer(v));
    out.set("sequence", std::move(seq));
    return out;
}

// ------------------------------------------------------------ edit-distance

struct EditDistanceInput {
    std::string s;
    std::string t;
};

struct EditDistanceResult {
    Int distance = 0;
};

EditDistanceInput parseEditDistanceInput(const json::Value& input) {
    EditDistanceInput in;
    in.s = input.at("s").asString();
    in.t = input.at("t").asString();
    return in;
}

// Only the final distance is reported, so a two-row rolling table suffices
// -- no need to keep the full n*m grid alive.
EditDistanceResult editDistanceBody(const EditDistanceInput& in) {
    const std::size_t n = in.s.size();
    const std::size_t m = in.t.size();
    std::vector<Int> prev(m + 1);
    std::vector<Int> curr(m + 1);
    for (std::size_t j = 0; j <= m; ++j) prev[j] = static_cast<Int>(j);
    for (std::size_t i = 1; i <= n; ++i) {
        curr[0] = static_cast<Int>(i);
        for (std::size_t j = 1; j <= m; ++j) {
            if (in.s[i - 1] == in.t[j - 1]) {
                curr[j] = prev[j - 1];
            } else {
                curr[j] = 1 + std::min({prev[j - 1], prev[j], curr[j - 1]});
            }
        }
        std::swap(prev, curr);
    }
    EditDistanceResult r;
    r.distance = prev[m];
    return r;
}

json::Value serializeEditDistanceResult(const EditDistanceResult& r) {
    json::Value out = json::Value::object();
    out.set("distance", json::Value::integer(r.distance));
    return out;
}

// ------------------------------------------------------------------- lcs

struct LcsInput {
    std::string s;
    std::string t;
};

struct LcsResult {
    Int length = 0;
    std::string lcs;
};

LcsInput parseLcsInput(const json::Value& input) {
    LcsInput in;
    in.s = input.at("s").asString();
    in.t = input.at("t").asString();
    return in;
}

// suffixLen[i][j] = length of the LCS of s[i:] and t[j:], stored flattened.
// Reconstruction then walks forward from (0,0): for the byte value c that
// is smallest among those appearing at-or-after the current position in
// *both* strings and whose earliest joint occurrence still leaves enough
// suffix to complete the remaining length, take that match. `nextOcc`
// tables (next index >= i holding byte c) make each of those checks O(1),
// so reconstruction costs O(len * 256) rather than re-scanning the table.
LcsResult lcsBody(const LcsInput& in) {
    const std::size_t n = in.s.size();
    const std::size_t m = in.t.size();
    const std::size_t rowStride = m + 1;
    std::vector<int> suffixLen((n + 1) * rowStride, 0);
    const auto at = [&](std::size_t i, std::size_t j) -> int& { return suffixLen[i * rowStride + j]; };

    for (std::size_t i = n; i-- > 0;) {
        for (std::size_t j = m; j-- > 0;) {
            if (in.s[i] == in.t[j]) {
                at(i, j) = at(i + 1, j + 1) + 1;
            } else {
                at(i, j) = std::max(at(i + 1, j), at(i, j + 1));
            }
        }
    }

    constexpr std::size_t kAlphabet = 256;
    // nextOccS[c][i] = smallest index >= i in s with byte value c, or n if none.
    std::vector<std::array<std::uint32_t, kAlphabet>> nextOccS(n + 1);
    std::vector<std::array<std::uint32_t, kAlphabet>> nextOccT(m + 1);
    nextOccS[n].fill(static_cast<std::uint32_t>(n));
    for (std::size_t i = n; i-- > 0;) {
        nextOccS[i] = nextOccS[i + 1];
        nextOccS[i][static_cast<unsigned char>(in.s[i])] = static_cast<std::uint32_t>(i);
    }
    nextOccT[m].fill(static_cast<std::uint32_t>(m));
    for (std::size_t j = m; j-- > 0;) {
        nextOccT[j] = nextOccT[j + 1];
        nextOccT[j][static_cast<unsigned char>(in.t[j])] = static_cast<std::uint32_t>(j);
    }

    LcsResult r;
    r.length = at(0, 0);
    std::size_t i = 0;
    std::size_t j = 0;
    for (Int remaining = r.length; remaining > 0; --remaining) {
        for (unsigned c = 0; c < kAlphabet; ++c) {
            const std::uint32_t ni = nextOccS[i][c];
            const std::uint32_t nj = nextOccT[j][c];
            if (ni >= n || nj >= m) continue;
            if (at(ni + 1, nj + 1) + 1 == static_cast<int>(remaining) &&
                at(ni, nj) == static_cast<int>(remaining)) {
                r.lcs.push_back(static_cast<char>(c));
                i = ni + 1;
                j = nj + 1;
                break;
            }
        }
    }
    return r;
}

json::Value serializeLcsResult(const LcsResult& r) {
    json::Value out = json::Value::object();
    out.set("lcs", json::Value::string(r.lcs));
    out.set("length", json::Value::integer(r.length));
    return out;
}

// --------------------------------------------------------------- matrix-chain

struct MatrixChainInput {
    std::vector<Int> dims;
};

struct MatrixChainResult {
    Int cost = 0;
    std::vector<std::array<Int, 3>> split;  // (i, j, k)
};

MatrixChainInput parseMatrixChainInput(const json::Value& input) {
    MatrixChainInput in;
    in.dims = parseIntArray(input.at("dims"));
    if (in.dims.size() < 2) throw json::SchemaError("matrix-chain requires dims of length >= 2");
    return in;
}

MatrixChainResult matrixChainBody(const MatrixChainInput& in) {
    const std::size_t matCount = in.dims.size() - 1;
    const std::size_t stride = matCount;
    std::vector<Int> cost(matCount * stride, 0);
    std::vector<Int> splitAt(matCount * stride, 0);
    const auto costAt = [&](std::size_t i, std::size_t j) -> Int& { return cost[i * stride + j]; };
    const auto splitPt = [&](std::size_t i, std::size_t j) -> Int& { return splitAt[i * stride + j]; };

    for (std::size_t len = 2; len <= matCount; ++len) {
        for (std::size_t i = 0; i + len <= matCount; ++i) {
            const std::size_t j = i + len - 1;
            Int best = std::numeric_limits<Int>::max();
            Int bestK = static_cast<Int>(i);
            for (std::size_t k = i; k < j; ++k) {
                const Int candidate = costAt(i, k) + costAt(k + 1, j) +
                                       in.dims[i] * in.dims[k + 1] * in.dims[j + 1];
                if (candidate < best) {
                    best = candidate;
                    bestK = static_cast<Int>(k);
                }
            }
            costAt(i, j) = best;
            splitPt(i, j) = bestK;
        }
    }

    MatrixChainResult r;
    r.cost = matCount >= 1 ? costAt(0, matCount - 1) : 0;
    for (std::size_t i = 0; i < matCount; ++i) {
        for (std::size_t j = i + 1; j < matCount; ++j) {
            r.split.push_back({static_cast<Int>(i), static_cast<Int>(j), splitPt(i, j)});
        }
    }
    return r;
}

json::Value serializeMatrixChainResult(const MatrixChainResult& r) {
    json::Value out = json::Value::object();
    out.set("cost", json::Value::integer(r.cost));
    json::Value split = json::Value::array();
    for (const auto& triple : r.split) {
        json::Value entry = json::Value::array();
        entry.push(json::Value::integer(triple[0]));
        entry.push(json::Value::integer(triple[1]));
        entry.push(json::Value::integer(triple[2]));
        split.push(std::move(entry));
    }
    out.set("split", std::move(split));
    return out;
}

// ---------------------------------------------------------------- knapsack-01

struct KnapsackInput {
    std::vector<Int> weight;
    std::vector<Int> value;
    Int capacity = 0;
};

struct KnapsackResult {
    Int value = 0;
    std::vector<Int> chosen;
};

KnapsackInput parseKnapsackInput(const json::Value& input) {
    KnapsackInput in;
    for (const auto& item : input.at("items").items()) {
        const auto& pair = item.items();
        if (pair.size() != 2) throw json::SchemaError("knapsack item must be [weight, value]");
        in.weight.push_back(pair[0].asInt());
        in.value.push_back(pair[1].asInt());
    }
    in.capacity = input.at("capacity").asInt();
    if (in.capacity < 0) throw json::SchemaError("knapsack capacity must be non-negative");
    return in;
}

// dp[i][cap] = best value achievable using items i..n-1 within capacity
// cap (a *suffix* DP, dp[n][*] = 0). That direction is what makes the
// lexicographically-smallest tie-break reconstructable by a forward scan:
// at item i, taking it is one way to reach the current target value iff
// value[i] + dp[i+1][cap-weight[i]] equals that target, and since any
// chosen set containing the smaller index i sorts before one that skips
// it, we take it whenever that's possible and only skip when it isn't.
KnapsackResult knapsackBody(const KnapsackInput& in) {
    const std::size_t n = in.weight.size();
    const std::size_t w = static_cast<std::size_t>(in.capacity);
    const std::size_t stride = w + 1;
    std::vector<Int> dp((n + 1) * stride, 0);
    const auto at = [&](std::size_t i, std::size_t cap) -> Int& { return dp[i * stride + cap]; };

    for (std::size_t i = n; i-- > 0;) {
        const Int itemWeight = in.weight[i];
        const Int itemValue = in.value[i];
        for (std::size_t cap = 0; cap <= w; ++cap) {
            Int best = at(i + 1, cap);
            if (itemWeight >= 0 && static_cast<Int>(cap) >= itemWeight) {
                best = std::max(best, itemValue + at(i + 1, cap - static_cast<std::size_t>(itemWeight)));
            }
            at(i, cap) = best;
        }
    }

    KnapsackResult r;
    r.value = at(0, w);
    std::size_t cap = w;
    Int target = r.value;
    for (std::size_t i = 0; i < n; ++i) {
        const Int itemWeight = in.weight[i];
        const bool canTake = itemWeight >= 0 && static_cast<Int>(cap) >= itemWeight &&
                              in.value[i] + at(i + 1, cap - static_cast<std::size_t>(itemWeight)) == target;
        if (canTake) {
            r.chosen.push_back(static_cast<Int>(i));
            cap -= static_cast<std::size_t>(itemWeight);
            target -= in.value[i];
        }
    }
    return r;
}

json::Value serializeKnapsackResult(const KnapsackResult& r) {
    json::Value out = json::Value::object();
    out.set("value", json::Value::integer(r.value));
    json::Value chosen = json::Value::array();
    for (const Int idx : r.chosen) chosen.push(json::Value::integer(idx));
    out.set("chosen", std::move(chosen));
    return out;
}

// -------------------------------------------------------------- subset-sum-dp

struct SubsetSumDpInput {
    std::vector<Int> a;
    Int target = 0;
};

struct SubsetSumDpResult {
    bool exists = false;
    std::vector<Int> subsetIndices;
};

SubsetSumDpInput parseSubsetSumDpInput(const json::Value& input) {
    SubsetSumDpInput in;
    in.a = parseIntArray(input.at("a"));
    in.target = input.at("target").asInt();
    return in;
}

// Same suffix-DP-plus-forward-scan shape as knapsack-01's reconstruction
// above, chosen specifically so this produces the identical
// index-lexicographically-smallest tie-break that subset-sum-backtracking's
// include-before-skip DFS does (SCHEMAS.md requires the two to agree on
// every vector). reachable[i][s]: can items i..n-1 hit sum s?
SubsetSumDpResult subsetSumDpBody(const SubsetSumDpInput& in) {
    SubsetSumDpResult r;
    if (in.target < 0) return r;
    const std::size_t n = in.a.size();
    const std::size_t target = static_cast<std::size_t>(in.target);
    const std::size_t stride = target + 1;
    std::vector<char> reachable((n + 1) * stride, 0);
    const auto at = [&](std::size_t i, std::size_t s) -> char& { return reachable[i * stride + s]; };
    for (std::size_t i = 0; i <= n; ++i) at(i, 0) = 1;

    for (std::size_t i = n; i-- > 0;) {
        const Int v = in.a[i];
        for (std::size_t s = 1; s <= target; ++s) {
            char ok = at(i + 1, s);
            if (!ok && v >= 0 && static_cast<Int>(s) >= v) {
                ok = at(i + 1, s - static_cast<std::size_t>(v));
            }
            at(i, s) = ok;
        }
    }

    r.exists = at(0, target) != 0;
    if (r.exists) {
        std::size_t s = target;
        for (std::size_t i = 0; i < n; ++i) {
            const Int v = in.a[i];
            const bool canTake = v >= 0 && static_cast<Int>(s) >= v &&
                                  at(i + 1, s - static_cast<std::size_t>(v)) != 0;
            if (canTake) {
                r.subsetIndices.push_back(static_cast<Int>(i));
                s -= static_cast<std::size_t>(v);
            }
        }
    }
    return r;
}

json::Value serializeSubsetSumDpResult(const SubsetSumDpResult& r) {
    json::Value out = json::Value::object();
    out.set("exists", json::Value::boolean(r.exists));
    json::Value subset = json::Value::array();
    for (const Int idx : r.subsetIndices) subset.push(json::Value::integer(idx));
    out.set("subset", std::move(subset));
    return out;
}

}  // namespace

json::Value run_lis(const json::Value& input, int repeat, int warmup, std::vector<Int>& ns) {
    return runTimed<LisInput, LisResult>(input, repeat, warmup, ns, parseLisInput, lisBody,
                                          serializeLisResult);
}

json::Value run_edit_distance(const json::Value& input, int repeat, int warmup, std::vector<Int>& ns) {
    return runTimed<EditDistanceInput, EditDistanceResult>(
        input, repeat, warmup, ns, parseEditDistanceInput, editDistanceBody, serializeEditDistanceResult);
}

json::Value run_lcs(const json::Value& input, int repeat, int warmup, std::vector<Int>& ns) {
    return runTimed<LcsInput, LcsResult>(input, repeat, warmup, ns, parseLcsInput, lcsBody,
                                          serializeLcsResult);
}

json::Value run_matrix_chain(const json::Value& input, int repeat, int warmup, std::vector<Int>& ns) {
    return runTimed<MatrixChainInput, MatrixChainResult>(
        input, repeat, warmup, ns, parseMatrixChainInput, matrixChainBody, serializeMatrixChainResult);
}

json::Value run_knapsack_01(const json::Value& input, int repeat, int warmup, std::vector<Int>& ns) {
    return runTimed<KnapsackInput, KnapsackResult>(input, repeat, warmup, ns, parseKnapsackInput,
                                                    knapsackBody, serializeKnapsackResult);
}

json::Value run_subset_sum_dp(const json::Value& input, int repeat, int warmup, std::vector<Int>& ns) {
    return runTimed<SubsetSumDpInput, SubsetSumDpResult>(
        input, repeat, warmup, ns, parseSubsetSumDpInput, subsetSumDpBody, serializeSubsetSumDpResult);
}

}  // namespace algo
