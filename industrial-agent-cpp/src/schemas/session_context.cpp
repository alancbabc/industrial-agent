#include "schemas/session_context.h"

namespace industrial_agent {

Map<String, String> SessionContext::non_empty_items() const {
    Map<String, String> result;
    if (batch_id.has_value() && !batch_id->empty()) {
        result["batch_id"] = *batch_id;
    }
    if (line_id.has_value() && !line_id->empty()) {
        result["line_id"] = *line_id;
    }
    if (machine_id.has_value() && !machine_id->empty()) {
        result["machine_id"] = *machine_id;
    }
    return result;
}

nlohmann::json SessionContext::to_json() const {
    nlohmann::json j;
    if (batch_id) j["batch_id"] = *batch_id;
    if (line_id) j["line_id"] = *line_id;
    if (machine_id) j["machine_id"] = *machine_id;
    return j;
}

SessionContext SessionContext::from_json(const nlohmann::json& j) {
    SessionContext ctx;
    if (j.contains("batch_id") && !j["batch_id"].is_null()) {
        ctx.batch_id = j["batch_id"].get<std::string>();
    }
    if (j.contains("line_id") && !j["line_id"].is_null()) {
        ctx.line_id = j["line_id"].get<std::string>();
    }
    if (j.contains("machine_id") && !j["machine_id"].is_null()) {
        ctx.machine_id = j["machine_id"].get<std::string>();
    }
    return ctx;
}

}
