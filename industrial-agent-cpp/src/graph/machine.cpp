#include "graph/machine.h"
#include "graph/state.h"
#include "graph/nodes/planner.h"
#include "graph/nodes/orchestrator.h"
#include "graph/nodes/math_executor.h"
#include "graph/nodes/data_fetch.h"
#include "graph/nodes/compute_production.h"
#include "graph/nodes/answer_production.h"
#include "graph/nodes/defect_pipeline.h"
#include "graph/nodes/general_chat.h"
#include "core/session_store.h"
#include "core/debug_dump.h"
#include "operators/production.h"
#include <set>

namespace industrial_agent {

// Forward declarations for node functions defined later in this file
NodeName END_node(AgentState& state);
NodeName ROUTER_node(AgentState& state);

AgentStateMachine::AgentStateMachine(QwenClient* llm_client, BackendClient* backend_client)
    : llm_client_(llm_client), backend_client_(backend_client) {
    build_graph();
}

void AgentStateMachine::build_graph() {
    nodes_.emplace(NodeName::PLANNER, NodeDef("planner", PLANNER_node));
    nodes_.emplace(NodeName::ORCHESTRATOR, NodeDef("orchestrator", ORCHESTRATOR_node, route_orchestrator));
    nodes_.emplace(NodeName::MATH_EXECUTOR, NodeDef("math_executor", MATH_EXECUTOR_node));
    nodes_.emplace(NodeName::DATA_FETCH, NodeDef("data_fetch", DATA_FETCH_node));
    nodes_.emplace(NodeName::COMPUTE_PRODUCTION, NodeDef("compute_production", COMPUTE_PRODUCTION_node));
    nodes_.emplace(NodeName::ANSWER_PRODUCTION, NodeDef("answer_production", ANSWER_PRODUCTION_node));
    nodes_.emplace(NodeName::DEFECT_PIPELINE, NodeDef("defect_pipeline", DEFECT_PIPELINE_node));
    nodes_.emplace(NodeName::GENERAL_CHAT, NodeDef("general_chat", GENERAL_CHAT_node));
    nodes_.emplace(NodeName::ROUTER, NodeDef("router", ROUTER_node));
    nodes_.emplace(NodeName::END, NodeDef("end", END_node));
}

NodeName AgentStateMachine::execute_node(NodeName node, AgentState& state) {
    auto it = nodes_.find(node);
    if (it == nodes_.end()) {
        throw std::runtime_error("Unknown node: " + node_name_to_string(node));
    }
    return it->second.func(state);
}

ChatResponse AgentStateMachine::run(const String& user_message,
                                    const String& session_id,
                                    const Optional<SessionContext>& incoming_context,
                                    const String& request_id) {
    AgentState state;
    state.request_id = request_id;
    state.user_message = user_message;
    state.session_id = session_id;

    auto merged_context = merge_context(session_id, incoming_context);

    if (!merged_context.empty()) {
        SessionContext ctx;
        if (merged_context.count("batch_id")) ctx.batch_id = merged_context.at("batch_id");
        if (merged_context.count("line_id")) ctx.line_id = merged_context.at("line_id");
        if (merged_context.count("machine_id")) ctx.machine_id = merged_context.at("machine_id");
    }

    try {
        NodeName current = NodeName::PLANNER;
        std::set<NodeName> visited;
        const Int MAX_STEPS = 20;
        Int step = 0;

        while (current != NodeName::END && step < MAX_STEPS) {
            if (visited.count(current)) {
                throw std::runtime_error("State machine loop detected: " + node_name_to_string(current));
            }
            visited.insert(current);
            current = execute_node(current, state);
            step++;
        }

        if (step >= MAX_STEPS) {
            throw std::runtime_error("State machine exceeded maximum steps");
        }

        auto updates = extract_updates_from_final_state(state.to_json());
        persist_context(session_id, updates);

        DebugDump::get().dump_turn_artifacts(
            request_id,
            state.to_json(),
            build_chat_response(state, session_id),
            json{{"steps", step}}
        );

        return build_chat_response(state, session_id);

    } catch (const std::exception& e) {
        state.error = e.what();
        ChatResponse resp;
        resp.request_id = state.request_id;
        resp.session_id = session_id;
        resp.error = e.what();
        resp.answer = "Sorry, an error occurred while processing your request.";
        return resp;
    }
}

String AgentStateMachine::node_name_to_string(NodeName node) {
    switch (node) {
        case NodeName::PLANNER: return "planner";
        case NodeName::ORCHESTRATOR: return "orchestrator";
        case NodeName::MATH_EXECUTOR: return "math_executor";
        case NodeName::DATA_FETCH: return "data_fetch";
        case NodeName::COMPUTE_PRODUCTION: return "compute_production";
        case NodeName::ANSWER_PRODUCTION: return "answer_production";
        case NodeName::DEFECT_PIPELINE: return "defect_pipeline";
        case NodeName::GENERAL_CHAT: return "general_chat";
        case NodeName::ROUTER: return "router";
        case NodeName::END: return "end";
        default: return "unknown";
    }
}

NodeName AgentStateMachine::route_orchestrator(const AgentState& state) {
    if (state.planner_decision.intent.empty()) {
        throw std::runtime_error("Orchestrator requires Planner to be executed first");
    }

    const String& intent = state.planner_decision.intent;

    if (intent == INTENT_MATH_EXPRESSION) {
        return NodeName::MATH_EXECUTOR;
    } else if (intent == INTENT_PRODUCTION_ANALYSIS) {
        return NodeName::DATA_FETCH;
    } else if (intent == INTENT_DEFECT_DETECTION) {
        return NodeName::DEFECT_PIPELINE;
    } else if (intent == INTENT_GENERAL_CHAT) {
        return NodeName::GENERAL_CHAT;
    }

    throw std::runtime_error("Unknown intent: " + intent);
}

ChatResponse build_chat_response(const AgentState& state, const String& session_id) {
    ChatResponse resp;
    resp.request_id = state.request_id;
    resp.session_id = session_id;
    resp.execution_steps = state.execution_steps;
    
    if (state.task_plan) {
        resp.task_plan = *state.task_plan;
    }
    if (state.data_request) {
        resp.data_request = state.data_request->to_json();
    }
    if (state.backend_data_obj) {
        resp.backend_data = state.backend_data_obj->to_json();
    }
    resp.tool_trace = state.tool_trace;
    if (state.result) {
        resp.result = state.result->to_json();
    }
    resp.answer = state.answer.value_or("");

    if (state.error.has_value()) {
        resp.error = *state.error;
    }

    return resp;
}

NodeName END_node(AgentState& state) {
    (void)state;
    return NodeName::END;
}

NodeName ROUTER_node(AgentState& state) {
    return AgentStateMachine::route_orchestrator(state);
}

json AgentState::to_json() const {
    json j;
    j["request_id"] = request_id;
    j["user_message"] = user_message;
    j["session_id"] = session_id;

    if (planner_decision.intent != "") {
        j["planner_decision"] = planner_decision.to_json();
    }
    if (task_plan) j["task_plan"] = *task_plan;
    if (data_request) j["data_request"] = data_request->to_json();
    if (backend_data_obj) j["backend_data"] = backend_data_obj->to_json();
    if (production_payload) j["production_payload"] = production_payload->to_json();
    if (result) j["result"] = result->to_json();
    if (answer) j["answer"] = *answer;
    if (error) j["error"] = *error;

    j["tool_trace"] = json::array();
    for (size_t i = 0; i < tool_trace.size(); ++i) {
        j["tool_trace"].push_back(tool_trace[i].to_json());
    }

    j["execution_steps"] = json::array();
    for (size_t i = 0; i < execution_steps.size(); ++i) {
        j["execution_steps"].push_back(execution_steps[i].to_json());
    }

    return j;
}

AgentState AgentState::from_json(const json& j) {
    AgentState state;
    state.request_id = j.contains("request_id") ? j["request_id"].get<std::string>() : "";
    state.user_message = j.contains("user_message") ? j["user_message"].get<std::string>() : "";
    state.session_id = j.contains("session_id") ? j["session_id"].get<std::string>() : "default";

    if (j.contains("planner_decision") && !j["planner_decision"].is_null()) {
        state.planner_decision = PlannerDecision::from_json(j["planner_decision"]);
    }
    if (j.contains("task_plan") && !j["task_plan"].is_null()) {
        state.task_plan = j["task_plan"];
    }
    if (j.contains("data_request") && !j["data_request"].is_null()) {
        state.data_request = DataRequest::from_json(j["data_request"]);
    }
    if (j.contains("backend_data") && !j["backend_data"].is_null()) {
        state.backend_data_obj = BackendData::from_json(j["backend_data"]);
    }
    if (j.contains("result") && !j["result"].is_null()) {
        state.result = Result::from_json(j["result"]);
    }
    if (j.contains("answer") && !j["answer"].is_null()) {
        state.answer = j["answer"].get<std::string>();
    }
    if (j.contains("error") && !j["error"].is_null()) {
        state.error = j["error"].get<std::string>();
    }

    if (j.contains("tool_trace") && j["tool_trace"].is_array()) {
        const json& trace_array = j["tool_trace"];
        for (size_t i = 0; i < trace_array.size(); ++i) {
            state.tool_trace.push_back(ToolTraceEntry::from_json(trace_array[i]));
        }
    }

    if (j.contains("execution_steps") && j["execution_steps"].is_array()) {
        const json& steps_array = j["execution_steps"];
        for (size_t i = 0; i < steps_array.size(); ++i) {
            state.execution_steps.push_back(ExecutionStep::from_json(steps_array[i]));
        }
    }

    return state;
}

}
