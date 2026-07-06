#include "schemas/chat.h"

namespace industrial_agent {

json ExecutionStep::to_json() const {
    json j;
    j["step"] = step;
    j["phase"] = phase;
    j["description"] = description;
    return j;
}

ExecutionStep ExecutionStep::from_json(const json& j) {
    ExecutionStep s;
    s.step = j.at("step").get<Int>();
    s.phase = j.at("phase").get<std::string>();
    s.description = j.at("description").get<std::string>();
    return s;
}

json ToolTraceEntry::to_json() const {
    json j;
    j["name"] = name;
    if (arguments) {
        j["arguments"] = json::object();
        for (const auto& pair : *arguments) {
            j["arguments"][pair.first] = pair.second;
        }
    }
    j["ok"] = ok;
    if (output) j["output"] = *output;
    if (error) j["error"] = *error;
    return j;
}

ToolTraceEntry ToolTraceEntry::from_json(const json& j) {
    ToolTraceEntry e;
    e.name = j.at("name").get<std::string>();
    if (j.contains("arguments") && !j["arguments"].is_null()) {
        e.arguments = Map<String, json>();
        for (const auto& item : j["arguments"].items()) {
            (*e.arguments)[item.key()] = item.value();
        }
    }
    e.ok = j.contains("ok") ? j["ok"].get<bool>() : true;
    if (j.contains("output") && !j["output"].is_null()) {
        e.output = j["output"];
    }
    if (j.contains("error") && !j["error"].is_null()) {
        e.error = j["error"].get<std::string>();
    }
    return e;
}

json Message::to_json() const {
    json j;
    j["role"] = role;
    j["content"] = content;
    if (name) j["name"] = *name;
    return j;
}

Message Message::from_json(const json& j) {
    Message m;
    m.role = j.at("role").get<std::string>();
    m.content = j.at("content").get<std::string>();
    if (j.contains("name") && !j["name"].is_null()) {
        m.name = j["name"].get<std::string>();
    }
    return m;
}

json ChatResponse::to_json() const {
    json j;
    j["request_id"] = request_id;
    j["session_id"] = session_id;
    j["resolved_session"] = resolved_session;
    j["execution_steps"] = json::array();
    for (size_t i = 0; i < execution_steps.size(); ++i) {
        j["execution_steps"].push_back(execution_steps[i].to_json());
    }
    j["tool_trace"] = json::array();
    for (size_t i = 0; i < tool_trace.size(); ++i) {
        j["tool_trace"].push_back(tool_trace[i].to_json());
    }
    j["answer"] = answer;
    if (task_plan) j["task_plan"] = *task_plan;
    if (data_request) j["data_request"] = *data_request;
    if (backend_data) j["backend_data"] = *backend_data;
    if (result) j["result"] = *result;
    if (error) j["error"] = *error;
    return j;
}

ChatResponse ChatResponse::from_json(const json& j) {
    ChatResponse resp;
    resp.request_id = j.at("request_id").get<std::string>();
    resp.session_id = j.contains("session_id") ? j["session_id"].get<std::string>() : "default";
    if (j.contains("resolved_session") && !j["resolved_session"].is_null()) {
        resp.resolved_session = j["resolved_session"];
    }
    if (j.contains("execution_steps") && j["execution_steps"].is_array()) {
        const json& steps_array = j["execution_steps"];
        for (size_t i = 0; i < steps_array.size(); ++i) {
            resp.execution_steps.push_back(ExecutionStep::from_json(steps_array[i]));
        }
    }
    if (j.contains("tool_trace") && j["tool_trace"].is_array()) {
        const json& trace_array = j["tool_trace"];
        for (size_t i = 0; i < trace_array.size(); ++i) {
            resp.tool_trace.push_back(ToolTraceEntry::from_json(trace_array[i]));
        }
    }
    resp.answer = j.contains("answer") ? j["answer"].get<std::string>() : "";
    if (j.contains("task_plan") && !j["task_plan"].is_null()) {
        resp.task_plan = j["task_plan"];
    }
    if (j.contains("data_request") && !j["data_request"].is_null()) {
        resp.data_request = j["data_request"];
    }
    if (j.contains("backend_data") && !j["backend_data"].is_null()) {
        resp.backend_data = j["backend_data"];
    }
    if (j.contains("result") && !j["result"].is_null()) {
        resp.result = j["result"];
    }
    if (j.contains("error") && !j["error"].is_null()) {
        resp.error = j["error"].get<std::string>();
    }
    return resp;
}

}
