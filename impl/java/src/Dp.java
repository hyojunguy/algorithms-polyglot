import java.util.ArrayList;
import java.util.Arrays;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Map;
import java.util.function.Function;
import java.util.function.Supplier;

/**
 * lis / edit-distance / lcs / matrix-chain / knapsack-01 / subset-sum-dp —
 * spec/SCHEMAS.md "dp".
 */
final class Dp {
    private Dp() {
    }

    // ---------------------------------------------------------------
    // lis — O(n log n): for each i, L[i] = length of the longest strictly
    // increasing subsequence STARTING at i, via a Fenwick max-tree queried
    // right-to-left over inverted value ranks (turns a suffix-max query
    // into a prefix-max query). A left-to-right greedy scan then picks, at
    // each step, the smallest index whose L[i] still matches the remaining
    // length and whose value extends the sequence — which is exactly the
    // lexicographically smallest index sequence among maximum-length LIS.
    // ---------------------------------------------------------------

    static Prepared prepareLis(Object input) {
        long[] a = Json.toLongArray(Json.get(Json.asObject(input), "a"));
        Supplier<Object> body = () -> computeLis(a);
        Function<Object, Object> toOutput = r -> {
            Object[] res = (Object[]) r;
            Map<String, Object> out = new LinkedHashMap<>();
            out.put("length", ((Integer) res[0]).longValue());
            out.put("sequence", Json.longArrayToJson((long[]) res[1]));
            return out;
        };
        return new Prepared(body, toOutput);
    }

    private static Object[] computeLis(long[] a) {
        int n = a.length;
        if (n == 0) {
            return new Object[]{0, new long[0]};
        }
        long[] sortedUnique = a.clone();
        Arrays.sort(sortedUnique);
        int m = 0;
        for (int i = 0; i < n; i++) {
            if (i == 0 || sortedUnique[i] != sortedUnique[m - 1]) {
                sortedUnique[m++] = sortedUnique[i];
            }
        }
        int[] fenwick = new int[m + 1];
        int[] lenFrom = new int[n];
        for (int i = n - 1; i >= 0; i--) {
            int rank = lowerBound(sortedUnique, m, a[i]) + 1;
            int invRank = m - rank + 1;
            int best = fenwickQuery(fenwick, invRank - 1);
            lenFrom[i] = best + 1;
            fenwickUpdate(fenwick, invRank, lenFrom[i], m);
        }
        int maxLen = 0;
        for (int v : lenFrom) {
            maxLen = Math.max(maxLen, v);
        }
        long[] seq = new long[maxLen];
        int remaining = maxLen;
        int idx = 0;
        long lastVal = Long.MIN_VALUE;
        for (int i = 0; i < n && remaining > 0; i++) {
            if (lenFrom[i] == remaining && a[i] > lastVal) {
                seq[idx++] = a[i];
                lastVal = a[i];
                remaining--;
            }
        }
        return new Object[]{maxLen, seq};
    }

    private static int lowerBound(long[] arr, int len, long key) {
        int lo = 0;
        int hi = len;
        while (lo < hi) {
            int mid = (lo + hi) >>> 1;
            if (arr[mid] < key) {
                lo = mid + 1;
            } else {
                hi = mid;
            }
        }
        return lo;
    }

    private static int fenwickQuery(int[] fw, int idx) {
        int best = 0;
        for (; idx > 0; idx -= idx & (-idx)) {
            best = Math.max(best, fw[idx]);
        }
        return best;
    }

    private static void fenwickUpdate(int[] fw, int idx, int val, int m) {
        for (; idx <= m; idx += idx & (-idx)) {
            fw[idx] = Math.max(fw[idx], val);
        }
    }

    // ---------------------------------------------------------------
    // edit-distance — classic Levenshtein DP, O(nm) time, O(m) space.
    // ---------------------------------------------------------------

    static Prepared prepareEditDistance(Object input) {
        Map<String, Object> in = Json.asObject(input);
        String s = Json.asString(Json.get(in, "s"));
        String t = Json.asString(Json.get(in, "t"));
        Supplier<Object> body = () -> (long) editDistance(s, t);
        Function<Object, Object> toOutput = r -> {
            Map<String, Object> out = new LinkedHashMap<>();
            out.put("distance", (Long) r);
            return out;
        };
        return new Prepared(body, toOutput);
    }

    private static int editDistance(String s, String t) {
        int n = s.length();
        int m = t.length();
        int[] prev = new int[m + 1];
        int[] cur = new int[m + 1];
        for (int j = 0; j <= m; j++) {
            prev[j] = j;
        }
        for (int i = 1; i <= n; i++) {
            cur[0] = i;
            char sc = s.charAt(i - 1);
            for (int j = 1; j <= m; j++) {
                int cost = (sc == t.charAt(j - 1)) ? 0 : 1;
                cur[j] = Math.min(Math.min(prev[j] + 1, cur[j - 1] + 1), prev[j - 1] + cost);
            }
            int[] tmp = prev;
            prev = cur;
            cur = tmp;
        }
        return prev[m];
    }

    // ---------------------------------------------------------------
    // lcs — suffix-length table dp[i][j] = LCS length of s[i:], t[j:], then
    // forward-reconstruct the lexicographically smallest LCS string by
    // trying each candidate next character in ascending order, always via
    // its earliest occurrence (which maximizes the remaining suffix and is
    // therefore never worse for feasibility than a later occurrence).
    // ---------------------------------------------------------------

    private static final int ALPHABET = 128;

    static Prepared prepareLcs(Object input) {
        Map<String, Object> in = Json.asObject(input);
        String s = Json.asString(Json.get(in, "s"));
        String t = Json.asString(Json.get(in, "t"));
        Supplier<Object> body = () -> computeLcs(s, t);
        Function<Object, Object> toOutput = r -> {
            Object[] res = (Object[]) r;
            Map<String, Object> out = new LinkedHashMap<>();
            out.put("length", ((Integer) res[0]).longValue());
            out.put("lcs", res[1]);
            return out;
        };
        return new Prepared(body, toOutput);
    }

    private static Object[] computeLcs(String s, String t) {
        int n = s.length();
        int m = t.length();
        int[][] dp = new int[n + 1][m + 1];
        for (int i = n - 1; i >= 0; i--) {
            for (int j = m - 1; j >= 0; j--) {
                dp[i][j] = (s.charAt(i) == t.charAt(j))
                        ? dp[i + 1][j + 1] + 1
                        : Math.max(dp[i + 1][j], dp[i][j + 1]);
            }
        }
        int length = dp[0][0];
        int[][] nextS = buildNextOcc(s, n);
        int[][] nextT = buildNextOcc(t, m);
        StringBuilder sb = new StringBuilder();
        int i = 0;
        int j = 0;
        int remaining = length;
        while (remaining > 0) {
            for (int c = 0; c < ALPHABET; c++) {
                int ip = nextS[i][c];
                if (ip == n) {
                    continue;
                }
                int jp = nextT[j][c];
                if (jp == m) {
                    continue;
                }
                if (dp[ip + 1][jp + 1] == remaining - 1) {
                    sb.append((char) c);
                    i = ip + 1;
                    j = jp + 1;
                    remaining--;
                    break;
                }
            }
        }
        return new Object[]{length, sb.toString()};
    }

    private static int[][] buildNextOcc(String s, int n) {
        int[][] next = new int[n + 1][ALPHABET];
        Arrays.fill(next[n], n);
        for (int i = n - 1; i >= 0; i--) {
            System.arraycopy(next[i + 1], 0, next[i], 0, ALPHABET);
            char c = s.charAt(i);
            if (c < ALPHABET) {
                next[i][c] = i;
            }
        }
        return next;
    }

    // ---------------------------------------------------------------
    // matrix-chain — interval DP, O(n^3); emits the full split table (all
    // i<j subproblems) sorted by (i,j) ascending so the whole optimal
    // parenthesization can be reconstructed, not just the top-level split.
    // ---------------------------------------------------------------

    static Prepared prepareMatrixChain(Object input) {
        long[] dims = Json.toLongArray(Json.get(Json.asObject(input), "dims"));
        Supplier<Object> body = () -> computeMatrixChain(dims);
        Function<Object, Object> toOutput = r -> {
            Object[] res = (Object[]) r;
            @SuppressWarnings("unchecked")
            List<int[]> splits = (List<int[]>) res[1];
            Map<String, Object> out = new LinkedHashMap<>();
            out.put("cost", (Long) res[0]);
            List<Object> sl = new ArrayList<>();
            for (int[] triple : splits) {
                List<Object> t = new ArrayList<>();
                t.add((long) triple[0]);
                t.add((long) triple[1]);
                t.add((long) triple[2]);
                sl.add(t);
            }
            out.put("split", sl);
            return out;
        };
        return new Prepared(body, toOutput);
    }

    private static Object[] computeMatrixChain(long[] dims) {
        int n = dims.length - 1;
        long[][] dp = new long[Math.max(n, 1)][Math.max(n, 1)];
        int[][] splitAt = new int[Math.max(n, 1)][Math.max(n, 1)];
        for (int len = 2; len <= n; len++) {
            for (int i = 0; i + len - 1 < n; i++) {
                int j = i + len - 1;
                long best = Long.MAX_VALUE;
                int bestK = -1;
                for (int k = i; k < j; k++) {
                    long cost = dp[i][k] + dp[k + 1][j] + dims[i] * dims[k + 1] * dims[j + 1];
                    if (cost < best) {
                        best = cost;
                        bestK = k;
                    }
                }
                dp[i][j] = best;
                splitAt[i][j] = bestK;
            }
        }
        long totalCost = n >= 2 ? dp[0][n - 1] : 0L;
        List<int[]> splits = new ArrayList<>();
        for (int i = 0; i < n; i++) {
            for (int j = i + 1; j < n; j++) {
                splits.add(new int[]{i, j, splitAt[i][j]});
            }
        }
        return new Object[]{totalCost, splits};
    }

    // ---------------------------------------------------------------
    // knapsack-01 — suffix DP dpSuffix[i][w] = best value using items i..n-1
    // with capacity w; forward reconstruction prefers including the current
    // item whenever doing so still reaches the known-optimal remaining
    // value, which yields the lexicographically smallest index selection.
    // ---------------------------------------------------------------

    static Prepared prepareKnapsack01(Object input) {
        Map<String, Object> in = Json.asObject(input);
        List<Object> itemsJson = Json.asArray(Json.get(in, "items"));
        int n = itemsJson.size();
        long[] weight = new long[n];
        long[] value = new long[n];
        for (int i = 0; i < n; i++) {
            List<Object> pair = Json.asArray(itemsJson.get(i));
            weight[i] = Json.asLong(pair.get(0));
            value[i] = Json.asLong(pair.get(1));
        }
        long capacity = Json.asLong(Json.get(in, "capacity"));
        Supplier<Object> body = () -> computeKnapsack01(weight, value, capacity);
        Function<Object, Object> toOutput = r -> {
            Object[] res = (Object[]) r;
            Map<String, Object> out = new LinkedHashMap<>();
            out.put("value", (Long) res[0]);
            out.put("chosen", Json.intArrayToJson((int[]) res[1]));
            return out;
        };
        return new Prepared(body, toOutput);
    }

    private static Object[] computeKnapsack01(long[] weight, long[] value, long capacity) {
        int n = weight.length;
        int cap = (int) capacity;
        long[][] dp = new long[n + 1][cap + 1];
        for (int i = n - 1; i >= 0; i--) {
            int w = (int) weight[i];
            for (int c = 0; c <= cap; c++) {
                long skip = dp[i + 1][c];
                long include = (w <= c) ? value[i] + dp[i + 1][c - w] : Long.MIN_VALUE;
                dp[i][c] = Math.max(skip, include);
            }
        }
        long best = dp[0][cap];
        int[] chosen = new int[n];
        int len = 0;
        long remainingCap = cap;
        long remainingVal = best;
        for (int i = 0; i < n && remainingVal > 0; i++) {
            int w = (int) weight[i];
            if (w <= remainingCap && value[i] + dp[i + 1][(int) (remainingCap - w)] == remainingVal) {
                chosen[len++] = i;
                remainingCap -= w;
                remainingVal -= value[i];
            }
        }
        return new Object[]{best, Arrays.copyOf(chosen, len)};
    }

    // ---------------------------------------------------------------
    // subset-sum-dp — suffix boolean DP; reconstruction uses the identical
    // "prefer include" tie-break as subset-sum-backtracking so both
    // algorithms agree byte-for-byte on the same input.
    // ---------------------------------------------------------------

    static Prepared prepareSubsetSumDp(Object input) {
        Map<String, Object> in = Json.asObject(input);
        long[] a = Json.toLongArray(Json.get(in, "a"));
        long target = Json.asLong(Json.get(in, "target"));
        Supplier<Object> body = () -> computeSubsetSumDp(a, target);
        Function<Object, Object> toOutput = r -> {
            int[] idxs = (int[]) r;
            Map<String, Object> out = new LinkedHashMap<>();
            out.put("exists", idxs != null);
            out.put("subset", idxs == null ? new ArrayList<>() : Json.intArrayToJson(idxs));
            return out;
        };
        return new Prepared(body, toOutput);
    }

    private static int[] computeSubsetSumDp(long[] a, long target) {
        int n = a.length;
        if (target < 0) {
            return null;
        }
        int t = (int) target;
        boolean[][] dp = new boolean[n + 1][t + 1];
        dp[n][0] = true;
        for (int i = n - 1; i >= 0; i--) {
            int ai = (int) a[i];
            for (int s = 0; s <= t; s++) {
                boolean skip = dp[i + 1][s];
                boolean include = ai <= s && dp[i + 1][s - ai];
                dp[i][s] = skip || include;
            }
        }
        if (!dp[0][t]) {
            return null;
        }
        int[] chosen = new int[n];
        int len = 0;
        long remaining = target;
        for (int i = 0; i < n && remaining > 0; i++) {
            if (a[i] <= remaining && dp[i + 1][(int) (remaining - a[i])]) {
                chosen[len++] = i;
                remaining -= a[i];
            }
        }
        return Arrays.copyOf(chosen, len);
    }
}
