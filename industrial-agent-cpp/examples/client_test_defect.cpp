#include "c_api/defect_analysis.h"

#include <cstdlib>
#include <fstream>
#include <iostream>
#include <string>

static std::string read_file(const std::string& path) {
    std::ifstream in(path);
    if (!in.is_open()) return {};
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

int main(int argc, char** argv) {
    const char* repo_root = std::getenv("INDUSTRIAL_AGENT_REPO");
    std::string base = repo_root ? repo_root : "..";
    std::string db_path = base + "/data/detection.db";
    std::string dsn = "sqlite:///" + db_path;

    IndustrialAgentDefectRequest req{};
    req.time_start_iso = "2026-06-14T02:45:50+08:00";
    req.time_end_iso = "2026-06-14T02:46:15+08:00";
    req.question = "该时段 NG 原因是什么？";
    req.invoke_llm = 0;
    req.db_dsn = dsn.c_str();
    req.log_source_file = "log_snippet.txt";

    if (argc >= 3) {
        req.time_start_iso = argv[1];
        req.time_end_iso = argv[2];
    }
    if (argc >= 4) {
        req.invoke_llm = std::atoi(argv[3]);
    }

    const char* out = industrial_agent_analyze_defect(&req);
    if (!out) {
        std::cerr << "null response\n";
        return 1;
    }

    std::cout << out << std::endl;

    std::string golden_path = base + "/tests/fixtures/defect_golden/t1_snippet_slim.json";
    if (argc >= 5) {
        golden_path = argv[4];
    }
    const std::string golden = read_file(golden_path);
    if (!golden.empty()) {
        if (std::string(out).find("\"total_caps\": 24") != std::string::npos ||
            std::string(out).find("\"total_caps\":24") != std::string::npos) {
            std::cout << "T1 assertion: total_caps=24 found in output\n";
        } else {
            std::cerr << "T1 assertion failed: expected total_caps=24\n";
            industrial_agent_free_string(out);
            return 2;
        }
    }

    industrial_agent_free_string(out);
    return 0;
}
