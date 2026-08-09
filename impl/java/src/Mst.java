import java.util.Arrays;
import java.util.LinkedHashMap;
import java.util.Map;
import java.util.PriorityQueue;
import java.util.function.Function;
import java.util.function.Supplier;

/** kruskal / prim — spec/SCHEMAS.md "mst". Both output a minimum spanning forest. */
final class Mst {
    private Mst() {
    }

    // ---------------------------------------------------------------
    // kruskal — sort edges by weight, union-find.
    // ---------------------------------------------------------------

    static Prepared prepareKruskal(Object input) {
        Map<String, Object> graphJson = Json.asObject(Json.get(Json.asObject(input), "graph"));
        int n = Graph.readN(graphJson);
        long[][] edges = Graph.readEdges(graphJson);
        Supplier<Object> body = () -> kruskal(n, edges);
        return new Prepared(body, Mst::forestOutput);
    }

    private static Object[] kruskal(int n, long[][] edges) {
        long[][] sorted = edges.clone();
        Arrays.sort(sorted, (a, b) -> Long.compare(a[2], b[2]));
        int[] parent = new int[n];
        int[] rank = new int[n];
        for (int i = 0; i < n; i++) {
            parent[i] = i;
        }
        long total = 0;
        int unions = 0;
        for (long[] e : sorted) {
            int u = find(parent, (int) e[0]);
            int v = find(parent, (int) e[1]);
            if (u != v) {
                union(parent, rank, u, v);
                total += e[2];
                unions++;
            }
        }
        return new Object[]{total, (long) (n - unions)};
    }

    private static int find(int[] parent, int x) {
        while (parent[x] != x) {
            parent[x] = parent[parent[x]];
            x = parent[x];
        }
        return x;
    }

    private static void union(int[] parent, int[] rank, int a, int b) {
        if (rank[a] < rank[b]) {
            int t = a;
            a = b;
            b = t;
        }
        parent[b] = a;
        if (rank[a] == rank[b]) {
            rank[a]++;
        }
    }

    // ---------------------------------------------------------------
    // prim — restarts from each unvisited vertex to cover disconnected
    // graphs; total_weight and components must agree with kruskal's.
    // ---------------------------------------------------------------

    static Prepared preparePrim(Object input) {
        Map<String, Object> graphJson = Json.asObject(Json.get(Json.asObject(input), "graph"));
        int n = Graph.readN(graphJson);
        long[][] edges = Graph.readEdges(graphJson);
        Supplier<Object> body = () -> prim(Graph.buildCsr(n, edges, false));
        return new Prepared(body, Mst::forestOutput);
    }

    private static Object[] prim(Graph.Csr csr) {
        int n = csr.n;
        boolean[] inTree = new boolean[n];
        long total = 0;
        int components = 0;
        PriorityQueue<long[]> pq = new PriorityQueue<>((a, b) -> Long.compare(a[0], b[0]));
        for (int s = 0; s < n; s++) {
            if (inTree[s]) {
                continue;
            }
            components++;
            inTree[s] = true;
            pushEdges(csr, s, inTree, pq);
            while (!pq.isEmpty()) {
                long[] top = pq.poll();
                int v = (int) top[1];
                if (inTree[v]) {
                    continue;
                }
                inTree[v] = true;
                total += top[0];
                pushEdges(csr, v, inTree, pq);
            }
        }
        return new Object[]{total, (long) components};
    }

    private static void pushEdges(Graph.Csr csr, int u, boolean[] inTree, PriorityQueue<long[]> pq) {
        for (int p = csr.starts[u]; p < csr.starts[u + 1]; p++) {
            int v = csr.to[p];
            if (!inTree[v]) {
                pq.add(new long[]{csr.weight[p], v});
            }
        }
    }

    private static Object forestOutput(Object result) {
        Object[] res = (Object[]) result;
        Map<String, Object> out = new LinkedHashMap<>();
        out.put("total_weight", (Long) res[0]);
        out.put("components", (Long) res[1]);
        return out;
    }
}
