// p-kiln-schedule (interval greedy + cooldown) and p-warehouse-pack (group
// knapsack). See problems.cpp for the shared module conventions.
#include <algorithm>
#include <cstdint>
#include <limits>
#include <numeric>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "common.hpp"

namespace algo {
namespace {

// --------------------------------------------------------- p-kiln-schedule

struct KilnScheduleInput {
    std::vector<Int> start;
    std::vector<Int> end;
    Int cooldown = 0;
};

struct KilnScheduleResult {
    std::vector<Int> chosen;
};

KilnScheduleInput parseKilnScheduleInput(const json::Value& input) {
    KilnScheduleInput in;
    for (const auto& entry : input.at("jobs").items()) {
        const auto& pair = entry.items();
        if (pair.size() != 2) throw json::SchemaError("kiln-schedule job must be [start, end]");
        const Int s = pair[0].asInt();
        const Int e = pair[1].asInt();
        if (s >= e) throw json::SchemaError("kiln-schedule requires start < end");
        in.start.push_back(s);
        in.end.push_back(e);
    }
    in.cooldown = input.at("cooldown").asInt();
    if (in.cooldown < 0) throw json::SchemaError("kiln-schedule cooldown must be >= 0");
    return in;
}

// spec/problem-schemas.md defines the tie-break AS this procedure (not as
// "the index-lexicographically-smallest chosen set" -- an earlier draft
// claimed the two coincide and a counter-example disproved it:
// jobs=[[7,12],[6,9],[7,12]], cooldown=3 gives sort-then-greedy {1} but the
// true lex-min would be {0}). The procedure is the authority here because
// it's the one thing all six languages can reproduce identically, and it's
// literally the exchange-argument greedy this problem exists to teach:
//
//   1. Sort indices by (end, start, index) ascending.
//   2. Scan in that order, taking a job when start >= lastEnd + cooldown.
//   3. Output the taken indices sorted ascending.
//
// Because the scan commits in sorted (end, start, index) order and only
// ever advances lastEnd forward, a single running floor is exactly right --
// no job is ever needed in a time slot before one already committed.
// `end + cooldown` can reach 2*10^9 (and the schema's bounds now push
// further, to ~10^12), hence Int (int64) throughout -- problem.md's
// explicit trap.
KilnScheduleResult kilnScheduleBody(const KilnScheduleInput& in) {
    const std::size_t n = in.start.size();
    std::vector<std::size_t> order(n);
    std::iota(order.begin(), order.end(), std::size_t{0});
    std::sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b) {
        if (in.end[a] != in.end[b]) return in.end[a] < in.end[b];
        if (in.start[a] != in.start[b]) return in.start[a] < in.start[b];
        return a < b;
    });

    KilnScheduleResult r;
    Int lastEnd = std::numeric_limits<Int>::min();
    for (const std::size_t idx : order) {
        if (in.start[idx] >= lastEnd) {
            r.chosen.push_back(static_cast<Int>(idx));
            lastEnd = in.end[idx] + in.cooldown;
        }
    }
    std::sort(r.chosen.begin(), r.chosen.end());
    return r;
}

json::Value serializeKilnScheduleResult(const KilnScheduleResult& r) {
    json::Value out = json::Value::object();
    out.set("count", json::Value::integer(static_cast<Int>(r.chosen.size())));
    json::Value chosen = json::Value::array();
    for (const Int idx : r.chosen) chosen.push(json::Value::integer(idx));
    out.set("chosen", std::move(chosen));
    return out;
}

// -------------------------------------------------------- p-warehouse-pack

struct WarehousePackInput {
    std::vector<Int> weight;
    std::vector<Int> value;
    std::vector<Int> category;
    Int capacity = 0;
};

struct WarehousePackResult {
    Int value = 0;
    std::vector<Int> chosen;
};

WarehousePackInput parseWarehousePackInput(const json::Value& input) {
    WarehousePackInput in;
    for (const auto& entry : input.at("items").items()) {
        const auto& triple = entry.items();
        if (triple.size() != 3) {
            throw json::SchemaError("warehouse-pack item must be [weight, value, category]");
        }
        const Int w = triple[0].asInt();
        if (w < 1) throw json::SchemaError("warehouse-pack weight must be >= 1");
        in.weight.push_back(w);
        in.value.push_back(triple[1].asInt());
        in.category.push_back(triple[2].asInt());
    }
    in.capacity = input.at("capacity").asInt();
    if (in.capacity < 1) throw json::SchemaError("warehouse-pack capacity must be >= 1");
    return in;
}

// Standard "group knapsack" value computation: process each category as one
// block, comparing every option in the block (including "take nothing")
// against the *same* pre-block dp snapshot, so at most one item per
// category ever contributes -- this is the fix problem.md calls out over
// plain 0/1 knapsack's per-item backward-capacity loop, which only stops a
// single item from being taken twice, not two different items sharing a
// category.
std::vector<Int> groupKnapsackDp(const std::vector<std::pair<Int, Int>>& weightValue,
                                  const std::vector<Int>& itemCategory,
                                  const std::unordered_set<Int>& excludedCategories, Int cap) {
    std::unordered_map<Int, std::vector<std::pair<Int, Int>>> byCategory;
    for (std::size_t k = 0; k < weightValue.size(); ++k) {
        const Int c = itemCategory[k];
        if (excludedCategories.count(c) != 0) continue;
        byCategory[c].push_back(weightValue[k]);
    }
    std::vector<Int> dp(static_cast<std::size_t>(cap) + 1, 0);
    for (const auto& [cat, items] : byCategory) {
        (void)cat;
        std::vector<Int> next = dp;
        for (const auto& [w, v] : items) {
            if (w > cap) continue;
            for (Int c = w; c <= cap; ++c) {
                const Int candidate = v + dp[static_cast<std::size_t>(c - w)];
                if (candidate > next[static_cast<std::size_t>(c)]) next[static_cast<std::size_t>(c)] = candidate;
            }
        }
        dp = std::move(next);
    }
    return dp;
}

// Reconstructing the lexicographically-smallest chosen-index sequence under
// a "one per category" constraint is genuinely different from plain 0/1
// knapsack's suffix-DP-plus-forward-scan (the fix problem.md points at for
// knapsack-01's own tie-break bug). A naive per-item suffix table checked
// forward can double-count a category that recurs later in the array, and
// resolving categories as independent blocks (rather than by raw index)
// can also produce the wrong lexicographic answer -- excluding a category
// entirely may beat including its earliest item if that lets a *later*
// category contribute a smaller index elsewhere (verified by hand: two
// single-item categories flanking a repeated one can force "skip the
// earlier category" to win). So this reconstructs by walking indices 0..n-1
// in true original order, and at each candidate re-derives "best achievable
// from the untried remainder, minus every category already committed"
// from scratch via the same reliable block method -- more arithmetic than a
// precomputed suffix table, but never at risk of the double-count bug.
WarehousePackResult warehousePackBody(const WarehousePackInput& in) {
    const std::size_t n = in.weight.size();
    std::vector<std::pair<Int, Int>> weightValue(n);
    for (std::size_t i = 0; i < n; ++i) weightValue[i] = {in.weight[i], in.value[i]};

    WarehousePackResult r;
    {
        std::unordered_set<Int> none;
        const std::vector<Int> full = groupKnapsackDp(weightValue, in.category, none, in.capacity);
        r.value = full[static_cast<std::size_t>(in.capacity)];
    }

    Int remainingTarget = r.value;
    Int remainingCap = in.capacity;
    std::unordered_set<Int> used;
    for (std::size_t i = 0; i < n; ++i) {
        if (used.count(in.category[i]) != 0) continue;
        if (in.weight[i] > remainingCap) continue;
        if (in.value[i] > remainingTarget) continue;
        const Int suffixCap = remainingCap - in.weight[i];
        const Int need = remainingTarget - in.value[i];

        std::vector<std::pair<Int, Int>> rest(weightValue.begin() + static_cast<long>(i) + 1, weightValue.end());
        std::vector<Int> restCategory(in.category.begin() + static_cast<long>(i) + 1, in.category.end());
        // Checking "does taking item i still reach the target" must exclude
        // item i's OWN category from the hypothetical suffix, not just the
        // categories already confirmed used -- otherwise the suffix could
        // (wrongly) count a different item of the same category alongside
        // item i, double-using that category and inflating the achievable
        // estimate. (Confirmed by brute-force divergence during dev: this
        // exact gap made every check silently fail on a 40-category input.)
        std::unordered_set<Int> excludedForCheck = used;
        excludedForCheck.insert(in.category[i]);
        const std::vector<Int> achievable = groupKnapsackDp(rest, restCategory, excludedForCheck, suffixCap);
        if (achievable[static_cast<std::size_t>(suffixCap)] == need) {
            r.chosen.push_back(static_cast<Int>(i));
            remainingTarget = need;
            remainingCap = suffixCap;
            used.insert(in.category[i]);
        }
    }
    return r;
}

json::Value serializeWarehousePackResult(const WarehousePackResult& r) {
    json::Value out = json::Value::object();
    out.set("value", json::Value::integer(r.value));
    json::Value chosen = json::Value::array();
    for (const Int idx : r.chosen) chosen.push(json::Value::integer(idx));
    out.set("chosen", std::move(chosen));
    return out;
}

}  // namespace

json::Value run_kiln_schedule(const json::Value& input, int repeat, int warmup, std::vector<Int>& ns) {
    return runTimed<KilnScheduleInput, KilnScheduleResult>(
        input, repeat, warmup, ns, parseKilnScheduleInput, kilnScheduleBody, serializeKilnScheduleResult);
}

json::Value run_warehouse_pack(const json::Value& input, int repeat, int warmup, std::vector<Int>& ns) {
    return runTimed<WarehousePackInput, WarehousePackResult>(
        input, repeat, warmup, ns, parseWarehousePackInput, warehousePackBody, serializeWarehousePackResult);
}

}  // namespace algo
