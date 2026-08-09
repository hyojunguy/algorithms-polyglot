import java.util.ArrayList;
import java.util.Arrays;
import java.util.HashMap;
import java.util.HashSet;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Map;
import java.util.PriorityQueue;
import java.util.Set;
import java.util.function.Function;
import java.util.function.Supplier;

/**
 * Re-authored problems from spec/problem-schemas.md (p-* ids). Each problem
 * gets its own prepare/compute pair, grouped here rather than split into
 * per-technique files since there are only eight of them.
 */
final class Reauthored {
    private Reauthored() {
    }

    // ---------------------------------------------------------------
    // p-tower-shadow — monotonic stack. Pop condition must be strict '<'
    // so equal heights never block each other (spec: "같은 높이는 가리지 못한다").
    // ---------------------------------------------------------------

    static Prepared prepareTowerShadow(Object input) {
        long[] heights = Json.toLongArray(Json.get(Json.asObject(input), "heights"));
        Supplier<Object> body = () -> computeTowerShadow(heights);
        Function<Object, Object> toOutput = r -> {
            int[] blocked = (int[]) r;
            Map<String, Object> out = new LinkedHashMap<>();
            out.put("blocked", Json.intArrayToJson(blocked));
            return out;
        };
        return new Prepared(body, toOutput);
    }

    private static int[] computeTowerShadow(long[] heights) {
        int n = heights.length;
        int[] blocked = new int[n];
        int[] stack = new int[n];
        int sp = 0;
        for (int j = 0; j < n; j++) {
            while (sp > 0 && heights[stack[sp - 1]] < heights[j]) {
                int i = stack[--sp];
                blocked[i] = j - i;
            }
            stack[sp++] = j;
        }
        // Anything left on the stack has no strictly-taller tower to its
        // right; blocked[] is already 0 there by default (never written).
        return blocked;
    }

    // ---------------------------------------------------------------
    // p-ribbon-cut — binary search on the answer. Feasibility (piece count
    // for a candidate length) is monotonically non-increasing in length, so
    // the boolean predicate flips at most once.
    // ---------------------------------------------------------------

    static Prepared prepareRibbonCut(Object input) {
        Map<String, Object> in = Json.asObject(input);
        long[] ribbons = Json.toLongArray(Json.get(in, "ribbons"));
        long pieces = Json.asLong(Json.get(in, "pieces"));
        Supplier<Object> body = () -> computeRibbonCut(ribbons, pieces);
        Function<Object, Object> toOutput = r -> {
            Map<String, Object> out = new LinkedHashMap<>();
            out.put("length", (Long) r);
            return out;
        };
        return new Prepared(body, toOutput);
    }

    private static long computeRibbonCut(long[] ribbons, long pieces) {
        long maxLen = 0;
        for (long r : ribbons) {
            maxLen = Math.max(maxLen, r);
        }
        long lo = 1;
        long hi = maxLen;
        long ans = 0;
        while (lo <= hi) {
            long mid = lo + (hi - lo) / 2;
            if (piecesAtLength(ribbons, mid, pieces) >= pieces) {
                ans = mid;
                lo = mid + 1;
            } else {
                hi = mid - 1;
            }
        }
        return ans;
    }

    private static long piecesAtLength(long[] ribbons, long length, long target) {
        long count = 0;
        for (long r : ribbons) {
            count += r / length;
            if (count >= target) {
                return count;
            }
        }
        return count;
    }

    // ---------------------------------------------------------------
    // p-signal-decay — mergesort-shaped divide & conquer counting. The
    // cross-pair count (left index < right index, left >= 2*right) is
    // computed with its own two-pointer scan BEFORE the merge step proper,
    // because the merge comparator (a > b) cannot also decide a >= 2*b.
    // ---------------------------------------------------------------

    static Prepared prepareSignalDecay(Object input) {
        long[] strength = Json.toLongArray(Json.get(Json.asObject(input), "strength"));
        Supplier<Object> body = () -> computeSignalDecay(strength);
        Function<Object, Object> toOutput = r -> {
            Map<String, Object> out = new LinkedHashMap<>();
            out.put("pairs", (Long) r);
            return out;
        };
        return new Prepared(body, toOutput);
    }

    private static long computeSignalDecay(long[] strengthIn) {
        long[] arr = strengthIn.clone();
        long[] buf = new long[arr.length];
        long[] countHolder = new long[1];
        mergeCountDecay(arr, 0, arr.length, buf, countHolder);
        return countHolder[0];
    }

    private static void mergeCountDecay(long[] arr, int lo, int hi, long[] buf, long[] countHolder) {
        if (hi - lo <= 1) {
            return;
        }
        int mid = lo + (hi - lo) / 2;
        mergeCountDecay(arr, lo, mid, buf, countHolder);
        mergeCountDecay(arr, mid, hi, buf, countHolder);

        // arr[lo,mid) and arr[mid,hi) are each sorted ascending at this
        // point. threshold(b) = 2*arr[b] is non-decreasing as b increases,
        // so the cutoff j (first left index satisfying arr[j] >= threshold)
        // only moves forward across the whole right-side scan.
        int j = lo;
        for (int b = mid; b < hi; b++) {
            long threshold = 2L * arr[b];
            while (j < mid && arr[j] < threshold) {
                j++;
            }
            countHolder[0] += (mid - j);
        }

        int a = lo;
        int b = mid;
        int k = lo;
        while (a < mid && b < hi) {
            buf[k++] = (arr[a] <= arr[b]) ? arr[a++] : arr[b++];
        }
        while (a < mid) {
            buf[k++] = arr[a++];
        }
        while (b < hi) {
            buf[k++] = arr[b++];
        }
        System.arraycopy(buf, lo, arr, lo, hi - lo);
    }

    // ---------------------------------------------------------------
    // p-ledger-merge — iterative union-find (path compression by re-walk,
    // union by rank). find() must not recurse: a chain of links
    // [0,1],[1,2],[2,3],... builds a 50000-deep union chain (see
    // trap-deep-chain) that would blow the call stack under naive
    // recursive path compression.
    // ---------------------------------------------------------------

    static Prepared prepareLedgerMerge(Object input) {
        Map<String, Object> in = Json.asObject(input);
        List<Object> aliasesJson = Json.asArray(Json.get(in, "aliases"));
        int n = aliasesJson.size();
        String[] aliases = new String[n];
        for (int i = 0; i < n; i++) {
            aliases[i] = Json.asString(aliasesJson.get(i));
        }
        List<Object> linksJson = Json.asArray(Json.get(in, "links"));
        int m = linksJson.size();
        int[] linkA = new int[m];
        int[] linkB = new int[m];
        for (int i = 0; i < m; i++) {
            List<Object> pair = Json.asArray(linksJson.get(i));
            linkA[i] = Json.asInt(pair.get(0));
            linkB[i] = Json.asInt(pair.get(1));
        }
        Supplier<Object> body = () -> computeLedgerMerge(aliases, linkA, linkB);
        Function<Object, Object> toOutput = r -> {
            String[][] groups = (String[][]) r;
            List<Object> groupsJson = new ArrayList<>(groups.length);
            for (String[] group : groups) {
                List<Object> g = new ArrayList<>(group.length);
                for (String alias : group) {
                    g.add(alias);
                }
                groupsJson.add(g);
            }
            Map<String, Object> out = new LinkedHashMap<>();
            out.put("groups", groupsJson);
            return out;
        };
        return new Prepared(body, toOutput);
    }

    private static String[][] computeLedgerMerge(String[] aliases, int[] linkA, int[] linkB) {
        int n = aliases.length;
        int[] parent = new int[n];
        int[] rank = new int[n];
        for (int i = 0; i < n; i++) {
            parent[i] = i;
        }
        for (int i = 0; i < linkA.length; i++) {
            unionFind(parent, rank, linkA[i], linkB[i]);
        }

        Map<Integer, List<String>> byRoot = new HashMap<>();
        for (int i = 0; i < n; i++) {
            int root = findRoot(parent, i);
            byRoot.computeIfAbsent(root, k -> new ArrayList<>()).add(aliases[i]);
        }

        List<List<String>> groups = new ArrayList<>(byRoot.values());
        for (List<String> g : groups) {
            g.sort(null);
        }
        groups.sort((x, y) -> x.get(0).compareTo(y.get(0)));

        String[][] result = new String[groups.size()][];
        for (int i = 0; i < groups.size(); i++) {
            result[i] = groups.get(i).toArray(new String[0]);
        }
        return result;
    }

    private static int findRoot(int[] parent, int x) {
        int root = x;
        while (parent[root] != root) {
            root = parent[root];
        }
        while (parent[x] != root) {
            int next = parent[x];
            parent[x] = root;
            x = next;
        }
        return root;
    }

    private static void unionFind(int[] parent, int[] rank, int a, int b) {
        int ra = findRoot(parent, a);
        int rb = findRoot(parent, b);
        if (ra == rb) {
            return;
        }
        if (rank[ra] < rank[rb]) {
            int t = ra;
            ra = rb;
            rb = t;
        }
        parent[rb] = ra;
        if (rank[ra] == rank[rb]) {
            rank[ra]++;
        }
    }

    // ---------------------------------------------------------------
    // p-kiln-schedule — interval-scheduling greedy with a constant
    // cooldown gap. spec/problem-schemas.md defines the tie-break as this
    // exact procedure (not the true lexicographic minimum over chosen
    // index sets — it says so explicitly, with a counterexample: jobs
    // [[7,12],[6,9],[7,12]], cooldown=3 are pairwise exclusive, so the
    // true lex-min single-job answer is [0], but this procedure picks the
    // earliest-finishing job, [1]). The procedure is the source of truth
    // here, not a derived property, so there is nothing to reconstruct
    // beyond running it: sort by (end, start, index) ascending, scan in
    // that order taking a job whenever start >= lastEnd + cooldown, then
    // emit the taken indices in ascending order. Because the scan commits
    // strictly in sorted order, a later pick can never need to land before
    // an earlier commitment — one monotonically advancing lastEnd is
    // sufficient. end/cooldown reach 1e12, so end + cooldown (up to 2e12)
    // needs long, well past int range.
    // ---------------------------------------------------------------

    static Prepared prepareKilnSchedule(Object input) {
        Map<String, Object> in = Json.asObject(input);
        List<Object> jobsJson = Json.asArray(Json.get(in, "jobs"));
        int n = jobsJson.size();
        long[] start = new long[n];
        long[] end = new long[n];
        for (int i = 0; i < n; i++) {
            List<Object> pair = Json.asArray(jobsJson.get(i));
            start[i] = Json.asLong(pair.get(0));
            end[i] = Json.asLong(pair.get(1));
        }
        long cooldown = Json.asLong(Json.get(in, "cooldown"));
        Supplier<Object> body = () -> selectKilnJobs(start, end, cooldown);
        Function<Object, Object> toOutput = r -> {
            int[] chosen = (int[]) r;
            Map<String, Object> out = new LinkedHashMap<>();
            out.put("count", (long) chosen.length);
            out.put("chosen", Json.intArrayToJson(chosen));
            return out;
        };
        return new Prepared(body, toOutput);
    }

    private static int[] selectKilnJobs(long[] start, long[] end, long cooldown) {
        int n = start.length;
        Integer[] order = new Integer[n];
        for (int i = 0; i < n; i++) {
            order[i] = i;
        }
        Arrays.sort(order, (x, y) -> {
            if (end[x] != end[y]) {
                return Long.compare(end[x], end[y]);
            }
            if (start[x] != start[y]) {
                return Long.compare(start[x], start[y]);
            }
            return Integer.compare(x, y);
        });

        List<Integer> chosen = new ArrayList<>();
        long lastEnd = 0;
        boolean any = false;
        for (int idx : order) {
            if (!any || start[idx] >= lastEnd + cooldown) {
                chosen.add(idx);
                lastEnd = end[idx];
                any = true;
            }
        }
        chosen.sort(null);
        int[] r = new int[chosen.size()];
        for (int i = 0; i < r.length; i++) {
            r[i] = chosen.get(i);
        }
        return r;
    }

    // ---------------------------------------------------------------
    // p-warehouse-pack — group knapsack (at most one item per category).
    // Value is computed with the "prev snapshot per category" technique
    // from problem.md. The lexicographically-smallest-index tie-break
    // requires the same suffix-DP forward-reconstruction fix already
    // applied to knapsack-01 in this repo (Dp.java): reconstruct forward
    // in original index order, preferring inclusion whenever an optimal
    // completion still exists, rather than reconstructing backward with
    // "prefer exclusion" (which does not yield the lexicographically
    // smallest set). Because a category can recur at arbitrary later
    // indices, the "does including item i still work" check needs the
    // best value of the remaining items with item i's category (and every
    // category already used so far) excluded entirely — recomputed via
    // the same group-DP helper restricted to the relevant suffix.
    //
    // Per spec/problem-schemas.md's "사전순 최소가 길이가 다른 후보를 비교할
    // 때" rule, a shorter optimal selection that is a strict prefix of a
    // longer optimal one is NOT preferred — the longer one wins (a free
    // index, costing nothing, is always taken). The loop below must NOT
    // stop as soon as remainingTarget hits 0: it keeps scanning every
    // index and keeps testing "does including i still leave a completion
    // equal to remainingTarget" even at remainingTarget == 0, so a
    // zero-value item in an unused category with spare capacity still
    // gets picked up (verified against vectors/p-warehouse-pack/edge-zero-value).
    // ---------------------------------------------------------------

    static Prepared prepareWarehousePack(Object input) {
        Map<String, Object> in = Json.asObject(input);
        List<Object> itemsJson = Json.asArray(Json.get(in, "items"));
        int n = itemsJson.size();
        long[] weight = new long[n];
        long[] value = new long[n];
        int[] category = new int[n];
        for (int i = 0; i < n; i++) {
            List<Object> triple = Json.asArray(itemsJson.get(i));
            weight[i] = Json.asLong(triple.get(0));
            value[i] = Json.asLong(triple.get(1));
            category[i] = Json.asInt(triple.get(2));
        }
        int capacity = Json.asInt(Json.get(in, "capacity"));
        Supplier<Object> body = () -> computeWarehousePack(weight, value, category, capacity);
        Function<Object, Object> toOutput = r -> {
            Object[] res = (Object[]) r;
            Map<String, Object> out = new LinkedHashMap<>();
            out.put("value", (Long) res[0]);
            out.put("chosen", Json.intArrayToJson((int[]) res[1]));
            return out;
        };
        return new Prepared(body, toOutput);
    }

    private static Object[] computeWarehousePack(long[] weight, long[] value, int[] category, int capacity) {
        int n = weight.length;
        long[] full = groupKnapsackValue(weight, value, category, 0, n, capacity, null);
        long best = full[capacity];

        List<Integer> chosen = new ArrayList<>();
        Set<Integer> usedCategories = new HashSet<>();
        int remainingCap = capacity;
        long remainingTarget = best;
        for (int i = 0; i < n; i++) {
            if (usedCategories.contains(category[i])) {
                continue;
            }
            int w = (int) weight[i];
            if (w > remainingCap) {
                continue;
            }
            Set<Integer> exclusion = new HashSet<>(usedCategories);
            exclusion.add(category[i]);
            long[] suf = groupKnapsackValue(weight, value, category, i + 1, n, remainingCap - w, exclusion);
            if (value[i] + suf[remainingCap - w] == remainingTarget) {
                chosen.add(i);
                usedCategories.add(category[i]);
                remainingCap -= w;
                remainingTarget -= value[i];
            }
        }
        int[] result = new int[chosen.size()];
        for (int i = 0; i < result.length; i++) {
            result[i] = chosen.get(i);
        }
        return new Object[]{best, result};
    }

    /**
     * Group knapsack over items[lo, hi): at most one item per category,
     * capacities 0..cap. Categories in {@code excluded} are treated as
     * entirely unavailable. Returns a dp array of size cap+1.
     */
    private static long[] groupKnapsackValue(long[] weight, long[] value, int[] category,
            int lo, int hi, int cap, Set<Integer> excluded) {
        long[] dp = new long[cap + 1];
        Map<Integer, List<Integer>> groups = new LinkedHashMap<>();
        for (int i = lo; i < hi; i++) {
            if (excluded != null && excluded.contains(category[i])) {
                continue;
            }
            groups.computeIfAbsent(category[i], k -> new ArrayList<>()).add(i);
        }
        for (List<Integer> group : groups.values()) {
            long[] prev = dp.clone();
            for (int idx : group) {
                int w = (int) weight[idx];
                if (w > cap) {
                    continue;
                }
                for (int c = cap; c >= w; c--) {
                    long candidate = value[idx] + prev[c - w];
                    if (candidate > dp[c]) {
                        dp[c] = candidate;
                    }
                }
            }
        }
        return dp;
    }

    // ---------------------------------------------------------------
    // p-transfer-fare — state-expanded Dijkstra. Plain "distance to node"
    // Dijkstra breaks because the cheapest arrival at a station can be
    // more expensive overall (its line forces a transfer fee later) than a
    // costlier arrival that happens to continue on the same line. Expand
    // the vertex to (station, line just ridden) so a state's distance
    // determines its future again. The start state's "line" is a sentinel
    // one past every real (compacted) line code, so the first ride is
    // always transfer-free. Edges are undirected, so both directions are
    // added to the adjacency lists.
    // ---------------------------------------------------------------

    static Prepared prepareTransferFare(Object input) {
        Map<String, Object> in = Json.asObject(input);
        int n = Json.asInt(Json.get(in, "n"));
        List<Object> edgesJson = Json.asArray(Json.get(in, "edges"));
        int m = edgesJson.size();
        int[] eu = new int[m];
        int[] ev = new int[m];
        long[] eline = new long[m];
        long[] ecost = new long[m];
        for (int i = 0; i < m; i++) {
            List<Object> e = Json.asArray(edgesJson.get(i));
            eu[i] = Json.asInt(e.get(0));
            ev[i] = Json.asInt(e.get(1));
            eline[i] = Json.asLong(e.get(2));
            ecost[i] = Json.asLong(e.get(3));
        }
        long transfer = Json.asLong(Json.get(in, "transfer"));
        int source = Json.asInt(Json.get(in, "source"));
        int target = Json.asInt(Json.get(in, "target"));
        Supplier<Object> body = () -> computeTransferFare(n, eu, ev, eline, ecost, transfer, source, target);
        Function<Object, Object> toOutput = r -> {
            Map<String, Object> out = new LinkedHashMap<>();
            out.put("cost", (Long) r);
            return out;
        };
        return new Prepared(body, toOutput);
    }

    private static long computeTransferFare(int n, int[] eu, int[] ev, long[] eline, long[] ecost,
            long transfer, int source, int target) {
        int m = eu.length;
        Map<Long, Integer> lineCode = new HashMap<>();
        int[] code = new int[m];
        for (int i = 0; i < m; i++) {
            code[i] = lineCode.computeIfAbsent(eline[i], k -> lineCode.size());
        }
        int numLines = lineCode.size();
        int startCode = numLines;
        long codeSpan = numLines + 1L;

        List<List<int[]>> adj = new ArrayList<>(n);
        for (int i = 0; i < n; i++) {
            adj.add(new ArrayList<>());
        }
        for (int i = 0; i < m; i++) {
            int c = code[i];
            int cost = (int) ecost[i];
            adj.get(eu[i]).add(new int[]{ev[i], c, cost});
            adj.get(ev[i]).add(new int[]{eu[i], c, cost});
        }

        if (source == target) {
            return 0L;
        }

        Map<Long, Long> dist = new HashMap<>();
        PriorityQueue<long[]> pq = new PriorityQueue<>((a, b) -> Long.compare(a[0], b[0]));
        long startKey = (long) source * codeSpan + startCode;
        dist.put(startKey, 0L);
        pq.add(new long[]{0L, source, startCode});

        while (!pq.isEmpty()) {
            long[] cur = pq.poll();
            long d = cur[0];
            int node = (int) cur[1];
            int curCode = (int) cur[2];
            long key = (long) node * codeSpan + curCode;
            Long best = dist.get(key);
            if (best == null || d > best) {
                continue;
            }
            if (node == target) {
                return d;
            }
            for (int[] e : adj.get(node)) {
                int neighbor = e[0];
                int edgeCode = e[1];
                long cost = e[2];
                long transferCost = (curCode == startCode || curCode == edgeCode) ? 0L : transfer;
                long nd = d + cost + transferCost;
                long nkey = (long) neighbor * codeSpan + edgeCode;
                Long known = dist.get(nkey);
                if (known == null || nd < known) {
                    dist.put(nkey, nd);
                    pq.add(new long[]{nd, neighbor, edgeCode});
                }
            }
        }
        return -1L;
    }

    // ---------------------------------------------------------------
    // p-typeset-lines — suffix DP, defined from the end so "is this line
    // last" is known at the moment its cost is charged (rather than
    // discovered only after a partition is complete). Ties in best[i]
    // favor the smallest split point j: iterating j ascending and only
    // updating on a STRICT improvement means the first (smallest) j to
    // reach the minimum is the one that survives, which is exactly what
    // makes the reconstructed breaks sequence lexicographically smallest
    // (breaks[k+1] is chosen to be as small as possible at each step, and
    // since the partition is an ordered chain over word positions — not a
    // combinatorial selection where "smallest index" and "temporal/scan
    // order" can diverge — this local greedy is globally correct here).
    // slack^3 reaches 1e12 and the total cost sums over up to n lines, so
    // everything is long.
    // ---------------------------------------------------------------

    static Prepared prepareTypesetLines(Object input) {
        Map<String, Object> in = Json.asObject(input);
        long[] widths = Json.toLongArray(Json.get(in, "widths"));
        long lineWidth = Json.asLong(Json.get(in, "line_width"));
        Supplier<Object> body = () -> computeTypesetLines(widths, lineWidth);
        Function<Object, Object> toOutput = r -> {
            Object[] res = (Object[]) r;
            Map<String, Object> out = new LinkedHashMap<>();
            out.put("cost", (Long) res[0]);
            out.put("breaks", Json.intArrayToJson((int[]) res[1]));
            return out;
        };
        return new Prepared(body, toOutput);
    }

    private static Object[] computeTypesetLines(long[] widths, long lineWidth) {
        int n = widths.length;
        if (n == 0) {
            return new Object[]{0L, new int[0]};
        }
        long[] prefix = new long[n + 1];
        for (int i = 0; i < n; i++) {
            prefix[i + 1] = prefix[i] + widths[i];
        }

        long[] best = new long[n + 1];
        int[] nextBreak = new int[n + 1];
        best[n] = 0L;
        for (int i = n - 1; i >= 0; i--) {
            best[i] = Long.MAX_VALUE;
            for (int j = i + 1; j <= n; j++) {
                long usedWidth = (prefix[j] - prefix[i]) + (j - i - 1);
                if (usedWidth > lineWidth) {
                    break;
                }
                long slack = lineWidth - usedWidth;
                long lineCost = (j == n) ? 0L : slack * slack * slack;
                long candidate = lineCost + best[j];
                if (candidate < best[i]) {
                    best[i] = candidate;
                    nextBreak[i] = j;
                }
            }
        }

        List<Integer> breaksList = new ArrayList<>();
        int i = 0;
        while (i < n) {
            breaksList.add(i);
            i = nextBreak[i];
        }
        int[] breaks = new int[breaksList.size()];
        for (int k = 0; k < breaks.length; k++) {
            breaks[k] = breaksList.get(k);
        }
        return new Object[]{best[0], breaks};
    }
}
