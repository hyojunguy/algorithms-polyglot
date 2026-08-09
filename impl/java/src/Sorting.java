import java.util.LinkedHashMap;
import java.util.Map;
import java.util.function.Function;
import java.util.function.Supplier;

/** mergesort / quicksort — spec/SCHEMAS.md "sorting". */
final class Sorting {
    private Sorting() {
    }

    private static final int INSERTION_THRESHOLD = 16;

    static Prepared prepareMergesort(Object input) {
        long[] a = Json.toLongArray(Json.get(Json.asObject(input), "a"));
        Supplier<Object> body = () -> {
            long[] copy = a.clone();
            mergeSort(copy, new long[copy.length], 0, copy.length - 1);
            return copy;
        };
        return new Prepared(body, Sorting::sortedOutput);
    }

    private static void mergeSort(long[] a, long[] tmp, int lo, int hi) {
        if (lo >= hi) {
            return;
        }
        int mid = lo + (hi - lo) / 2;
        mergeSort(a, tmp, lo, mid);
        mergeSort(a, tmp, mid + 1, hi);
        merge(a, tmp, lo, mid, hi);
    }

    private static void merge(long[] a, long[] tmp, int lo, int mid, int hi) {
        int i = lo;
        int j = mid + 1;
        int k = lo;
        while (i <= mid && j <= hi) {
            tmp[k++] = (a[i] <= a[j]) ? a[i++] : a[j++];
        }
        while (i <= mid) {
            tmp[k++] = a[i++];
        }
        while (j <= hi) {
            tmp[k++] = a[j++];
        }
        System.arraycopy(tmp, lo, a, lo, hi - lo + 1);
    }

    static Prepared prepareQuicksort(Object input) {
        long[] a = Json.toLongArray(Json.get(Json.asObject(input), "a"));
        Supplier<Object> body = () -> {
            long[] copy = a.clone();
            quickSort(copy, 0, copy.length - 1);
            return copy;
        };
        return new Prepared(body, Sorting::sortedOutput);
    }

    // Median-of-3 pivot; insertion sort below INSERTION_THRESHOLD; always
    // recurse on the smaller partition and loop on the larger one, which
    // bounds recursion depth to O(log n) regardless of pivot behavior.
    private static void quickSort(long[] a, int lo, int hi) {
        while (lo < hi) {
            if (hi - lo + 1 <= INSERTION_THRESHOLD) {
                insertionSort(a, lo, hi);
                return;
            }
            int pivotIdx = medianOfThreeIndex(a, lo, hi);
            int p = partition(a, lo, hi, pivotIdx);
            if (p - lo < hi - p) {
                quickSort(a, lo, p - 1);
                lo = p + 1;
            } else {
                quickSort(a, p + 1, hi);
                hi = p - 1;
            }
        }
    }

    private static int medianOfThreeIndex(long[] a, int lo, int hi) {
        int mid = lo + (hi - lo) / 2;
        if (a[mid] < a[lo]) {
            swap(a, lo, mid);
        }
        if (a[hi] < a[lo]) {
            swap(a, lo, hi);
        }
        if (a[hi] < a[mid]) {
            swap(a, mid, hi);
        }
        return mid;
    }

    private static int partition(long[] a, int lo, int hi, int pivotIdx) {
        long pivotVal = a[pivotIdx];
        swap(a, pivotIdx, hi);
        int store = lo;
        for (int k = lo; k < hi; k++) {
            if (a[k] < pivotVal) {
                swap(a, k, store);
                store++;
            }
        }
        swap(a, store, hi);
        return store;
    }

    private static void insertionSort(long[] a, int lo, int hi) {
        for (int i = lo + 1; i <= hi; i++) {
            long key = a[i];
            int j = i - 1;
            while (j >= lo && a[j] > key) {
                a[j + 1] = a[j];
                j--;
            }
            a[j + 1] = key;
        }
    }

    private static void swap(long[] a, int i, int j) {
        long t = a[i];
        a[i] = a[j];
        a[j] = t;
    }

    private static Object sortedOutput(Object result) {
        long[] sorted = (long[]) result;
        Map<String, Object> out = new LinkedHashMap<>();
        out.put("sorted", Json.longArrayToJson(sorted));
        return out;
    }
}
