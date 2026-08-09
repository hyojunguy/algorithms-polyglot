package main

import (
	"encoding/json"
	"time"
)

// SCHEMAS.md: "잰다: 정렬 함수 호출 전체 (입력 배열 복사 포함)" -- the copy of
// the parsed input array into a fresh working slice is inside the timed
// window, both so repeated --repeat iterations each sort a pristine copy and
// because the contract says so explicitly.

func prepareMergesort(raw json.RawMessage) (preparedRun, error) {
	in, err := parseIntArray(raw)
	if err != nil {
		return nil, err
	}
	return func() (int64, any) {
		start := time.Now()
		a := make([]int64, len(in.A))
		copy(a, in.A)
		buf := make([]int64, len(a))
		mergesortRange(a, buf, 0, len(a))
		ns := time.Since(start).Nanoseconds()
		return ns, map[string]any{"sorted": a}
	}, nil
}

func mergesortRange(a, buf []int64, lo, hi int) {
	if hi-lo < 2 {
		return
	}
	mid := lo + (hi-lo)/2
	mergesortRange(a, buf, lo, mid)
	mergesortRange(a, buf, mid, hi)
	i, j, k := lo, mid, lo
	for i < mid && j < hi {
		if a[i] <= a[j] {
			buf[k] = a[i]
			i++
		} else {
			buf[k] = a[j]
			j++
		}
		k++
	}
	for i < mid {
		buf[k] = a[i]
		i++
		k++
	}
	for j < hi {
		buf[k] = a[j]
		j++
		k++
	}
	copy(a[lo:hi], buf[lo:hi])
}

func prepareQuicksort(raw json.RawMessage) (preparedRun, error) {
	in, err := parseIntArray(raw)
	if err != nil {
		return nil, err
	}
	return func() (int64, any) {
		start := time.Now()
		a := make([]int64, len(in.A))
		copy(a, in.A)
		quicksortRange(a, 0, len(a)-1)
		ns := time.Since(start).Nanoseconds()
		return ns, map[string]any{"sorted": a}
	}, nil
}

// qsInsertionThreshold: subarrays this small or smaller fall back to
// insertion sort, both because it is faster in practice below this size and
// because it sidesteps median-of-3's need for at least 3 distinct positions.
const qsInsertionThreshold = 16

// quicksortRange always recurses into the smaller partition and loops on the
// larger one (classic tail-call-to-iteration conversion), bounding stack
// depth to O(log n) regardless of input order.
func quicksortRange(a []int64, lo, hi int) {
	for hi-lo+1 > qsInsertionThreshold {
		p := partitionMedianOfThree(a, lo, hi)
		if p-lo < hi-p {
			quicksortRange(a, lo, p-1)
			lo = p + 1
		} else {
			quicksortRange(a, p+1, hi)
			hi = p - 1
		}
	}
	insertionSort(a, lo, hi)
}

// partitionMedianOfThree picks the median of a[lo], a[mid], a[hi] as pivot
// (guards against O(n^2) on already-sorted or reverse-sorted input, which a
// fixed-position pivot would not) and Hoare-partitions around it.
func partitionMedianOfThree(a []int64, lo, hi int) int {
	mid := lo + (hi-lo)/2
	if a[mid] < a[lo] {
		a[mid], a[lo] = a[lo], a[mid]
	}
	if a[hi] < a[lo] {
		a[hi], a[lo] = a[lo], a[hi]
	}
	if a[hi] < a[mid] {
		a[hi], a[mid] = a[mid], a[hi]
	}
	// a[lo] <= a[mid] <= a[hi] now; stash the pivot at hi-1 so a[lo] and
	// a[hi] act as sentinels bounding the scan below.
	a[mid], a[hi-1] = a[hi-1], a[mid]
	pivot := a[hi-1]
	i, j := lo, hi-1
	for {
		for {
			i++
			if a[i] >= pivot {
				break
			}
		}
		for {
			j--
			if a[j] <= pivot {
				break
			}
		}
		if i >= j {
			break
		}
		a[i], a[j] = a[j], a[i]
	}
	a[hi-1], a[i] = a[i], a[hi-1]
	return i
}

func insertionSort(a []int64, lo, hi int) {
	for i := lo + 1; i <= hi; i++ {
		v := a[i]
		j := i - 1
		for j >= lo && a[j] > v {
			a[j+1] = a[j]
			j--
		}
		a[j+1] = v
	}
}
