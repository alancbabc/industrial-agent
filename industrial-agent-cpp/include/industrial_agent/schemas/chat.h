#pragma once

#include "schemas/types.h"

namespace industrial_agent {

struct ExecutionStep {
    Int step;
    String phase;
    String description;

    json to_json() const;
    static ExecutionStep from_json(const json& j);
};

struct ToolTraceEntry {
    String name;
    Optional<Map<String, json>> arguments;
    bool ok;
    Optional<json> output;
    Optional<String> error;

    json to_json() const;
    static ToolTraceEntry from_json(const json& j);
};

struct Message {
    String role;
    String content;
    Optional<String> name;

    json to_json() const;
    static Message from_json(const json& j);
};

struct ChatResponse {
    String request_id;
    String session_id;
    json resolved_session;
    List<ExecutionStep> execution_steps;
    List<ToolTraceEntry> tool_trace;
    String answer;
    Optional<json> task_plan;
    Optional<json> data_request;
    Optional<json> backend_data;
    Optional<json> result;
    Optional<String> error;

    json to_json() const;
    static ChatResponse from_json(const json& j);
};

}
