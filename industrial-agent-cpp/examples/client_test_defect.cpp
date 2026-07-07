#include "industrial_agent/c_api/defect_analysis.h"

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

    std::string time_start = "2026-06-14T02:45:50+08:00";
    std::string time_end = "2026-06-14T02:46:15+08:00";
    std::string question = "该时段 NG 原因是什么？";
    std::string log_source_file = "log_snippet.txt";
    std::string golden_path = base + "/tests/fixtures/defect_golden/t1_snippet_slim.json";
    std::string line_id;
    std::string device_id;
    std::string batch_id;
    std::string group_id;
    std::string camera_uuid;
    int invoke_llm = 0;

    int positional = 0;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        auto need_value = [&](const char* name) -> const char* {
            if (i + 1 >= argc) {
                std::cerr << "missing value for " << name << "\n";
                std::exit(64);
            }
            return argv[++i];
        };
        if (arg == "--time-start") {
            time_start = need_value("--time-start");
        } else if (arg == "--time-end") {
            time_end = need_value("--time-end");
        } else if (arg == "--question") {
            question = need_value("--question");
        } else if (arg == "--invoke-llm") {
            invoke_llm = std::atoi(need_value("--invoke-llm"));
        } else if (arg == "--db-dsn") {
            dsn = need_value("--db-dsn");
        } else if (arg == "--log-source-file") {
            log_source_file = need_value("--log-source-file");
        } else if (arg == "--fixture") {
            golden_path = need_value("--fixture");
        } else if (arg == "--line-id") {
            line_id = need_value("--line-id");
        } else if (arg == "--device-id") {
            device_id = need_value("--device-id");
        } else if (arg == "--batch-id") {
            batch_id = need_value("--batch-id");
        } else if (arg == "--group-id") {
            group_id = need_value("--group-id");
        } else if (arg == "--camera-uuid") {
            camera_uuid = need_value("--camera-uuid");
        } else if (arg == "--help" || arg == "-h") {
            std::cout
                << "Usage: client_test_defect [options]\n"
                << "Options:\n"
                << "  --time-start <ISO>       default 2026-06-14T02:45:50+08:00\n"
                << "  --time-end <ISO>         default 2026-06-14T02:46:15+08:00\n"
                << "  --question <text>        question for optional LLM analysis\n"
                << "  --invoke-llm <0|1>       default 0\n"
                << "  --db-dsn <sqlite:///...> default sqlite:///<repo>/data/detection.db\n"
                << "  --log-source-file <name> default log_snippet.txt\n"
                << "  --fixture <path>         optional golden fixture assertion file\n"
                << "  --line-id <id>           optional line filter metadata\n"
                << "  --device-id <id>         optional device filter metadata\n"
                << "  --batch-id <id>          optional batch filter\n"
                << "  --group-id <id>          optional group filter\n"
                << "  --camera-uuid <uuid>     optional camera filter\n"
                << "\nLegacy positional form is also accepted: <time_start> <time_end> [invoke_llm] [fixture]\n";
            return 0;
        } else if (!arg.empty() && arg[0] == '-') {
            std::cerr << "unknown option: " << arg << "\n";
            return 64;
        } else {
            if (positional == 0) {
                time_start = arg;
            } else if (positional == 1) {
                time_end = arg;
            } else if (positional == 2) {
                invoke_llm = std::atoi(arg.c_str());
            } else if (positional == 3) {
                golden_path = arg;
            } else {
                std::cerr << "unexpected positional argument: " << arg << "\n";
                return 64;
            }
            ++positional;
        }
    }

    IndustrialAgentDefectRequest req{};
    req.time_start_iso = time_start.c_str();
    req.time_end_iso = time_end.c_str();
    req.question = question.c_str();
    req.invoke_llm = invoke_llm;
    req.db_dsn = dsn.c_str();
    req.log_source_file = log_source_file.c_str();
    req.line_id = line_id.empty() ? nullptr : line_id.c_str();
    req.device_id = device_id.empty() ? nullptr : device_id.c_str();
    req.batch_id = batch_id.empty() ? nullptr : batch_id.c_str();
    req.group_id = group_id.empty() ? nullptr : group_id.c_str();
    req.camera_uuid = camera_uuid.empty() ? nullptr : camera_uuid.c_str();

    const char* out = industrial_agent_analyze_defect(&req);
    if (!out) {
        std::cerr << "null response\n";
        return 1;
    }

    std::cout << out << std::endl;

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
