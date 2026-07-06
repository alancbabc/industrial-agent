#pragma once

#include <functional>
#include "schemas/types.h"
#include "schemas/chat.h"
#include "schemas/task_plan.h"
#include "schemas/data_request.h"
#include "schemas/backend_data.h"
#include "schemas/result.h"
#include "schemas/planner_decision.h"
#include "schemas/planning_output.h"
#include "operators/production.h"

namespace industrial_agent {

enum class NodeName {
    PLANNER,
    ORCHESTRATOR,
    MATH_EXECUTOR,
    DATA_FETCH,
    COMPUTE_PRODUCTION,
    ANSWER_PRODUCTION,
    DEFECT_PIPELINE,
    GENERAL_CHAT,
    ROUTER,
    END
};

struct AgentState {
    String session_id;
    String user_input;
    String user_message;
    String request_id;
    json context;
    ChatResponse response;
    TaskPlan plan;
    json backend_data;
    json computed_metrics;
    json debug_info;
    List<String> execution_log;
    
    PlannerDecision planner_decision;
    Optional<String> answer;
    List<ExecutionStep> execution_steps;
    Optional<String> error;
    
    Optional<json> task_plan;
    Optional<DataRequest> data_request;
    Optional<BackendData> backend_data_obj;
    Optional<ProductionPayload> production_payload;
    Optional<json> defect_detection_payload;
    Optional<Result> result;
    List<ToolTraceEntry> tool_trace;
    
    json to_json() const;
    static AgentState from_json(const json& j);
};

using NodeFunc = std::function<NodeName(AgentState&)>;
using RouteFunc = std::function<NodeName(const AgentState&)>;

struct NodeDef {
    String name;
    NodeFunc func;
    RouteFunc router;
    
    NodeDef(const String& n, NodeFunc f, RouteFunc r = nullptr) 
        : name(n), func(f), router(r) {}
};

}
