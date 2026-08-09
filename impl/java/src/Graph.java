import java.util.ArrayList;
import java.util.Arrays;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Map;
import java.util.PriorityQueue;
import java.util.function.Function;
import java.util.function.Supplier;

/**
 * bfs / dfs / topological-sort / scc-tarjan — spec/SCHEMAS.md "graph".
 * Also hosts the shared CSR adjacency builder used by ShortestPath and Mst.
 */
final class Graph {
    private Graph() {
    }

    // ---------------------------------------------------------------
    // Shared graph input parsing + CSR adjacency (ascending neighbor order).
    // ---------------------------------------------------------------

    static final class Csr {
        final int n;
        final int[] starts;
        final int[] to;
        final long[] weight;

        Csr(int n, int[] starts, int[] to, long[] weight) {
            this.n = n;
            this.starts = starts;
            this.to = to;
            this.weight = weight;
        }
    }

    static int readN(Map<String, Object> graph) {
        return Json.asInt(Json.get(graph, "n"));
    }

    static long[][] readEdges(Map<String, Object> graph) {
        List<Object> edgesJson = Json.asArray(Json.get(graph, "edges"));
        long[][] edges = new long[edgesJson.size()][3];
        for (int i = 0; i < edges.length; i++) {
            List<Object> e = Json.asArray(edgesJson.get(i));
            edges[i][0] = Json.asLong(e.get(0));
            edges[i][1] = Json.asLong(e.get(1));
            edges[i][2] = e.size() > 2 ? Json.asLong(e.get(2)) : 0L;
        }
        return edges;
    }

    static Csr buildCsr(int n, long[][] edges, boolean directed) {
        int extra = directed ? edges.length : edges.length * 2;
        int[] degree = new int[n];
        for (long[] e : edges) {
            int u = (int) e[0];
            int v = (int) e[1];
            degree[u]++;
            if (!directed) {
                degree[v]++;
            }
        }
        int[] starts = new int[n + 1];
        for (int i = 0; i < n; i++) {
            starts[i + 1] = starts[i] + degree[i];
        }
        int[] to = new int[extra];
        long[] weight = new long[extra];
        int[] cursor = Arrays.copyOf(starts, n + 1);
        for (long[] e : edges) {
            int u = (int) e[0];
            int v = (int) e[1];
            long w = e[2];
            int p = cursor[u]++;
            to[p] = v;
            weight[p] = w;
            if (!directed) {
                int q = cursor[v]++;
                to[q] = u;
                weight[q] = w;
            }
        }
        for (int u = 0; u < n; u++) {
            sortSegment(to, weight, starts[u], starts[u + 1]);
        }
        return new Csr(n, starts, to, weight);
    }

    private static void sortSegment(int[] to, long[] weight, int lo, int hi) {
        int len = hi - lo;
        if (len <= 1) {
            return;
        }
        Integer[] idx = new Integer[len];
        for (int i = 0; i < len; i++) {
            idx[i] = i;
        }
        Arrays.sort(idx, (a, b) -> Integer.compare(to[lo + a], to[lo + b]));
        int[] toCopy = Arrays.copyOfRange(to, lo, hi);
        long[] wCopy = Arrays.copyOfRange(weight, lo, hi);
        for (int i = 0; i < len; i++) {
            to[lo + i] = toCopy[idx[i]];
            weight[lo + i] = wCopy[idx[i]];
        }
    }

    // ---------------------------------------------------------------
    // bfs
    // ---------------------------------------------------------------

    static Prepared prepareBfs(Object input) {
        Map<String, Object> in = Json.asObject(input);
        Map<String, Object> graphJson = Json.asObject(Json.get(in, "graph"));
        int n = readN(graphJson);
        long[][] edges = readEdges(graphJson);
        int source = Json.asInt(Json.get(in, "source"));
        boolean directed = Json.asBoolean(Json.get(in, "directed"));
        Supplier<Object> body = () -> bfsTraverse(buildCsr(n, edges, directed), source);
        return new Prepared(body, Graph::orderDistOutput);
    }

    private static Object[] bfsTraverse(Csr csr, int source) {
        int n = csr.n;
        long[] dist = new long[n];
        Arrays.fill(dist, -1);
        int[] order = new int[n];
        int orderLen = 0;
        int[] queue = new int[n];
        int qh = 0;
        int qt = 0;
        dist[source] = 0;
        queue[qt++] = source;
        while (qh < qt) {
            int u = queue[qh++];
            order[orderLen++] = u;
            for (int p = csr.starts[u]; p < csr.starts[u + 1]; p++) {
                int v = csr.to[p];
                if (dist[v] == -1) {
                    dist[v] = dist[u] + 1;
                    queue[qt++] = v;
                }
            }
        }
        return new Object[]{Arrays.copyOf(order, orderLen), dist};
    }

    // ---------------------------------------------------------------
    // dfs — explicit stack of (node, depth); pushing neighbors in
    // descending order makes them pop in ascending order, and lazily
    // skipping already-visited pops on pop reproduces exactly the preorder
    // and depths of recursive DFS with ascending neighbor iteration.
    // ---------------------------------------------------------------

    static Prepared prepareDfs(Object input) {
        Map<String, Object> in = Json.asObject(input);
        Map<String, Object> graphJson = Json.asObject(Json.get(in, "graph"));
        int n = readN(graphJson);
        long[][] edges = readEdges(graphJson);
        int source = Json.asInt(Json.get(in, "source"));
        boolean directed = Json.asBoolean(Json.get(in, "directed"));
        Supplier<Object> body = () -> dfsTraverse(buildCsr(n, edges, directed), source);
        return new Prepared(body, Graph::orderDistOutput);
    }

    private static Object[] dfsTraverse(Csr csr, int source) {
        int n = csr.n;
        long[] dist = new long[n];
        Arrays.fill(dist, -1);
        boolean[] visited = new boolean[n];
        int[] order = new int[n];
        int orderLen = 0;
        int cap = csr.to.length + 1;
        int[] stackNode = new int[cap];
        long[] stackDepth = new long[cap];
        int sp = 0;
        stackNode[sp] = source;
        stackDepth[sp] = 0;
        sp++;
        while (sp > 0) {
            sp--;
            int u = stackNode[sp];
            long d = stackDepth[sp];
            if (visited[u]) {
                continue;
            }
            visited[u] = true;
            dist[u] = d;
            order[orderLen++] = u;
            for (int p = csr.starts[u + 1] - 1; p >= csr.starts[u]; p--) {
                int v = csr.to[p];
                if (!visited[v]) {
                    stackNode[sp] = v;
                    stackDepth[sp] = d + 1;
                    sp++;
                }
            }
        }
        return new Object[]{Arrays.copyOf(order, orderLen), dist};
    }

    private static Object orderDistOutput(Object result) {
        Object[] res = (Object[]) result;
        Map<String, Object> out = new LinkedHashMap<>();
        out.put("order", Json.intArrayToJson((int[]) res[0]));
        out.put("dist", Json.longArrayToJson((long[]) res[1]));
        return out;
    }

    // ---------------------------------------------------------------
    // topological-sort — Kahn's algorithm with a min-heap of available
    // zero-indegree vertices, so ties resolve to the smallest vertex id.
    // ---------------------------------------------------------------

    static Prepared prepareTopologicalSort(Object input) {
        Map<String, Object> in = Json.asObject(input);
        Map<String, Object> graphJson = Json.asObject(Json.get(in, "graph"));
        int n = readN(graphJson);
        long[][] edges = readEdges(graphJson);
        boolean directed = Json.asBoolean(Json.get(in, "directed"));
        Supplier<Object> body = () -> topoSort(buildCsr(n, edges, directed));
        Function<Object, Object> toOutput = r -> {
            Object[] res = (Object[]) r;
            Map<String, Object> out = new LinkedHashMap<>();
            out.put("acyclic", (Boolean) res[0]);
            out.put("order", Json.intArrayToJson((int[]) res[1]));
            return out;
        };
        return new Prepared(body, toOutput);
    }

    private static Object[] topoSort(Csr csr) {
        int n = csr.n;
        int[] indegree = new int[n];
        for (int u = 0; u < n; u++) {
            for (int p = csr.starts[u]; p < csr.starts[u + 1]; p++) {
                indegree[csr.to[p]]++;
            }
        }
        PriorityQueue<Integer> pq = new PriorityQueue<>();
        for (int u = 0; u < n; u++) {
            if (indegree[u] == 0) {
                pq.add(u);
            }
        }
        int[] order = new int[n];
        int len = 0;
        while (!pq.isEmpty()) {
            int u = pq.poll();
            order[len++] = u;
            for (int p = csr.starts[u]; p < csr.starts[u + 1]; p++) {
                int v = csr.to[p];
                if (--indegree[v] == 0) {
                    pq.add(v);
                }
            }
        }
        if (len < n) {
            return new Object[]{false, new int[0]};
        }
        return new Object[]{true, order};
    }

    // ---------------------------------------------------------------
    // scc-tarjan — iterative Tarjan with an explicit call-frame stack
    // (node, next-edge-position) to avoid recursion at large V.
    // ---------------------------------------------------------------

    static Prepared prepareSccTarjan(Object input) {
        Map<String, Object> in = Json.asObject(input);
        Map<String, Object> graphJson = Json.asObject(Json.get(in, "graph"));
        int n = readN(graphJson);
        long[][] edges = readEdges(graphJson);
        boolean directed = Json.asBoolean(Json.get(in, "directed"));
        Supplier<Object> body = () -> sccTarjan(buildCsr(n, edges, directed));
        Function<Object, Object> toOutput = r -> {
            @SuppressWarnings("unchecked")
            List<int[]> comps = (List<int[]>) r;
            Map<String, Object> out = new LinkedHashMap<>();
            out.put("count", (long) comps.size());
            List<Object> cl = new ArrayList<>();
            for (int[] c : comps) {
                cl.add(Json.intArrayToJson(c));
            }
            out.put("components", cl);
            return out;
        };
        return new Prepared(body, toOutput);
    }

    private static List<int[]> sccTarjan(Csr csr) {
        int n = csr.n;
        int[] disc = new int[n];
        int[] low = new int[n];
        Arrays.fill(disc, -1);
        boolean[] onStack = new boolean[n];
        int[] tarjanStack = new int[n];
        int tsp = 0;
        int[] frameNode = new int[n];
        int[] framePos = new int[n];
        int fsp = 0;
        int indexCounter = 0;
        List<int[]> components = new ArrayList<>();

        for (int s = 0; s < n; s++) {
            if (disc[s] != -1) {
                continue;
            }
            frameNode[fsp] = s;
            framePos[fsp] = 0;
            fsp++;
            while (fsp > 0) {
                int top = fsp - 1;
                int u = frameNode[top];
                if (framePos[top] == 0) {
                    disc[u] = indexCounter;
                    low[u] = indexCounter;
                    indexCounter++;
                    tarjanStack[tsp++] = u;
                    onStack[u] = true;
                }
                int pos = csr.starts[u] + framePos[top];
                if (pos < csr.starts[u + 1]) {
                    framePos[top]++;
                    int v = csr.to[pos];
                    if (disc[v] == -1) {
                        frameNode[fsp] = v;
                        framePos[fsp] = 0;
                        fsp++;
                    } else if (onStack[v]) {
                        low[u] = Math.min(low[u], disc[v]);
                    }
                } else {
                    fsp--;
                    if (fsp > 0) {
                        int parent = frameNode[fsp - 1];
                        low[parent] = Math.min(low[parent], low[u]);
                    }
                    if (low[u] == disc[u]) {
                        List<Integer> compList = new ArrayList<>();
                        while (true) {
                            int w = tarjanStack[--tsp];
                            onStack[w] = false;
                            compList.add(w);
                            if (w == u) {
                                break;
                            }
                        }
                        int[] comp = new int[compList.size()];
                        for (int idx = 0; idx < comp.length; idx++) {
                            comp[idx] = compList.get(idx);
                        }
                        Arrays.sort(comp);
                        components.add(comp);
                    }
                }
            }
        }
        components.sort((a, b) -> Integer.compare(a[0], b[0]));
        return components;
    }
}
