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

// The exchange-argument greedy (sort by end asc / start asc / index asc,
// then take greedily) is exactly what problem.md proposes for the tie-break
// and it DOES compute the correct maximum count -- but it does not compute
// the index-lexicographically-smallest *chosen set* that problem-schemas.md
// actually requires. Counter-example found during development: jobs
// [[1,2],[0,2],[3,4],[7,10],[7,9]], cooldown=1. The sort-then-greedy method
// picks {1,2,4}; but {0,2,3} is also a valid maximum (count 3) and sorts
// smaller ([0,...] < [1,...]). problem.md's proof only shows *a* maximum
// exists starting with the earliest-ending job, not that greedy-by-end-time
// enumerates chosen sets in index order.
//
// A naive fix -- walk original indices 0..n-1 and check "does taking job i
// still reach the target using a single advancing time floor" -- is ALSO
// wrong, and not just for tie-breaks: it can undercount entirely. Reason:
// once job i is tentatively taken, a job with a LARGER original index can
// still need to occupy a time slot *before* job i (an earlier-index,
// later-index-preferred reconstruction has no reason to have already
// claimed that slot, since its own index hasn't been reached yet). A single
// "next available time" variable cannot represent that still-open gap.
// Confirmed on vectors/p-kiln-schedule/rand-mid-s2.json (4000 jobs): the
// single-floor version returned an empty schedule even though the true
// maximum count is 138, because the very first job the greedy needed to
// commit to left a large gap before it that only later-index jobs could
// fill.
//
// Fix: track every open gap (time window not yet claimed by a committed
// job), not just one floor. Committed jobs partition the timeline into
// gaps; checking "can job i be added" means checking it fits in *some* gap,
// and checking "does adding it still reach the target" means summing the
// best achievable count across *all* resulting gaps using strictly-later
// original indices. Preferring inclusion whenever that holds is what
// actually yields the lexicographically smallest sequence (verified against
// the counter-example above, against the 4000-job vector matching the
// count from the simple max-count greedy, and against brute force on random
// small cases).
struct KilnOracle {
    const KilnScheduleInput& in;
    std::vector<std::size_t> byEndAsc;  // indices sorted by (end, start, index) ascending
    static constexpr Int kInf = std::numeric_limits<Int>::max() / 2;

    explicit KilnOracle(const KilnScheduleInput& input) : in(input) {
        byEndAsc.resize(in.start.size());
        std::iota(byEndAsc.begin(), byEndAsc.end(), std::size_t{0});
        std::sort(byEndAsc.begin(), byEndAsc.end(), [&](std::size_t a, std::size_t b) {
            if (in.end[a] != in.end[b]) return in.end[a] < in.end[b];
            if (in.start[a] != in.start[b]) return in.start[a] < in.start[b];
            return a < b;
        });
    }

    // Maximum chain length using only jobs with original index > indexFloor,
    // fitting entirely within [floor, ceiling): each taken job needs
    // start >= (running floor) and end+cooldown <= ceiling (so it never
    // spills past whatever committed job -- or the timeline's end -- closes
    // this gap). The earliest-end-time greedy remains optimal for count
    // when restricted to a bounded window, by the same exchange argument.
    Int windowCount(Int indexFloor, Int floor, Int ceiling) const {
        Int count = 0;
        Int nextAvailable = floor;
        for (const std::size_t idx : byEndAsc) {
            if (static_cast<Int>(idx) <= indexFloor) continue;
            if (in.start[idx] < nextAvailable) continue;
            const Int freed = in.end[idx] + in.cooldown;
            if (freed > ceiling) continue;
            ++count;
            nextAvailable = freed;
        }
        return count;
    }
};

// Gaps implied by a sorted-by-start (equivalently sorted-by-time, since
// they're pairwise compatible) list of committed jobs.
std::vector<std::pair<Int, Int>> kilnGaps(const std::vector<std::pair<Int, Int>>& committed, Int cooldown) {
    std::vector<std::pair<Int, Int>> gaps;
    gaps.reserve(committed.size() + 1);
    Int floor = -KilnOracle::kInf;
    for (const auto& [s, e] : committed) {
        gaps.emplace_back(floor, s);
        floor = e + cooldown;
    }
    gaps.emplace_back(floor, KilnOracle::kInf);
    return gaps;
}

// `end + cooldown` can reach 2*10^9, hence Int (int64) throughout --
// problem.md's explicit trap.
KilnScheduleResult kilnScheduleBody(const KilnScheduleInput& in) {
    const std::size_t n = in.start.size();
    const KilnOracle oracle(in);
    const Int totalMax = oracle.windowCount(-1, -KilnOracle::kInf, KilnOracle::kInf);

    KilnScheduleResult r;
    std::vector<std::pair<Int, Int>> committed;  // sorted by start (== sorted by time)
    for (std::size_t i = 0; i < n; ++i) {
        if (static_cast<Int>(committed.size()) == totalMax) break;

        const auto gaps = kilnGaps(committed, in.cooldown);
        const Int freedI = in.end[i] + in.cooldown;
        auto gapIt = std::find_if(gaps.begin(), gaps.end(), [&](const std::pair<Int, Int>& g) {
            return in.start[i] >= g.first && freedI <= g.second;
        });
        if (gapIt == gaps.end()) continue;  // job i overlaps some committed job -- can't be added

        // Tentatively commit job i and re-derive the (now one-more) gaps it
        // creates, then sum the best achievable count across all of them
        // using strictly-later original indices.
        std::vector<std::pair<Int, Int>> tentative = committed;
        tentative.emplace_back(in.start[i], in.end[i]);
        std::sort(tentative.begin(), tentative.end());
        const auto newGaps = kilnGaps(tentative, in.cooldown);
        Int additional = 0;
        for (const auto& [floor, ceiling] : newGaps) {
            additional += oracle.windowCount(static_cast<Int>(i), floor, ceiling);
        }

        if (static_cast<Int>(tentative.size()) + additional == totalMax) {
            r.chosen.push_back(static_cast<Int>(i));
            committed = std::move(tentative);
        }
    }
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
