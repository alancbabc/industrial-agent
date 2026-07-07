#include "c_api/defect_analysis.h"

#include "agent/runner.h"
#include "schemas/defect_request.h"
#include "services/defect_analysis_run.h"

#include <cstring>
#include <new>
#include <stdexcept>
#include <string>

namespace {

char* copy_string(const std::string& s) {
    char* out = new (std::nothrow) char[s.size() + 1];
    if (!out) {
        return nullptr;
    }
    std::memcpy(out, s.c_str(), s.size() + 1);
    return out;
}

char* error_json(const char* code, const char* message) {
    nlohmann::json j = {{"error", code}, {"message", message}};
    return copy_string(j.dump());
}

}  // namespace

extern "C" INDUSTRIAL_AGENT_API const char* INDUSTRIAL_AGENT_CALL industrial_agent_analyze_defect(
    const IndustrialAgentDefectRequest* req) {
    if (!req || !req->time_start_iso || !req->time_end_iso || !req->db_dsn || !req->log_source_file) {
        return error_json("invalid_argument", "missing required fields");
    }

    try {
        industrial_agent::DefectAnalysisRunRequest run_req;
        run_req.time_start_iso = req->time_start_iso;
        run_req.time_end_iso = req->time_end_iso;
        run_req.question = req->question ? req->question : "该时段检测异常与 NG 原因是什么？如何排查？";
        run_req.invoke_llm = req->invoke_llm != 0;
        run_req.db_dsn = req->db_dsn;
        run_req.log_source_file = req->log_source_file;
        if (req->line_id && req->line_id[0]) {
            run_req.line_id = req->line_id;
        }
        if (req->device_id && req->device_id[0]) {
            run_req.device_id = req->device_id;
        }
        if (req->batch_id && req->batch_id[0]) {
            run_req.batch_id = req->batch_id;
        }
        if (req->group_id && req->group_id[0]) {
            run_req.group_id = req->group_id;
        }
        if (req->camera_uuid && req->camera_uuid[0]) {
            run_req.camera_uuid = req->camera_uuid;
        }

        const nlohmann::json result = industrial_agent::run_defect_analysis(run_req);
        return copy_string(result.dump());
    } catch (const std::exception& ex) {
        const char* err = "internal_error";
        const std::string msg = ex.what();
        if (msg.find("sqlite") != std::string::npos || msg.find("database") != std::string::npos) {
            err = "db_error";
        } else if (msg.find("DASHSCOPE") != std::string::npos || msg.find("LLM") != std::string::npos) {
            err = "llm_error";
        } else if (msg.find("解析") != std::string::npos) {
            err = "parse_error";
        }
        return error_json(err, ex.what());
    }
}

extern "C" INDUSTRIAL_AGENT_API const char* INDUSTRIAL_AGENT_CALL industrial_agent_chat(
    const char* request_json) {
    if (!request_json) {
        return error_json("invalid_argument", "request_json is null");
    }
    try {
        nlohmann::json req = nlohmann::json::parse(request_json);
        const std::string message = req.value("message", "");
        if (message.empty()) {
            return error_json("invalid_argument", "message is required");
        }
        const std::string request_id = req.value("request_id", "");
        const std::string session_id = req.value("session_id", "default");

        industrial_agent::Optional<industrial_agent::SessionContext> ctx;
        if (req.contains("context") && req["context"].is_object()) {
            ctx = industrial_agent::SessionContext::from_json(req["context"]);
        }

        industrial_agent::ChatResponse response = industrial_agent::run_agent_turn(
            message, session_id, ctx, request_id);
        return copy_string(response.to_json().dump());
    } catch (const std::exception& ex) {
        return error_json("internal_error", ex.what());
    }
}

extern "C" INDUSTRIAL_AGENT_API void INDUSTRIAL_AGENT_CALL industrial_agent_free_string(const char* s) {
    delete[] s;
}
