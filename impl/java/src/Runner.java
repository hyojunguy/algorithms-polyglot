import java.io.ByteArrayOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Paths;
import java.util.HashMap;
import java.util.LinkedHashMap;
import java.util.Map;
import java.util.function.Function;

/**
 * CLI entry point: {@code java -cp <classes> Runner --algo <id> --input <path.json> [--repeat N] [--warmup N]}.
 * See spec/CONTRACT.md for the full contract this class implements.
 */
public final class Runner {
    private Runner() {
    }

    private static final Map<String, Function<Object, Prepared>> REGISTRY = new HashMap<>();

    static {
        REGISTRY.put("mergesort", Sorting::prepareMergesort);
        REGISTRY.put("quicksort", Sorting::prepareQuicksort);
        REGISTRY.put("karatsuba", Arithmetic::prepareKaratsuba);
        REGISTRY.put("fast-exponentiation", Arithmetic::prepareFastExponentiation);
        REGISTRY.put("n-queens", Backtracking::prepareNQueens);
        REGISTRY.put("subset-sum-backtracking", Backtracking::prepareSubsetSumBacktracking);
        REGISTRY.put("text-segmentation", Backtracking::prepareTextSegmentation);
        REGISTRY.put("lis", Dp::prepareLis);
        REGISTRY.put("edit-distance", Dp::prepareEditDistance);
        REGISTRY.put("lcs", Dp::prepareLcs);
        REGISTRY.put("matrix-chain", Dp::prepareMatrixChain);
        REGISTRY.put("knapsack-01", Dp::prepareKnapsack01);
        REGISTRY.put("subset-sum-dp", Dp::prepareSubsetSumDp);
        REGISTRY.put("huffman", Greedy::prepareHuffman);
        REGISTRY.put("interval-scheduling", Greedy::prepareIntervalScheduling);
        REGISTRY.put("fractional-knapsack", Greedy::prepareFractionalKnapsack);
        REGISTRY.put("bfs", Graph::prepareBfs);
        REGISTRY.put("dfs", Graph::prepareDfs);
        REGISTRY.put("topological-sort", Graph::prepareTopologicalSort);
        REGISTRY.put("scc-tarjan", Graph::prepareSccTarjan);
        REGISTRY.put("dijkstra", ShortestPath::prepareDijkstra);
        REGISTRY.put("bellman-ford", ShortestPath::prepareBellmanFord);
        REGISTRY.put("floyd-warshall", ShortestPath::prepareFloydWarshall);
        REGISTRY.put("kruskal", Mst::prepareKruskal);
        REGISTRY.put("prim", Mst::preparePrim);
        REGISTRY.put("edmonds-karp", Flow::prepareEdmondsKarp);
        REGISTRY.put("p-tower-shadow", Reauthored::prepareTowerShadow);
        REGISTRY.put("p-ribbon-cut", Reauthored::prepareRibbonCut);
        REGISTRY.put("p-signal-decay", Reauthored::prepareSignalDecay);
        REGISTRY.put("p-ledger-merge", Reauthored::prepareLedgerMerge);
        REGISTRY.put("p-kiln-schedule", Reauthored::prepareKilnSchedule);
        REGISTRY.put("p-warehouse-pack", Reauthored::prepareWarehousePack);
        REGISTRY.put("p-transfer-fare", Reauthored::prepareTransferFare);
        REGISTRY.put("p-typeset-lines", Reauthored::prepareTypesetLines);
    }

    public static void main(String[] args) {
        try {
            execute(args);
        } catch (ArgumentException | UnsupportedAlgoException e) {
            System.err.println(e.getMessage());
            System.exit(2);
        } catch (BadInputException e) {
            System.err.println(e.getMessage());
            System.exit(3);
        } catch (Throwable t) {
            System.err.println("error: " + t);
            System.exit(1);
        }
    }

    private static void execute(String[] args) throws IOException {
        String algo = null;
        String inputPath = null;
        int repeat = 1;
        int warmup = 0;

        int i = 0;
        while (i < args.length) {
            String a = args[i];
            switch (a) {
                case "--algo":
                    algo = need(args, i + 1);
                    i += 2;
                    break;
                case "--input":
                    inputPath = need(args, i + 1);
                    i += 2;
                    break;
                case "--repeat":
                    repeat = parseIntArg(need(args, i + 1));
                    i += 2;
                    break;
                case "--warmup":
                    warmup = parseIntArg(need(args, i + 1));
                    i += 2;
                    break;
                default:
                    throw new ArgumentException("unknown argument: " + a);
            }
        }

        if (algo == null || inputPath == null) {
            throw new ArgumentException("--algo and --input are required");
        }
        if (repeat < 1) {
            throw new ArgumentException("--repeat must be >= 1");
        }
        if (warmup < 0) {
            throw new ArgumentException("--warmup must be >= 0");
        }

        Function<Object, Prepared> preparer = REGISTRY.get(algo);
        if (preparer == null) {
            throw new UnsupportedAlgoException("unsupported --algo: " + algo);
        }

        String text = "-".equals(inputPath)
                ? readAll(System.in)
                : new String(Files.readAllBytes(Paths.get(inputPath)), StandardCharsets.UTF_8);

        Object root;
        Map<String, Object> rootObj;
        try {
            root = Json.parse(text);
            rootObj = Json.asObject(root);
        } catch (RuntimeException e) {
            throw new BadInputException("invalid input JSON: " + e.getMessage());
        }

        String caseId;
        String algoField;
        Object inputVal;
        try {
            caseId = Json.asString(Json.get(rootObj, "case_id"));
            algoField = Json.asString(Json.get(rootObj, "algo"));
            inputVal = Json.get(rootObj, "input");
        } catch (RuntimeException e) {
            throw new BadInputException("input file missing required top-level key: " + e.getMessage());
        }

        Prepared prepared;
        try {
            prepared = preparer.apply(inputVal);
        } catch (BadInputException e) {
            throw e;
        } catch (RuntimeException e) {
            throw new BadInputException("input does not match schema for " + algo + ": " + e);
        }

        for (int w = 0; w < warmup; w++) {
            prepared.body.get();
        }

        long[] ns = new long[repeat];
        Object lastResult = null;
        for (int r = 0; r < repeat; r++) {
            long t0 = System.nanoTime();
            Object result = prepared.body.get();
            long t1 = System.nanoTime();
            ns[r] = t1 - t0;
            lastResult = result;
        }

        Object outputVal = prepared.toOutput.apply(lastResult);

        Map<String, Object> top = new LinkedHashMap<>();
        top.put("case_id", caseId);
        top.put("algo", algoField);
        top.put("output", outputVal);
        top.put("ns", Json.longArrayToJson(ns));
        top.put("lang", "java");

        System.out.println(Json.write(top));
    }

    private static String need(String[] args, int idx) {
        if (idx < 0 || idx >= args.length) {
            throw new ArgumentException("missing value for argument");
        }
        return args[idx];
    }

    private static int parseIntArg(String s) {
        try {
            return Integer.parseInt(s);
        } catch (NumberFormatException e) {
            throw new ArgumentException("expected integer argument, got: " + s);
        }
    }

    private static String readAll(InputStream in) throws IOException {
        ByteArrayOutputStream buf = new ByteArrayOutputStream();
        byte[] chunk = new byte[8192];
        int n;
        while ((n = in.read(chunk)) != -1) {
            buf.write(chunk, 0, n);
        }
        return buf.toString(StandardCharsets.UTF_8);
    }
}

final class ArgumentException extends RuntimeException {
    private static final long serialVersionUID = 1L;

    ArgumentException(String msg) {
        super(msg);
    }
}

final class UnsupportedAlgoException extends RuntimeException {
    private static final long serialVersionUID = 1L;

    UnsupportedAlgoException(String msg) {
        super(msg);
    }
}

final class BadInputException extends RuntimeException {
    private static final long serialVersionUID = 1L;

    BadInputException(String msg) {
        super(msg);
    }
}
