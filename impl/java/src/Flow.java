import java.util.Arrays;
import java.util.LinkedHashMap;
import java.util.Map;
import java.util.function.Function;
import java.util.function.Supplier;

/** edmonds-karp — spec/SCHEMAS.md "flow". */
final class Flow {
    private Flow() {
    }

    static Prepared prepareEdmondsKarp(Object input) {
        Map<String, Object> in = Json.asObject(input);
        Map<String, Object> graphJson = Json.asObject(Json.get(in, "graph"));
        int n = Graph.readN(graphJson);
        long[][] edges = Graph.readEdges(graphJson);
        int source = Json.asInt(Json.get(in, "source"));
        int sink = Json.asInt(Json.get(in, "sink"));
        Supplier<Object> body = () -> edmondsKarp(n, edges, source, sink);
        Function<Object, Object> toOutput = r -> {
            Object[] res = (Object[]) r;
            Map<String, Object> out = new LinkedHashMap<>();
            out.put("max_flow", (Long) res[0]);
            out.put("min_cut", Json.intArrayToJson((int[]) res[1]));
            return out;
        };
        return new Prepared(body, toOutput);
    }

    // Residual graph as a linked-list adjacency (head[] + next[]) over a
    // paired forward/backward edge array; reverse of edge index e is e^1.
    private static Object[] edmondsKarp(int n, long[][] edges, int source, int sink) {
        int m = edges.length;
        int[] to = new int[2 * m];
        long[] cap = new long[2 * m];
        int[] head = new int[n];
        int[] nextEdge = new int[2 * m];
        Arrays.fill(head, -1);
        int ecnt = 0;
        for (long[] e : edges) {
            int u = (int) e[0];
            int v = (int) e[1];
            long w = e[2];
            to[ecnt] = v;
            cap[ecnt] = w;
            nextEdge[ecnt] = head[u];
            head[u] = ecnt;
            ecnt++;
            to[ecnt] = u;
            cap[ecnt] = 0;
            nextEdge[ecnt] = head[v];
            head[v] = ecnt;
            ecnt++;
        }

        long maxFlow = 0;
        int[] parentEdge = new int[n];
        int[] queue = new int[n];
        while (true) {
            Arrays.fill(parentEdge, -2);
            parentEdge[source] = -1;
            int qh = 0;
            int qt = 0;
            queue[qt++] = source;
            while (qh < qt) {
                int u = queue[qh++];
                if (u == sink) {
                    break;
                }
                for (int e = head[u]; e != -1; e = nextEdge[e]) {
                    int v = to[e];
                    if (cap[e] > 0 && parentEdge[v] == -2) {
                        parentEdge[v] = e;
                        queue[qt++] = v;
                    }
                }
            }
            if (parentEdge[sink] == -2) {
                break;
            }
            long bottleneck = Long.MAX_VALUE;
            for (int v = sink; v != source; ) {
                int e = parentEdge[v];
                bottleneck = Math.min(bottleneck, cap[e]);
                v = to[e ^ 1];
            }
            for (int v = sink; v != source; ) {
                int e = parentEdge[v];
                cap[e] -= bottleneck;
                cap[e ^ 1] += bottleneck;
                v = to[e ^ 1];
            }
            maxFlow += bottleneck;
        }

        boolean[] reachable = new boolean[n];
        int qh = 0;
        int qt = 0;
        int[] queue2 = new int[n];
        reachable[source] = true;
        queue2[qt++] = source;
        while (qh < qt) {
            int u = queue2[qh++];
            for (int e = head[u]; e != -1; e = nextEdge[e]) {
                int v = to[e];
                if (cap[e] > 0 && !reachable[v]) {
                    reachable[v] = true;
                    queue2[qt++] = v;
                }
            }
        }
        int cnt = 0;
        for (int i = 0; i < n; i++) {
            if (reachable[i]) {
                cnt++;
            }
        }
        int[] cut = new int[cnt];
        int idx = 0;
        for (int i = 0; i < n; i++) {
            if (reachable[i]) {
                cut[idx++] = i;
            }
        }
        return new Object[]{maxFlow, cut};
    }
}
