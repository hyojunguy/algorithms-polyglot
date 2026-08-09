import java.math.BigInteger;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Map;
import java.util.PriorityQueue;
import java.util.function.Function;
import java.util.function.Supplier;

/** huffman / interval-scheduling / fractional-knapsack — spec/SCHEMAS.md "greedy". */
final class Greedy {
    private Greedy() {
    }

    // ---------------------------------------------------------------
    // huffman — min-heap merge; only code LENGTHS are emitted (per
    // SCHEMAS.md the length multiset is tree-shape independent), computed
    // via an explicit-stack depth pass from the merge tree's root.
    // ---------------------------------------------------------------

    static Prepared prepareHuffman(Object input) {
        List<Object> freqJson = Json.asArray(Json.get(Json.asObject(input), "freq"));
        int n = freqJson.size();
        long[] symbols = new long[n];
        long[] counts = new long[n];
        for (int i = 0; i < n; i++) {
            List<Object> pair = Json.asArray(freqJson.get(i));
            symbols[i] = Json.asLong(pair.get(0));
            counts[i] = Json.asLong(pair.get(1));
        }
        Supplier<Object> body = () -> computeHuffman(symbols, counts);
        Function<Object, Object> toOutput = r -> {
            Object[] res = (Object[]) r;
            long[][] lengths = (long[][]) res[1];
            Map<String, Object> out = new LinkedHashMap<>();
            out.put("total_bits", (Long) res[0]);
            List<Object> ll = new ArrayList<>();
            for (long[] pair : lengths) {
                List<Object> p = new ArrayList<>();
                p.add(pair[0]);
                p.add(pair[1]);
                ll.add(p);
            }
            out.put("lengths", ll);
            return out;
        };
        return new Prepared(body, toOutput);
    }

    private static Object[] computeHuffman(long[] symbols, long[] counts) {
        int n = symbols.length;
        if (n == 1) {
            return new Object[]{counts[0], new long[][]{{symbols[0], 1L}}};
        }
        int total = 2 * n - 1;
        long[] freq = new long[total];
        int[] left = new int[total];
        int[] right = new int[total];
        long[] seqOf = new long[total];
        Arrays.fill(left, -1);
        Arrays.fill(right, -1);
        for (int i = 0; i < n; i++) {
            freq[i] = counts[i];
            seqOf[i] = i;
        }
        PriorityQueue<Integer> pq = new PriorityQueue<>((x, y) -> {
            if (freq[x] != freq[y]) {
                return Long.compare(freq[x], freq[y]);
            }
            return Long.compare(seqOf[x], seqOf[y]);
        });
        for (int i = 0; i < n; i++) {
            pq.add(i);
        }
        int nextIdx = n;
        long seqCounter = n;
        while (pq.size() > 1) {
            int a = pq.poll();
            int b = pq.poll();
            int node = nextIdx++;
            freq[node] = freq[a] + freq[b];
            left[node] = a;
            right[node] = b;
            seqOf[node] = seqCounter++;
            pq.add(node);
        }
        int root = pq.poll();
        long[] depth = new long[total];
        int[] stack = new int[total];
        int sp = 0;
        stack[sp++] = root;
        while (sp > 0) {
            int u = stack[--sp];
            if (left[u] == -1) {
                continue;
            }
            depth[left[u]] = depth[u] + 1;
            depth[right[u]] = depth[u] + 1;
            stack[sp++] = left[u];
            stack[sp++] = right[u];
        }
        long totalBits = 0;
        long[][] symLen = new long[n][2];
        for (int i = 0; i < n; i++) {
            symLen[i][0] = symbols[i];
            symLen[i][1] = depth[i];
            totalBits += counts[i] * depth[i];
        }
        Arrays.sort(symLen, (x, y) -> Long.compare(x[0], y[0]));
        return new Object[]{totalBits, symLen};
    }

    // ---------------------------------------------------------------
    // interval-scheduling — sort by (end, start, index) ascending, greedily
    // take non-overlapping intervals, then emit chosen indices ascending.
    // ---------------------------------------------------------------

    static Prepared prepareIntervalScheduling(Object input) {
        List<Object> intervalsJson = Json.asArray(Json.get(Json.asObject(input), "intervals"));
        int n = intervalsJson.size();
        long[] start = new long[n];
        long[] end = new long[n];
        for (int i = 0; i < n; i++) {
            List<Object> pair = Json.asArray(intervalsJson.get(i));
            start[i] = Json.asLong(pair.get(0));
            end[i] = Json.asLong(pair.get(1));
        }
        Supplier<Object> body = () -> selectIntervals(start, end);
        Function<Object, Object> toOutput = r -> {
            int[] chosen = (int[]) r;
            Map<String, Object> out = new LinkedHashMap<>();
            out.put("count", (long) chosen.length);
            out.put("chosen", Json.intArrayToJson(chosen));
            return out;
        };
        return new Prepared(body, toOutput);
    }

    private static int[] selectIntervals(long[] start, long[] end) {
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
        long lastEnd = Long.MIN_VALUE;
        boolean any = false;
        for (int idx : order) {
            if (!any || start[idx] >= lastEnd) {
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
    // fractional-knapsack — sort by value/weight ratio descending (compared
    // via cross-multiplication, no floats); the value contributed by the
    // one partially-taken item is computed with BigInteger to avoid 64-bit
    // overflow from the value*capacity*1000 triple product.
    // ---------------------------------------------------------------

    static Prepared prepareFractionalKnapsack(Object input) {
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
        Supplier<Object> body = () -> fractionalKnapsack(weight, value, capacity);
        Function<Object, Object> toOutput = r -> {
            Map<String, Object> out = new LinkedHashMap<>();
            out.put("value_x1000", (Long) r);
            return out;
        };
        return new Prepared(body, toOutput);
    }

    private static long fractionalKnapsack(long[] weight, long[] value, long capacity) {
        int n = weight.length;
        Integer[] order = new Integer[n];
        for (int i = 0; i < n; i++) {
            order[i] = i;
        }
        Arrays.sort(order, (x, y) -> {
            BigInteger lhs = BigInteger.valueOf(value[x]).multiply(BigInteger.valueOf(weight[y]));
            BigInteger rhs = BigInteger.valueOf(value[y]).multiply(BigInteger.valueOf(weight[x]));
            return rhs.compareTo(lhs);
        });
        long remaining = capacity;
        long totalX1000 = 0;
        for (int idx : order) {
            if (weight[idx] <= remaining) {
                totalX1000 += value[idx] * 1000L;
                remaining -= weight[idx];
            } else if (remaining > 0) {
                BigInteger num = BigInteger.valueOf(value[idx])
                        .multiply(BigInteger.valueOf(remaining))
                        .multiply(BigInteger.valueOf(1000L));
                totalX1000 += num.divide(BigInteger.valueOf(weight[idx])).longValueExact();
                remaining = 0;
            }
        }
        return totalX1000;
    }
}
