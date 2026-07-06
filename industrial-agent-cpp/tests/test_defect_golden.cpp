#include "schemas/defect_request.h"
#include "services/defect_analysis_run.h"

#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>

static nlohmann::json load_json_file(const std::string& path) {
    std::ifstream in(path);
    if (!in.is_open()) {
        throw std::runtime_error("cannot open " + path);
    }
    nlohmann::json j;
    in >> j;
    return j;
}

int main(int argc, char** argv) {
    const char* repo = std::getenv("INDUSTRIAL_AGENT_REPO");
    std::string base = repo ? repo : "..";

    try {
        industrial_agent::DefectAnalysisRunRequest req;
        req.time_start_iso = "2026-06-14T02:45:50+08:00";
        req.time_end_iso = "2026-06-14T02:46:15+08:00";
        req.db_dsn = "sqlite:///" + base + "/data/detection.db";
        req.log_source_file = "log_snippet.txt";
        req.invoke_llm = false;

        const nlohmann::json result = industrial_agent::run_defect_analysis(req);
        const auto overall = result["llm_stats_view"]["overall"];
        const int total_caps = overall["total_caps"].get<int>();
        const int ng_count = overall["ng_count"].get<int>();

        const auto golden = load_json_file(base + "/tests/fixtures/defect_golden/t1_snippet_slim.json");
        const int exp_total = golden["overall"]["total_caps"].get<int>();
        const int exp_ng = golden["overall"]["ng_count"].get<int>();

        if (total_caps != exp_total || ng_count != exp_ng) {
            std::cerr << "golden mismatch: got caps=" << total_caps << " ng=" << ng_count
                      << " expected caps=" << exp_total << " ng=" << exp_ng << "\n";
            return 1;
        }

        std::cout << "test_defect_golden T1 OK: total_caps=" << total_caps
                  << " ng_count=" << ng_count << "\n";
        return 0;
    } catch (const std::exception& ex) {
        std::cerr << "test failed: " << ex.what() << "\n";
        return 2;
    }
}
