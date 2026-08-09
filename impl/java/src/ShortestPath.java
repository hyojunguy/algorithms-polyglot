import java.util.ArrayList;
import java.util.Arrays;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Map;
import java.util.PriorityQueue;
import java.util.function.Function;
import java.util.function.Supplier;

/** dijkstra / bellman-ford / floyd-warshall — spec/SCHEMAS.md "shortest-path". */
final class ShortestPath {
    private ShortestPath() {
    }

    private static final long INF = Long.MAX_VALUE / 4;

    // ---------------------------------------------------------------
    // dijkstra — real adjacency list + binary heap (never O(V^2)).
    // ---------------------------------------------------------------

    static Prepared prepareDijkstra(Object input) {
        Map<String, Object> in = Json.asObject(input);
        Map<String, Object> graphJson = Json.asObject(Json.get(in, "graph"));
        int n = Graph.readN(graphJson);
        long[][] edges = Graph.readEdges(graphJson);
        int source = Json.asInt(Json.get(in, "source"));
        boolean directed = Json.asBoolean(Json.get(in, "directed"));
        Supplier<Object> body = () -> dijkstra(Graph.buildCsr(n, edges, directed), source);
        Function<Object, Object> toOutput = r -> {
            Map<String, Object> out = new LinkedHashMap<>();
            out.put("dist", Json.longArrayToJson((long[]) r));
            return out;
        };
        return new Prepared(body, toOutput);
    }

    private static long[] dijkstra(Graph.Csr csr, int source) {
        int n = csr.n;
        long[] dist = new long[n];
        Arrays.fill(dist, INF);
        dist[source] = 0;
        PriorityQueue<long[]> pq = new PriorityQueue<>((a, b) -> Long.compare(a[0], b[0]));
        pq.add(new long[]{0, source});
        boolean[] done = new boolean[n];
        while (!pq.isEmpty()) {
            long[] top = pq.poll();
            int u = (int) top[1];
            if (done[u]) {
                continue;
            }
            done[u] = true;
            long du = top[0];
            for (int p = csr.starts[u]; p < csr.starts[u + 1]; p++) {
                int v = csr.to[p];
                long nd = du + csr.weight[p];
                if (nd < dist[v]) {
                    dist[v] = nd;
                    pq.add(new long[]{nd, v});
                }
            }
        }
        for (int i = 0; i < n; i++) {
            if (dist[i] >= INF) {
                dist[i] = -1;
            }
        }
        return dist;
    }

    // ---------------------------------------------------------------
    // bellman-ford — plain edge-relaxation rounds; a negative cycle
    // reachable from source is any edge still relaxable after V-1 rounds.
    // ---------------------------------------------------------------

    static Prepared prepareBellmanFord(Object input) {
        Map<String, Object> in = Json.asObject(input);
        Map<String, Object> graphJson = Json.asObject(Json.get(in, "graph"));
        int n = Graph.readN(graphJson);
        long[][] edges = Graph.readEdges(graphJson);
        int source = Json.asInt(Json.get(in, "source"));
        Supplier<Object> body = () -> bellmanFord(n, edges, source);
        Function<Object, Object> toOutput = r -> {
            Object[] res = (Object[]) r;
            long[] dist = (long[]) res[1];
            Map<String, Object> out = new LinkedHashMap<>();
            out.put("has_negative_cycle", (Boolean) res[0]);
            out.put("dist", dist == null ? new ArrayList<>() : Json.longArrayToJson(dist));
            return out;
        };
        return new Prepared(body, toOutput);
    }

    private static Object[] bellmanFord(int n, long[][] edges, int source) {
        long[] dist = new long[n];
        Arrays.fill(dist, INF);
        dist[source] = 0;
        for (int iter = 0; iter < n - 1; iter++) {
            boolean changed = false;
            for (long[] e : edges) {
                int u = (int) e[0];
                int v = (int) e[1];
                long w = e[2];
                if (dist[u] < INF && dist[u] + w < dist[v]) {
                    dist[v] = dist[u] + w;
                    changed = true;
                }
            }
            if (!changed) {
                break;
            }
        }
        boolean hasNeg = false;
        for (long[] e : edges) {
            int u = (int) e[0];
            int v = (int) e[1];
            long w = e[2];
            if (dist[u] < INF && dist[u] + w < dist[v]) {
                hasNeg = true;
                break;
            }
        }
        if (hasNeg) {
            return new Object[]{true, null};
        }
        for (int i = 0; i < n; i++) {
            if (dist[i] >= INF) {
                dist[i] = -1;
            }
        }
        return new Object[]{false, dist};
    }

    // ---------------------------------------------------------------
    // floyd-warshall — O(V^3) triple loop over a dense distance matrix.
    // ---------------------------------------------------------------

    static Prepared prepareFloydWarshall(Object input) {
        Map<String, Object> in = Json.asObject(input);
        Map<String, Object> graphJson = Json.asObject(Json.get(in, "graph"));
        int n = Graph.readN(graphJson);
        long[][] edges = Graph.readEdges(graphJson);
        Supplier<Object> body = () -> floydWarshall(n, edges);
        Function<Object, Object> toOutput = r -> {
            Object[] res = (Object[]) r;
            long[][] dist = (long[][]) res[1];
            Map<String, Object> out = new LinkedHashMap<>();
            out.put("has_negative_cycle", (Boolean) res[0]);
            if (dist == null) {
                out.put("dist", new ArrayList<>());
            } else {
                List<Object> rows = new ArrayList<>();
                for (long[] row : dist) {
                    rows.add(Json.longArrayToJson(row));
                }
                out.put("dist", rows);
            }
            return out;
        };
        return new Prepared(body, toOutput);
    }

    private static Object[] floydWarshall(int n, long[][] edges) {
        long[][] dist = new long[n][n];
        for (long[] row : dist) {
            Arrays.fill(row, INF);
        }
        for (int i = 0; i < n; i++) {
            dist[i][i] = 0;
        }
        for (long[] e : edges) {
            int u = (int) e[0];
            int v = (int) e[1];
            long w = e[2];
            if (w < dist[u][v]) {
                dist[u][v] = w;
            }
        }
        for (int k = 0; k < n; k++) {
            for (int i = 0; i < n; i++) {
                if (dist[i][k] >= INF) {
                    continue;
                }
                for (int j = 0; j < n; j++) {
                    if (dist[k][j] >= INF) {
                        continue;
                    }
                    long nd = dist[i][k] + dist[k][j];
                    if (nd < dist[i][j]) {
                        dist[i][j] = nd;
                    }
                }
            }
        }
        boolean hasNeg = false;
        for (int i = 0; i < n; i++) {
            if (dist[i][i] < 0) {
                hasNeg = true;
                break;
            }
        }
        if (hasNeg) {
            return new Object[]{true, null};
        }
        for (int i = 0; i < n; i++) {
            for (int j = 0; j < n; j++) {
                if (dist[i][j] >= INF) {
                    dist[i][j] = -1;
                }
            }
        }
        return new Object[]{false, dist};
    }
}
