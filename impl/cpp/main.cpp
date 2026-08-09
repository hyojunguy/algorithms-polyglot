// CLI entry point: argument parsing, algorithm dispatch, and the exit-code
// contract from spec/CONTRACT.md §5. Every algorithm module owns its own
// timing (via common.hpp's runTimed) -- this file only wires --algo to the
// right handler and turns exceptions into the right exit code.
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <vector>

#include "common.hpp"
#include "json.hpp"

namespace algo {

json::Value run_mergesort(const json::Value&, int, int, std::vector<Int>&);
json::Value run_quicksort(const json::Value&, int, int, std::vector<Int>&);
json::Value run_karatsuba(const json::Value&, int, int, std::vector<Int>&);
json::Value run_fast_exponentiation(const json::Value&, int, int, std::vector<Int>&);
json::Value run_n_queens(const json::Value&, int, int, std::vector<Int>&);
json::Value run_subset_sum_backtracking(const json::Value&, int, int, std::vector<Int>&);
json::Value run_text_segmentation(const json::Value&, int, int, std::vector<Int>&);
json::Value run_lis(const json::Value&, int, int, std::vector<Int>&);
json::Value run_edit_distance(const json::Value&, int, int, std::vector<Int>&);
json::Value run_lcs(const json::Value&, int, int, std::vector<Int>&);
json::Value run_matrix_chain(const json::Value&, int, int, std::vector<Int>&);
json::Value run_knapsack_01(const json::Value&, int, int, std::vector<Int>&);
json::Value run_subset_sum_dp(const json::Value&, int, int, std::vector<Int>&);
json::Value run_huffman(const json::Value&, int, int, std::vector<Int>&);
json::Value run_interval_scheduling(const json::Value&, int, int, std::vector<Int>&);
json::Value run_fractional_knapsack(const json::Value&, int, int, std::vector<Int>&);
json::Value run_bfs(const json::Value&, int, int, std::vector<Int>&);
json::Value run_dfs(const json::Value&, int, int, std::vector<Int>&);
json::Value run_topological_sort(const json::Value&, int, int, std::vector<Int>&);
json::Value run_scc_tarjan(const json::Value&, int, int, std::vector<Int>&);
json::Value run_dijkstra(const json::Value&, int, int, std::vector<Int>&);
json::Value run_bellman_ford(const json::Value&, int, int, std::vector<Int>&);
json::Value run_floyd_warshall(const json::Value&, int, int, std::vector<Int>&);
json::Value run_kruskal(const json::Value&, int, int, std::vector<Int>&);
json::Value run_prim(const json::Value&, int, int, std::vector<Int>&);
json::Value run_edmonds_karp(const json::Value&, int, int, std::vector<Int>&);
json::Value run_tower_shadow(const json::Value&, int, int, std::vector<Int>&);
json::Value run_ribbon_cut(const json::Value&, int, int, std::vector<Int>&);
json::Value run_signal_decay(const json::Value&, int, int, std::vector<Int>&);
json::Value run_ledger_merge(const json::Value&, int, int, std::vector<Int>&);
json::Value run_kiln_schedule(const json::Value&, int, int, std::vector<Int>&);
json::Value run_warehouse_pack(const json::Value&, int, int, std::vector<Int>&);
json::Value run_transfer_fare(const json::Value&, int, int, std::vector<Int>&);
json::Value run_typeset_lines(const json::Value&, int, int, std::vector<Int>&);

}  // namespace algo

namespace {

// Argument/usage problems -> exit 2, distinct from json::SchemaError (input
// shape problems) -> exit 3.
struct ArgError : std::runtime_error {
    using std::runtime_error::runtime_error;
};

using Handler = json::Value (*)(const json::Value&, int, int, std::vector<algo::Int>&);

const std::unordered_map<std::string, Handler>& handlerTable() {
    static const std::unordered_map<std::string, Handler> table = {
        {"mergesort", algo::run_mergesort},
        {"quicksort", algo::run_quicksort},
        {"karatsuba", algo::run_karatsuba},
        {"fast-exponentiation", algo::run_fast_exponentiation},
        {"n-queens", algo::run_n_queens},
        {"subset-sum-backtracking", algo::run_subset_sum_backtracking},
        {"text-segmentation", algo::run_text_segmentation},
        {"lis", algo::run_lis},
        {"edit-distance", algo::run_edit_distance},
        {"lcs", algo::run_lcs},
        {"matrix-chain", algo::run_matrix_chain},
        {"knapsack-01", algo::run_knapsack_01},
        {"subset-sum-dp", algo::run_subset_sum_dp},
        {"huffman", algo::run_huffman},
        {"interval-scheduling", algo::run_interval_scheduling},
        {"fractional-knapsack", algo::run_fractional_knapsack},
        {"bfs", algo::run_bfs},
        {"dfs", algo::run_dfs},
        {"topological-sort", algo::run_topological_sort},
        {"scc-tarjan", algo::run_scc_tarjan},
        {"dijkstra", algo::run_dijkstra},
        {"bellman-ford", algo::run_bellman_ford},
        {"floyd-warshall", algo::run_floyd_warshall},
        {"kruskal", algo::run_kruskal},
        {"prim", algo::run_prim},
        {"edmonds-karp", algo::run_edmonds_karp},
        {"p-tower-shadow", algo::run_tower_shadow},
        {"p-ribbon-cut", algo::run_ribbon_cut},
        {"p-signal-decay", algo::run_signal_decay},
        {"p-ledger-merge", algo::run_ledger_merge},
        {"p-kiln-schedule", algo::run_kiln_schedule},
        {"p-warehouse-pack", algo::run_warehouse_pack},
        {"p-transfer-fare", algo::run_transfer_fare},
        {"p-typeset-lines", algo::run_typeset_lines},
    };
    return table;
}

struct Args {
    std::string algo;
    std::string inputPath;
    int repeat = 1;
    int warmup = 0;
};

int parseNonNegativeInt(const std::string& value, const std::string& flag) {
    if (value.empty()) throw ArgError(flag + " requires a numeric value");
    for (const char c : value) {
        if (c < '0' || c > '9') throw ArgError(flag + " must be a non-negative integer");
    }
    try {
        return std::stoi(value);
    } catch (const std::exception&) {
        throw ArgError(flag + " value out of range");
    }
}

Args parseArgs(int argc, char** argv) {
    Args args;
    bool haveAlgo = false;
    bool haveInput = false;
    for (int i = 1; i < argc; ++i) {
        const std::string flag = argv[i];
        const auto nextValue = [&](const std::string& name) -> std::string {
            if (i + 1 >= argc) throw ArgError("missing value for " + name);
            return argv[++i];
        };
        if (flag == "--algo") {
            args.algo = nextValue(flag);
            haveAlgo = true;
        } else if (flag == "--input") {
            args.inputPath = nextValue(flag);
            haveInput = true;
        } else if (flag == "--repeat") {
            args.repeat = parseNonNegativeInt(nextValue(flag), flag);
        } else if (flag == "--warmup") {
            args.warmup = parseNonNegativeInt(nextValue(flag), flag);
        } else {
            throw ArgError("unknown argument: " + flag);
        }
    }
    if (!haveAlgo) throw ArgError("--algo is required");
    if (!haveInput) throw ArgError("--input is required");
    return args;
}

std::string readAll(std::istream& in) {
    std::ostringstream buf;
    buf << in.rdbuf();
    return buf.str();
}

std::string readInput(const std::string& path) {
    if (path == "-") return readAll(std::cin);
    std::ifstream file(path, std::ios::binary);
    if (!file) throw ArgError("cannot open input file: " + path);
    return readAll(file);
}

}  // namespace

int main(int argc, char** argv) {
    try {
        const Args args = parseArgs(argc, argv);

        const auto& table = handlerTable();
        const auto handlerIt = table.find(args.algo);
        if (handlerIt == table.end()) {
            throw ArgError("unsupported --algo: " + args.algo);
        }

        const std::string raw = readInput(args.inputPath);
        const json::Value doc = json::Value::parse(raw);
        const std::string caseId = doc.at("case_id").asString();
        const std::string algoField = doc.at("algo").asString();
        const json::Value& inputVal = doc.at("input");

        std::vector<algo::Int> ns;
        const json::Value output = handlerIt->second(inputVal, args.repeat, args.warmup, ns);

        json::Value result = json::Value::object();
        result.set("algo", json::Value::string(algoField));
        result.set("case_id", json::Value::string(caseId));
        result.set("lang", json::Value::string("cpp"));
        json::Value nsArr = json::Value::array();
        for (const algo::Int t : ns) nsArr.push(json::Value::integer(t));
        result.set("ns", std::move(nsArr));
        result.set("output", output);

        std::cout << result.dump() << "\n";
        return 0;
    } catch (const ArgError& e) {
        std::cerr << "error: " << e.what() << "\n";
        return 2;
    } catch (const json::SchemaError& e) {
        std::cerr << "error: " << e.what() << "\n";
        return 3;
    } catch (const std::exception& e) {
        std::cerr << "error: " << e.what() << "\n";
        return 1;
    }
}
