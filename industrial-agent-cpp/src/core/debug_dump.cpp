#include "core/debug_dump.h"
#include <fstream>
#include <filesystem>
#include <algorithm>
#include <regex>

namespace industrial_agent {

namespace fs = std::filesystem;

static String get_env(const String& key, const String& default_val = "") {
    const char* val = std::getenv(key.c_str());
    return val ? String(val) : default_val;
}

DebugDump::DebugDump() {
    enabled_ = get_env("INDUSTRIAL_AGENT_DUMP_JSON", "1") != "0";
    dump_dir_ = get_env("INDUSTRIAL_AGENT_DUMP_DIR", "");
    retain_limit_ = []() {
        String v = get_env("INDUSTRIAL_AGENT_DUMP_RETAIN", "200");
        try { return std::stoi(v); }
        catch (...) { return 200; }
    }();
}

DebugDump& DebugDump::get() {
    static DebugDump instance;
    return instance;
}

void DebugDump::set_enabled(bool enabled) { enabled_ = enabled; }
void DebugDump::set_dump_dir(const String& dir) { dump_dir_ = dir; }
void DebugDump::set_retain_limit(Int limit) { retain_limit_ = limit; }

String DebugDump::safe_name(const String& name) {
    std::regex re("[^a-zA-Z0-9._-]+");
    String result = std::regex_replace(name, re, "_");
    result = result.empty() ? "artifact" : result;
    size_t i = result.find_first_not_of("_-");
    if (i > 0) result = result.substr(i);
    return result;
}

void DebugDump::cleanup_old_dirs() {
    if (retain_limit_ <= 0 || !fs::exists(dump_dir_)) return;

    std::vector<fs::path> dirs;
    for (const auto& entry : fs::directory_iterator(dump_dir_)) {
        if (entry.is_directory()) {
            dirs.push_back(entry.path());
        }
    }

    if (dirs.size() <= static_cast<size_t>(retain_limit_)) return;

    std::sort(dirs.begin(), dirs.end(),
              [](const fs::path& a, const fs::path& b) {
                  return fs::last_write_time(a) > fs::last_write_time(b);
              });

    for (size_t i = retain_limit_; i < dirs.size(); ++i) {
        fs::remove_all(dirs[i]);
    }
}

void DebugDump::dump_json_artifact(const String& request_id, const String& name, const nlohmann::json& payload) {
    if (!enabled_) return;

    fs::path base = dump_dir_.empty() ? fs::current_path() / "industrial-agent-debug" : fs::path(dump_dir_);
    base = base / safe_name(request_id);
    fs::create_directories(base);

    String filename = safe_name(name) + ".json";
    std::ofstream ofs(base / filename);
    if (ofs.is_open()) {
        ofs << payload.dump(2);
    }
}

void DebugDump::dump_turn_artifacts(
    const String& request_id,
    const nlohmann::json& state,
    const ChatResponse& response,
    const Optional<nlohmann::json>& summary
) {
    if (!enabled_) return;

    fs::path base = dump_dir_.empty() ? fs::current_path() / "industrial-agent-debug" : fs::path(dump_dir_);
    if (!fs::exists(base)) {
        fs::create_directories(base);
    }
    cleanup_old_dirs();

    if (summary.has_value()) {
        dump_json_artifact(request_id, "00_run_summary", *summary);
    }

    if (state.contains("task_plan") && !state["task_plan"].is_null()) {
        dump_json_artifact(request_id, "01_task_plan", state["task_plan"]);
    }
    if (state.contains("data_request") && !state["data_request"].is_null()) {
        dump_json_artifact(request_id, "02_data_request", state["data_request"]);
    }
    if (state.contains("backend_data") && !state["backend_data"].is_null()) {
        dump_json_artifact(request_id, "03_backend_data", state["backend_data"]);
    }
    if (state.contains("tool_trace") && !state["tool_trace"].is_null()) {
        dump_json_artifact(request_id, "04_tool_trace", state["tool_trace"]);
    }
    if (state.contains("execution_steps") && !state["execution_steps"].is_null()) {
        dump_json_artifact(request_id, "05_execution_steps", state["execution_steps"]);
    }
    if (state.contains("result") && !state["result"].is_null()) {
        dump_json_artifact(request_id, "06_result", state["result"]);
    }
    if (state.contains("production_analysis_payload") && !state["production_analysis_payload"].is_null()) {
        dump_json_artifact(request_id, "07_production_analysis_payload", state["production_analysis_payload"]);
    }

    dump_json_artifact(request_id, "99_chat_response", response.to_json());
}

}
