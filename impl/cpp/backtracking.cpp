// n-queens / subset-sum-backtracking / text-segmentation -- spec/SCHEMAS.md "backtracking"
#include <algorithm>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

#include "common.hpp"

namespace algo {
namespace {

// ---------------------------------------------------------------- n-queens

struct QueensInput {
    int n = 0;
};

struct QueensResult {
    Int count = 0;
    std::vector<int> first;  // first[r] = column of row r's queen, or empty
};

QueensInput parseQueensInput(const json::Value& input) {
    const Int n = input.at("n").asInt();
    if (n < 0) throw json::SchemaError("n-queens requires n >= 0");
    QueensInput in;
    in.n = static_cast<int>(n);
    return in;
}

// Explicit-stack backtracking search: `cols[r]` is the column tried for row
// r, `diag1`/`diag2` track occupied diagonals so placement checks are O(1).
// `first` is captured on the first solution found, which is the
// lexicographically smallest by construction (columns tried in ascending
// order at every row).
QueensResult queensBody(const QueensInput& in) {
    QueensResult r;
    const int n = in.n;
    if (n == 0) {
        r.count = 1;  // the empty placement is the (only) solution for n=0
        return r;
    }

    std::vector<int> colOfRow(static_cast<std::size_t>(n), -1);
    std::vector<bool> colUsed(static_cast<std::size_t>(n), false);
    std::vector<bool> diag1(static_cast<std::size_t>(2 * n - 1), false);  // row - col + (n-1)
    std::vector<bool> diag2(static_cast<std::size_t>(2 * n - 1), false);  // row + col

    int row = 0;
    while (row >= 0) {
        int col = colOfRow[static_cast<std::size_t>(row)] + 1;
        // Undo whatever this row currently occupies before trying the next column.
        if (colOfRow[static_cast<std::size_t>(row)] >= 0) {
            const int prevCol = colOfRow[static_cast<std::size_t>(row)];
            colUsed[static_cast<std::size_t>(prevCol)] = false;
            diag1[static_cast<std::size_t>(row - prevCol + n - 1)] = false;
            diag2[static_cast<std::size_t>(row + prevCol)] = false;
            colOfRow[static_cast<std::size_t>(row)] = -1;
        }
        bool placed = false;
        for (; col < n; ++col) {
            const std::size_t d1 = static_cast<std::size_t>(row - col + n - 1);
            const std::size_t d2 = static_cast<std::size_t>(row + col);
            if (colUsed[static_cast<std::size_t>(col)] || diag1[d1] || diag2[d2]) continue;
            colUsed[static_cast<std::size_t>(col)] = true;
            diag1[d1] = true;
            diag2[d2] = true;
            colOfRow[static_cast<std::size_t>(row)] = col;
            placed = true;
            break;
        }
        if (placed) {
            if (row == n - 1) {
                ++r.count;
                if (r.first.empty()) r.first = colOfRow;
                // Backtrack from the completed row to look for more solutions.
                const int prevCol = colOfRow[static_cast<std::size_t>(row)];
                colUsed[static_cast<std::size_t>(prevCol)] = false;
                diag1[static_cast<std::size_t>(row - prevCol + n - 1)] = false;
                diag2[static_cast<std::size_t>(row + prevCol)] = false;
                colOfRow[static_cast<std::size_t>(row)] = -1;
            } else {
                ++row;
            }
        } else {
            --row;
        }
    }
    return r;
}

json::Value serializeQueensResult(const QueensResult& r) {
    json::Value out = json::Value::object();
    out.set("count", json::Value::integer(r.count));
    json::Value first = json::Value::array();
    for (const int c : r.first) first.push(json::Value::integer(c));
    out.set("first", std::move(first));
    return out;
}

// ------------------------------------------------ subset-sum-backtracking

struct SubsetSumInput {
    std::vector<Int> a;
    Int target = 0;
};

struct SubsetSumResult {
    bool exists = false;
    std::vector<Int> subsetIndices;
};

SubsetSumInput parseSubsetSumInput(const json::Value& input) {
    SubsetSumInput in;
    in.a = parseIntArray(input.at("a"));
    in.target = input.at("target").asInt();
    return in;
}

// Explicit-stack DFS over "include index i" / "skip index i", pruned by a
// suffix-sum bound (remaining elements, even all taken, can't reach target).
// Frames are visited with "include" tried before "skip", and indices in
// ascending order, so the first exact hit found is index-lexicographically
// smallest.
SubsetSumResult subsetSumBacktrackingBody(const SubsetSumInput& in) {
    SubsetSumResult r;
    const std::size_t n = in.a.size();

    std::vector<Int> suffixSum(n + 1, 0);
    for (std::size_t i = n; i-- > 0;) {
        suffixSum[i] = suffixSum[i + 1] + std::max<Int>(in.a[i], 0);
    }

    struct Frame {
        std::size_t index;
        Int remaining;
        int state;  // 0 = try include, 1 = try skip, 2 = exhausted
    };
    std::vector<Frame> stack;
    std::vector<std::size_t> chosen;
    stack.push_back(Frame{0, in.target, 0});

    while (!stack.empty()) {
        Frame& f = stack.back();
        if (f.remaining == 0) {
            r.exists = true;
            r.subsetIndices.assign(chosen.begin(), chosen.end());
            break;
        }
        if (f.index >= n || f.remaining < 0 || suffixSum[f.index] < f.remaining) {
            stack.pop_back();
            if (!stack.empty() && stack.back().state == 1) chosen.pop_back();
            continue;
        }
        if (f.state == 0) {
            f.state = 1;
            chosen.push_back(f.index);
            stack.push_back(Frame{f.index + 1, f.remaining - in.a[f.index], 0});
        } else if (f.state == 1) {
            f.state = 2;
            stack.push_back(Frame{f.index + 1, f.remaining, 0});
        } else {
            stack.pop_back();
            if (!stack.empty() && stack.back().state == 1) chosen.pop_back();
        }
    }
    std::sort(r.subsetIndices.begin(), r.subsetIndices.end());
    return r;
}

json::Value serializeSubsetSumResult(const SubsetSumResult& r) {
    json::Value out = json::Value::object();
    out.set("exists", json::Value::boolean(r.exists));
    json::Value subset = json::Value::array();
    if (r.exists) {
        for (const Int idx : r.subsetIndices) subset.push(json::Value::integer(idx));
    }
    out.set("subset", std::move(subset));
    return out;
}

// ---------------------------------------------------------- text-segmentation

struct SegmentationInput {
    std::string text;
    std::vector<std::string> dict;
};

struct SegmentationResult {
    bool splittable = false;
    std::vector<std::string> words;
};

SegmentationInput parseSegmentationInput(const json::Value& input) {
    SegmentationInput in;
    in.text = input.at("text").asString();
    in.dict = parseStringArray(input.at("dict"));
    return in;
}

// best[i] holds the shortest-first-word segmentation of text[i..) as a list
// of word lengths, or is absent if text[i..) can't be segmented at all.
// Built bottom-up from the end of the string so every subproblem is solved
// before it's needed (memoization without recursion, satisfying "avoid
// unbounded recursion").
SegmentationResult textSegmentationBody(const SegmentationInput& in) {
    const std::string& text = in.text;
    const std::size_t n = text.size();
    std::unordered_map<std::string, bool> inDict;
    inDict.reserve(in.dict.size() * 2);
    std::size_t maxWordLen = 0;
    for (const auto& w : in.dict) {
        inDict[w] = true;
        maxWordLen = std::max(maxWordLen, w.size());
    }

    std::vector<bool> canSegment(n + 1, false);
    std::vector<std::size_t> bestFirstLen(n + 1, 0);  // valid when canSegment[i]
    canSegment[n] = true;

    for (std::size_t i = n; i-- > 0;) {
        const std::size_t limit = std::min(maxWordLen, n - i);
        for (std::size_t len = 1; len <= limit; ++len) {
            if (!canSegment[i + len]) continue;
            const auto it = inDict.find(text.substr(i, len));
            if (it == inDict.end()) continue;
            // Prefer the shortest first word; among equal first-word length
            // the recursive definition already picked the shortest next
            // word for i+len, so the first candidate length that works is
            // the answer for position i.
            canSegment[i] = true;
            bestFirstLen[i] = len;
            break;
        }
    }

    SegmentationResult r;
    r.splittable = canSegment[0];
    if (r.splittable) {
        std::size_t pos = 0;
        while (pos < n) {
            const std::size_t len = bestFirstLen[pos];
            r.words.push_back(text.substr(pos, len));
            pos += len;
        }
    }
    return r;
}

json::Value serializeSegmentationResult(const SegmentationResult& r) {
    json::Value out = json::Value::object();
    out.set("splittable", json::Value::boolean(r.splittable));
    json::Value words = json::Value::array();
    if (r.splittable) {
        for (const auto& w : r.words) words.push(json::Value::string(w));
    }
    out.set("words", std::move(words));
    return out;
}

}  // namespace

json::Value run_n_queens(const json::Value& input, int repeat, int warmup, std::vector<Int>& ns) {
    return runTimed<QueensInput, QueensResult>(input, repeat, warmup, ns, parseQueensInput, queensBody,
                                                serializeQueensResult);
}

json::Value run_subset_sum_backtracking(const json::Value& input, int repeat, int warmup,
                                         std::vector<Int>& ns) {
    return runTimed<SubsetSumInput, SubsetSumResult>(input, repeat, warmup, ns, parseSubsetSumInput,
                                                      subsetSumBacktrackingBody,
                                                      serializeSubsetSumResult);
}

json::Value run_text_segmentation(const json::Value& input, int repeat, int warmup,
                                   std::vector<Int>& ns) {
    return runTimed<SegmentationInput, SegmentationResult>(
        input, repeat, warmup, ns, parseSegmentationInput, textSegmentationBody,
        serializeSegmentationResult);
}

}  // namespace algo
