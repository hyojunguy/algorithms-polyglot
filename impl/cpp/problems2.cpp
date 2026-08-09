// p-signal-decay (merge-sort cross-count) and p-ledger-merge (union-find).
// See problems.cpp for the shared module conventions.
#include <algorithm>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "common.hpp"

namespace algo {
namespace {

// --------------------------------------------------------- p-signal-decay

struct SignalDecayInput {
    std::vector<Int> strength;
};

struct SignalDecayResult {
    Int pairs = 0;
};

SignalDecayInput parseSignalDecayInput(const json::Value& input) {
    SignalDecayInput in;
    in.strength = parseIntArray(input.at("strength"));
    return in;
}

// Classic "reverse pairs" merge-sort count (same shape as LeetCode 493),
// generalized from strength[i] > 2*strength[j] to >=. Counting happens in a
// dedicated two-pointer pass *before* the merge step, on the two halves
// which recursion has already sorted ascending -- exactly the split
// problem.md's trap section calls out (merge's own `L[a] > R[b]` comparison
// can't double as the `>= 2*` test). Because the two halves occupy disjoint
// original-index ranges [lo,mid) and [mid,hi) with lo < mid, every counted
// cross pair automatically satisfies i < j regardless of how recursion
// reordered values within each half.
void countAndMergeSort(std::vector<Int>& a, std::vector<Int>& buf, std::size_t lo, std::size_t hi,
                        Int& pairs) {
    if (hi - lo <= 1) return;
    const std::size_t mid = lo + (hi - lo) / 2;
    countAndMergeSort(a, buf, lo, mid, pairs);
    countAndMergeSort(a, buf, mid, hi, pairs);

    // Two-pointer cross count: as i advances through the sorted left half,
    // the threshold 2*a[j] needed on the right is fixed per i, and since
    // a[lo..mid) is non-decreasing, the count of right elements satisfying
    // a[i] >= 2*a[j] is non-increasing as i grows -- so j only moves
    // forward, giving O(mid-lo + hi-mid) total for this step.
    std::size_t j = mid;
    for (std::size_t i = lo; i < mid; ++i) {
        while (j < hi && a[i] >= 2 * a[j]) ++j;
        pairs += static_cast<Int>(j - mid);
    }

    std::size_t i = lo;
    std::size_t k = mid;
    std::size_t out = lo;
    while (i < mid && k < hi) {
        if (a[i] <= a[k]) {
            buf[out++] = a[i++];
        } else {
            buf[out++] = a[k++];
        }
    }
    while (i < mid) buf[out++] = a[i++];
    while (k < hi) buf[out++] = a[k++];
    for (std::size_t p = lo; p < hi; ++p) a[p] = buf[p];
}

SignalDecayResult signalDecayBody(const SignalDecayInput& in) {
    SignalDecayResult r;
    std::vector<Int> a = in.strength;
    std::vector<Int> buf(a.size());
    countAndMergeSort(a, buf, 0, a.size(), r.pairs);
    return r;
}

json::Value serializeSignalDecayResult(const SignalDecayResult& r) {
    json::Value out = json::Value::object();
    out.set("pairs", json::Value::integer(r.pairs));
    return out;
}

// --------------------------------------------------------- p-ledger-merge

struct LedgerMergeInput {
    std::vector<std::string> aliases;
    std::vector<std::pair<Int, Int>> links;
};

struct LedgerMergeResult {
    std::vector<std::vector<std::string>> groups;
};

LedgerMergeInput parseLedgerMergeInput(const json::Value& input) {
    LedgerMergeInput in;
    in.aliases = parseStringArray(input.at("aliases"));
    for (const auto& entry : input.at("links").items()) {
        const auto& pair = entry.items();
        if (pair.size() != 2) throw json::SchemaError("ledger-merge link must be [a, b]");
        in.links.emplace_back(pair[0].asInt(), pair[1].asInt());
    }
    return in;
}

// Iterative find with path compression -- problem.md's trap section calls
// out that a recursive find blows the stack on a 50000-deep chain link
// ([0,1],[1,2],[2,3],...). Union by size keeps trees shallow on top of that,
// so this is comfortably linear-ish (inverse-Ackermann) even without the
// compression, but we do both per the writeup's advice.
class UnionFind {
public:
    explicit UnionFind(std::size_t n) : parent_(n), size_(n, 1) {
        for (std::size_t i = 0; i < n; ++i) parent_[i] = i;
    }

    std::size_t find(std::size_t x) {
        std::size_t root = x;
        while (parent_[root] != root) root = parent_[root];
        while (parent_[x] != root) {
            const std::size_t next = parent_[x];
            parent_[x] = root;
            x = next;
        }
        return root;
    }

    void unite(std::size_t a, std::size_t b) {
        a = find(a);
        b = find(b);
        if (a == b) return;
        if (size_[a] < size_[b]) std::swap(a, b);
        parent_[b] = a;
        size_[a] += size_[b];
    }

private:
    std::vector<std::size_t> parent_;
    std::vector<std::size_t> size_;
};

// Root identity is whatever union-by-size happens to produce -- the
// tie-break lives entirely in the output stage (sort within group, then
// sort groups by their own lexicographically-smallest member), never in
// which index the algorithm picks as root. problem.md is explicit that
// picking "smallest index as root" would sacrifice union-by-size.
LedgerMergeResult ledgerMergeBody(const LedgerMergeInput& in) {
    const std::size_t n = in.aliases.size();
    UnionFind uf(n);
    for (const auto& [a, b] : in.links) {
        uf.unite(static_cast<std::size_t>(a), static_cast<std::size_t>(b));
    }

    std::vector<std::vector<std::size_t>> byRoot(n);
    for (std::size_t i = 0; i < n; ++i) {
        byRoot[uf.find(i)].push_back(i);
    }

    LedgerMergeResult r;
    for (std::size_t root = 0; root < n; ++root) {
        if (byRoot[root].empty()) continue;
        std::vector<std::string> group;
        group.reserve(byRoot[root].size());
        for (const std::size_t idx : byRoot[root]) group.push_back(in.aliases[idx]);
        std::sort(group.begin(), group.end());
        r.groups.push_back(std::move(group));
    }
    std::sort(r.groups.begin(), r.groups.end(),
              [](const std::vector<std::string>& a, const std::vector<std::string>& b) {
                  return a.front() < b.front();
              });
    return r;
}

json::Value serializeLedgerMergeResult(const LedgerMergeResult& r) {
    json::Value out = json::Value::object();
    json::Value groups = json::Value::array();
    for (const auto& group : r.groups) {
        json::Value g = json::Value::array();
        for (const auto& alias : group) g.push(json::Value::string(alias));
        groups.push(std::move(g));
    }
    out.set("groups", std::move(groups));
    return out;
}

}  // namespace

json::Value run_signal_decay(const json::Value& input, int repeat, int warmup, std::vector<Int>& ns) {
    return runTimed<SignalDecayInput, SignalDecayResult>(
        input, repeat, warmup, ns, parseSignalDecayInput, signalDecayBody, serializeSignalDecayResult);
}

json::Value run_ledger_merge(const json::Value& input, int repeat, int warmup, std::vector<Int>& ns) {
    return runTimed<LedgerMergeInput, LedgerMergeResult>(
        input, repeat, warmup, ns, parseLedgerMergeInput, ledgerMergeBody, serializeLedgerMergeResult);
}

}  // namespace algo
