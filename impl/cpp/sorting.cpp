// mergesort / quicksort -- spec/SCHEMAS.md "sorting"
#include <algorithm>
#include <vector>

#include "common.hpp"

namespace algo {
namespace {

struct SortInput {
    std::vector<Int> a;
};

struct SortResult {
    std::vector<Int> sorted;
};

using Iter = std::vector<Int>::iterator;

SortInput parseSortInput(const json::Value& input) {
    SortInput in;
    in.a = parseIntArray(input.at("a"));
    return in;
}

json::Value serializeSortResult(const SortResult& r) {
    json::Value out = json::Value::object();
    json::Value arr = json::Value::array();
    for (const Int v : r.sorted) arr.push(json::Value::integer(v));
    out.set("sorted", std::move(arr));
    return out;
}

// Top-down mergesort with a single reused scratch buffer, expressed with
// std::merge/std::copy rather than a hand-rolled merge loop.
void mergeSortImpl(Iter first, Iter last, std::vector<Int>& scratch) {
    const auto n = last - first;
    if (n <= 1) return;
    const Iter mid = first + n / 2;
    mergeSortImpl(first, mid, scratch);
    mergeSortImpl(mid, last, scratch);
    std::merge(first, mid, mid, last, scratch.begin());
    std::copy_n(scratch.begin(), n, first);
}

SortResult mergesortBody(const SortInput& in) {
    SortResult r;
    r.sorted = in.a;  // copy is part of the timed region per spec
    std::vector<Int> scratch(r.sorted.size());
    mergeSortImpl(r.sorted.begin(), r.sorted.end(), scratch);
    return r;
}

constexpr std::ptrdiff_t kInsertionThreshold = 16;

void insertionSortRange(Iter first, Iter last) {
    if (last - first < 2) return;  // avoid forming first+1 past an empty range
    for (Iter i = first + 1; i < last; ++i) {
        const Int key = *i;
        Iter j = i;
        while (j > first && *(j - 1) > key) {
            *j = *(j - 1);
            --j;
        }
        *j = key;
    }
}

// Sorts {*lo, *mid, *(last-1)} into place and returns the iterator holding
// the median of the three -- the median-of-3 pivot choice the spec asks for.
Iter medianOfThreePivot(Iter first, Iter last) {
    const Iter lo = first;
    const Iter hi = last - 1;
    const Iter mid = first + (hi - lo) / 2;
    if (*mid < *lo) std::iter_swap(mid, lo);
    if (*hi < *lo) std::iter_swap(hi, lo);
    if (*hi < *mid) std::iter_swap(hi, mid);
    return mid;
}

// Lomuto partition around a median-of-3 pivot, insertion sort below the
// threshold, and recursion only on the smaller side (looping on the larger
// one) so stack depth stays O(log n) regardless of adversarial input --
// the "avoid worst-case O(n^2)" note in SCHEMAS.md is about the pivot,
// this loop-on-larger trick is what keeps the recursion itself bounded.
void quicksortRange(Iter first, Iter last) {
    while (last - first > kInsertionThreshold) {
        const Iter pivotIt = medianOfThreePivot(first, last);
        const Int pivot = *pivotIt;
        std::iter_swap(pivotIt, last - 1);
        Iter store = first;
        for (Iter it = first; it < last - 1; ++it) {
            if (*it < pivot) {
                std::iter_swap(it, store);
                ++store;
            }
        }
        std::iter_swap(store, last - 1);
        if (store - first < last - store) {
            quicksortRange(first, store);
            first = store + 1;
        } else {
            quicksortRange(store + 1, last);
            last = store;
        }
    }
    insertionSortRange(first, last);
}

SortResult quicksortBody(const SortInput& in) {
    SortResult r;
    r.sorted = in.a;
    quicksortRange(r.sorted.begin(), r.sorted.end());
    return r;
}

}  // namespace

json::Value run_mergesort(const json::Value& input, int repeat, int warmup, std::vector<Int>& ns) {
    return runTimed<SortInput, SortResult>(input, repeat, warmup, ns, parseSortInput, mergesortBody,
                                            serializeSortResult);
}

json::Value run_quicksort(const json::Value& input, int repeat, int warmup, std::vector<Int>& ns) {
    return runTimed<SortInput, SortResult>(input, repeat, warmup, ns, parseSortInput, quicksortBody,
                                            serializeSortResult);
}

}  // namespace algo
