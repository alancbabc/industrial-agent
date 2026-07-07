/**
 * 模拟产线 C++ 软件：写入 raw log → 调用 industrial_agent C ABI → 校验并落盘。
 *
 * Usage:
 *   third_party_simulator --case t1 [--invoke-llm 0|1]
 *   third_party_simulator --case t2 [--invoke-llm 0|1]
 */
#include "industrial_agent/c_api/defect_analysis.h"

#include <chrono>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>

#include <sqlite3.h>

static std::string repo_root() {
    if (const char* r = std::getenv("INDUSTRIAL_AGENT_REPO")) {
        return r;
    }
    return "..";
}

static std::string read_file(const std::string& path) {
    std::ifstream in(path);
    if (!in.is_open()) {
        throw std::runtime_error("cannot open log file: " + path);
    }
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

static void init_schema(sqlite3* db) {
    const char* sql = R"SQL(
CREATE TABLE IF NOT EXISTS detection_log (
  id INTEGER PRIMARY KEY AUTOINCREMENT,
  source_file TEXT NOT NULL,
  line_no INTEGER NOT NULL,
  raw_line TEXT NOT NULL,
  imported_at TEXT NOT NULL,
  UNIQUE(source_file, line_no)
);
CREATE INDEX IF NOT EXISTS idx_log_source ON detection_log(source_file);
)SQL";
    char* err = nullptr;
    if (sqlite3_exec(db, sql, nullptr, nullptr, &err) != SQLITE_OK) {
        std::string msg = err ? err : "schema init failed";
        sqlite3_free(err);
        throw std::runtime_error(msg);
    }
}

static void import_log_file(sqlite3* db, const std::string& log_path, const std::string& source_file) {
    std::ifstream in(log_path);
    if (!in.is_open()) {
        throw std::runtime_error("cannot open " + log_path);
    }

    char* err = nullptr;
    sqlite3_exec(db, ("DELETE FROM detection_log WHERE source_file='" + source_file + "';").c_str(),
                 nullptr, nullptr, &err);
    sqlite3_free(err);

    const auto now = std::chrono::system_clock::now();
    const auto imported_at = std::to_string(
        std::chrono::duration_cast<std::chrono::seconds>(now.time_since_epoch()).count());

    sqlite3_stmt* stmt = nullptr;
    const char* insert_sql =
        "INSERT OR REPLACE INTO detection_log (source_file, line_no, raw_line, imported_at) "
        "VALUES (?, ?, ?, ?)";
    if (sqlite3_prepare_v2(db, insert_sql, -1, &stmt, nullptr) != SQLITE_OK) {
        throw std::runtime_error(sqlite3_errmsg(db));
    }

    std::string line;
    int line_no = 0;
    while (std::getline(in, line)) {
        ++line_no;
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        sqlite3_bind_text(stmt, 1, source_file.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_int(stmt, 2, line_no);
        sqlite3_bind_text(stmt, 3, line.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(stmt, 4, imported_at.c_str(), -1, SQLITE_TRANSIENT);
        if (sqlite3_step(stmt) != SQLITE_DONE) {
            sqlite3_finalize(stmt);
            throw std::runtime_error(sqlite3_errmsg(db));
        }
        sqlite3_reset(stmt);
    }
    sqlite3_finalize(stmt);
    std::cout << "Imported " << line_no << " lines as source_file=" << source_file << "\n";
}

struct CaseConfig {
    std::string name;
    std::string log_file;
    std::string source_file;
    std::string time_start;
    std::string time_end;
    int expect_caps;
    int expect_ng;
};

static CaseConfig parse_case(const std::string& case_name, const std::string& base) {
    if (case_name == "t1") {
        return {"t1", base + "/data_example/log_snippet.txt", "device_01.log",
                "2026-06-14T02:45:50+08:00", "2026-06-14T02:46:15+08:00", 24, 1};
    }
    if (case_name == "t2") {
        return {"t2", base + "/data_example/app_20260613_180017.log", "device_01.log",
                "2026-06-14T02:45:33+08:00", "2026-06-14T02:55:33+08:00", 336, 10};
    }
    throw std::runtime_error("unknown case: " + case_name + " (use t1 or t2)");
}

static bool json_has_int(const std::string& json, const std::string& key, int value) {
    const std::string spaced = "\"" + key + "\": " + std::to_string(value);
    const std::string tight = "\"" + key + "\":" + std::to_string(value);
    return json.find(spaced) != std::string::npos || json.find(tight) != std::string::npos;
}

int main(int argc, char** argv) {
    std::string case_name = "t1";
    int invoke_llm = 0;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--case" && i + 1 < argc) {
            case_name = argv[++i];
        } else if (arg == "--invoke-llm" && i + 1 < argc) {
            invoke_llm = std::atoi(argv[++i]);
        }
    }

    try {
        const std::string base = repo_root();
        const CaseConfig cfg = parse_case(case_name, base);
        const std::string db_path = base + "/data/test_third_party.db";
        const std::string dsn = "sqlite:///" + db_path;
        const std::string source_file = cfg.source_file;

        sqlite3* db = nullptr;
        if (sqlite3_open(db_path.c_str(), &db) != SQLITE_OK) {
            throw std::runtime_error(std::string("sqlite open failed: ") + sqlite3_errmsg(db));
        }
        init_schema(db);
        import_log_file(db, cfg.log_file, source_file);
        sqlite3_close(db);

        IndustrialAgentDefectRequest req{};
        req.time_start_iso = cfg.time_start.c_str();
        req.time_end_iso = cfg.time_end.c_str();
        req.question = "该时段检测异常与 NG 原因是什么？如何排查？";
        req.invoke_llm = invoke_llm;
        req.db_dsn = dsn.c_str();
        req.log_source_file = source_file.c_str();

        const char* out = industrial_agent_analyze_defect(&req);
        if (!out) {
            std::cerr << "null response from industrial_agent_analyze_defect\n";
            return 1;
        }

        const std::string result(out);
        const std::string out_path = base + "/data/cpp_e2e_" + cfg.name + ".json";
        {
            std::ofstream ofs(out_path);
            ofs << result;
        }
        std::cout << "Wrote " << out_path << "\n";

        if (result.find("\"error\"") != std::string::npos && result.find("invalid_argument") == std::string::npos) {
            // Stats-only errors still fail; LLM errors are embedded in result as llm_error.
            if (result.find("llm_error") == std::string::npos) {
                std::cerr << "API returned error JSON\n";
                industrial_agent_free_string(out);
                return 2;
            }
        }

        if (!json_has_int(result, "total_caps", cfg.expect_caps)) {
            std::cerr << "FAIL: expected total_caps=" << cfg.expect_caps << "\n";
            industrial_agent_free_string(out);
            return 3;
        }
        if (!json_has_int(result, "ng_count", cfg.expect_ng)) {
            std::cerr << "FAIL: expected ng_count=" << cfg.expect_ng << "\n";
            industrial_agent_free_string(out);
            return 4;
        }

        if (invoke_llm) {
            if (result.find("llm_answer") == std::string::npos) {
                if (result.find("llm_error") != std::string::npos) {
                    std::cerr << "WARN: invoke_llm=1 but LLM failed (stats OK)\n";
                } else {
                    std::cerr << "FAIL: invoke_llm=1 but no llm_answer in response\n";
                    industrial_agent_free_string(out);
                    return 5;
                }
            } else {
                std::cout << "LLM answer present\n";
            }
        }

        std::cout << "PASS " << cfg.name << ": total_caps=" << cfg.expect_caps
                  << " ng_count=" << cfg.expect_ng << "\n";
        industrial_agent_free_string(out);
        return 0;
    } catch (const std::exception& ex) {
        std::cerr << "simulator error: " << ex.what() << "\n";
        return 10;
    }
}
