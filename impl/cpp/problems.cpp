// The 8 re-authored problems from spec/problem-schemas.md, independently
// implemented for cross-language agreement checking. See CONTRACT.md for the
// shared CLI/output contract; each parseXInput/xBody/serializeXResult split
// follows the same "parsing is untimed, algorithm body is timed" rule as the
// original 26-problem modules (sorting.cpp et al.).
#include <algorithm>
#include <cstdint>
#include <limits>
#include <numeric>
#include <string>
#include <vector>

#include "common.hpp"

namespace algo {
namespace {

// ---------------------------------------------------------- p-tower-shadow

struct TowerShadowInput {
    std::vector<Int> heights;
};

struct TowerShadowResult {
    std::vector<Int> blocked;
};

TowerShadowInput parseTowerShadowInput(const json::Value& input) {
    TowerShadowInput in;
    in.heights = parseIntArray(input.at("heights"));
    return in;
}

// Monotonic stack of indices whose blocker is still unknown, kept strictly
// decreasing in height. On a new tower j, pop every stacked index whose
// height is strictly less than heights[j] -- j blocks it. A stack top with
// height >= heights[j] (equal included) stays, per the "equal height does
// not block" rule in problem.md's trap section: using `<=` here instead of
// `<` would let equal heights block, which is the exact off-by-one the trap
// vector `trap-*` targets.
TowerShadowResult towerShadowBody(const TowerShadowInput& in) {
    const std::size_t n = in.heights.size();
    TowerShadowResult r;
    r.blocked.assign(n, 0);
    std::vector<std::size_t> stack;
    stack.reserve(n);
    for (std::size_t j = 0; j < n; ++j) {
        while (!stack.empty() && in.heights[stack.back()] < in.heights[j]) {
            const std::size_t i = stack.back();
            stack.pop_back();
            r.blocked[i] = static_cast<Int>(j - i);
        }
        stack.push_back(j);
    }
    return r;
}

json::Value serializeTowerShadowResult(const TowerShadowResult& r) {
    json::Value out = json::Value::object();
    json::Value blocked = json::Value::array();
    for (const Int b : r.blocked) blocked.push(json::Value::integer(b));
    out.set("blocked", std::move(blocked));
    return out;
}

// ----------------------------------------------------------- p-ribbon-cut

struct RibbonCutInput {
    std::vector<Int> ribbons;
    Int pieces = 0;
};

struct RibbonCutResult {
    Int length = 0;
};

RibbonCutInput parseRibbonCutInput(const json::Value& input) {
    RibbonCutInput in;
    in.ribbons = parseIntArray(input.at("ribbons"));
    in.pieces = input.at("pieces").asInt();
    if (in.pieces < 1) throw json::SchemaError("ribbon-cut pieces must be >= 1");
    return in;
}

// Binary search on the answer length itself (not on the array). The
// predicate "can length L yield >= pieces pieces" is monotone non-increasing
// in L, so it flips at most once; we find the largest L where it still
// holds. Upper bound is max(ribbons) per problem.md's trap note (sum would
// work too but needlessly widen the range). The per-L piece count is
// accumulated with early exit the moment it reaches `pieces`, which both
// avoids the 10^14 overflow problem.md warns about and speeds up the common
// case.
bool canCut(const std::vector<Int>& ribbons, Int length, Int pieces) {
    Int total = 0;
    for (const Int r : ribbons) {
        total += r / length;
        if (total >= pieces) return true;
    }
    return false;
}

RibbonCutResult ribbonCutBody(const RibbonCutInput& in) {
    RibbonCutResult r;
    Int hi = 0;
    for (const Int len : in.ribbons) hi = std::max(hi, len);
    if (hi == 0) return r;  // no positive-length ribbon possible per input constraints, but be safe
    Int lo = 1;
    Int best = 0;
    while (lo <= hi) {
        const Int mid = lo + (hi - lo) / 2;
        if (canCut(in.ribbons, mid, in.pieces)) {
            best = mid;
            lo = mid + 1;
        } else {
            hi = mid - 1;
        }
    }
    r.length = best;
    return r;
}

json::Value serializeRibbonCutResult(const RibbonCutResult& r) {
    json::Value out = json::Value::object();
    out.set("length", json::Value::integer(r.length));
    return out;
}

}  // namespace

json::Value run_tower_shadow(const json::Value& input, int repeat, int warmup, std::vector<Int>& ns) {
    return runTimed<TowerShadowInput, TowerShadowResult>(
        input, repeat, warmup, ns, parseTowerShadowInput, towerShadowBody, serializeTowerShadowResult);
}

json::Value run_ribbon_cut(const json::Value& input, int repeat, int warmup, std::vector<Int>& ns) {
    return runTimed<RibbonCutInput, RibbonCutResult>(input, repeat, warmup, ns, parseRibbonCutInput,
                                                      ribbonCutBody, serializeRibbonCutResult);
}

}  // namespace algo
