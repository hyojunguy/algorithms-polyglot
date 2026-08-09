import java.util.ArrayList;
import java.util.Arrays;
import java.util.HashSet;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Map;
import java.util.Set;
import java.util.function.Function;
import java.util.function.Supplier;

/** n-queens / subset-sum-backtracking / text-segmentation — spec/SCHEMAS.md "backtracking". */
final class Backtracking {
    private Backtracking() {
    }

    // ---------------------------------------------------------------
    // n-queens
    // ---------------------------------------------------------------

    static Prepared prepareNQueens(Object input) {
        int n = Json.asInt(Json.get(Json.asObject(input), "n"));
        Supplier<Object> body = () -> solveNQueens(n);
        Function<Object, Object> toOutput = r -> {
            Object[] res = (Object[]) r;
            Map<String, Object> out = new LinkedHashMap<>();
            out.put("count", (Long) res[0]);
            int[] first = (int[]) res[1];
            out.put("first", first == null ? new ArrayList<>() : Json.intArrayToJson(first));
            return out;
        };
        return new Prepared(body, toOutput);
    }

    private static Object[] solveNQueens(int n) {
        long[] count = {0};
        int[] first = new int[n];
        boolean[] found = {false};
        placeQueen(0, n, 0, 0, 0, new int[n], count, first, found);
        return new Object[]{count[0], found[0] ? first : null};
    }

    // Bitmask DFS: extracting the lowest set bit first tries columns in
    // ascending order, so the first complete assignment found is the
    // lexicographically first solution.
    private static void placeQueen(int row, int n, int usedCols, int usedDiag1, int usedDiag2,
                                    int[] cols, long[] count, int[] first, boolean[] found) {
        if (row == n) {
            count[0]++;
            if (!found[0]) {
                found[0] = true;
                System.arraycopy(cols, 0, first, 0, n);
            }
            return;
        }
        int full = (n == 32) ? -1 : ((1 << n) - 1);
        int available = full & ~(usedCols | usedDiag1 | usedDiag2);
        while (available != 0) {
            int bit = available & (-available);
            available -= bit;
            cols[row] = Integer.numberOfTrailingZeros(bit);
            placeQueen(row + 1, n, usedCols | bit, (usedDiag1 | bit) << 1, (usedDiag2 | bit) >>> 1,
                    cols, count, first, found);
        }
    }

    // ---------------------------------------------------------------
    // subset-sum-backtracking
    // ---------------------------------------------------------------

    static Prepared prepareSubsetSumBacktracking(Object input) {
        Map<String, Object> in = Json.asObject(input);
        long[] a = Json.toLongArray(Json.get(in, "a"));
        long target = Json.asLong(Json.get(in, "target"));
        Supplier<Object> body = () -> solveSubsetSumBacktracking(a, target);
        return new Prepared(body, Backtracking::subsetSumOutput);
    }

    private static int[] solveSubsetSumBacktracking(long[] a, long target) {
        int n = a.length;
        long[] suffixSum = new long[n + 1];
        for (int i = n - 1; i >= 0; i--) {
            suffixSum[i] = suffixSum[i + 1] + a[i];
        }
        int[] chosen = new int[n];
        int[] len = {0};
        boolean ok = backtrack(a, 0, target, suffixSum, chosen, len);
        return ok ? Arrays.copyOf(chosen, len[0]) : null;
    }

    // Prefer including the current (smallest remaining) index whenever a
    // solution using it still exists: since all elements are positive, the
    // resulting index sequence is then provably lexicographically minimal.
    private static boolean backtrack(long[] a, int i, long remaining, long[] suffixSum,
                                      int[] chosen, int[] len) {
        if (remaining == 0) {
            return true;
        }
        if (i == a.length || remaining < 0 || remaining > suffixSum[i]) {
            return false;
        }
        if (a[i] <= remaining) {
            chosen[len[0]++] = i;
            if (backtrack(a, i + 1, remaining - a[i], suffixSum, chosen, len)) {
                return true;
            }
            len[0]--;
        }
        return backtrack(a, i + 1, remaining, suffixSum, chosen, len);
    }

    private static Object subsetSumOutput(Object result) {
        int[] idxs = (int[]) result;
        Map<String, Object> out = new LinkedHashMap<>();
        out.put("exists", idxs != null);
        out.put("subset", idxs == null ? new ArrayList<>() : Json.intArrayToJson(idxs));
        return out;
    }

    // ---------------------------------------------------------------
    // text-segmentation
    // ---------------------------------------------------------------

    static Prepared prepareTextSegmentation(Object input) {
        Map<String, Object> in = Json.asObject(input);
        String text = Json.asString(Json.get(in, "text"));
        List<Object> dictJson = Json.asArray(Json.get(in, "dict"));
        Set<String> dict = new HashSet<>();
        int maxLen = 0;
        for (Object o : dictJson) {
            String w = Json.asString(o);
            dict.add(w);
            maxLen = Math.max(maxLen, w.length());
        }
        int maxLenFinal = maxLen;
        Supplier<Object> body = () -> segment(text, dict, maxLenFinal);
        Function<Object, Object> toOutput = r -> {
            @SuppressWarnings("unchecked")
            List<String> words = (List<String>) r;
            Map<String, Object> out = new LinkedHashMap<>();
            out.put("splittable", words != null);
            out.put("words", words == null ? new ArrayList<>() : new ArrayList<Object>(words));
            return out;
        };
        return new Prepared(body, toOutput);
    }

    // Bottom-up: reachable[i] = suffix text[i:] can be split; at each i the
    // smallest word length that keeps the remainder splittable is recorded,
    // which is exactly the "shortest-first, recursively" tie-break.
    private static List<String> segment(String text, Set<String> dict, int maxLen) {
        int n = text.length();
        boolean[] reachable = new boolean[n + 1];
        int[] chosenLen = new int[n + 1];
        reachable[n] = true;
        for (int i = n - 1; i >= 0; i--) {
            int limit = Math.min(maxLen, n - i);
            for (int len = 1; len <= limit; len++) {
                if (reachable[i + len] && dict.contains(text.substring(i, i + len))) {
                    reachable[i] = true;
                    chosenLen[i] = len;
                    break;
                }
            }
        }
        if (!reachable[0]) {
            return null;
        }
        List<String> words = new ArrayList<>();
        int i = 0;
        while (i < n) {
            int len = chosenLen[i];
            words.add(text.substring(i, i + len));
            i += len;
        }
        return words;
    }
}
