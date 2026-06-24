#include "graph/nodes/compute_production.h"
#include "operators/production.h"

namespace industrial_agent {

NodeName COMPUTE_PRODUCTION_node(AgentState& state) {
    if (!state.backend_data_obj.has_value()) {
        state.error = "ComputeProduction requires backend_data to be fetched first";
        return NodeName::END;
    }

    ExecutionStep step1;
    step1.step = 6;
    step1.phase = "compute_production";
    step1.description = "Compute production metrics";
    state.execution_steps.push_back(step1);

    try {
        ToolTraceEntry trace;
        trace.name = "production_operators";
        trace.ok = true;

        List<nlohmann::json> steps;
        if (state.planner_decision.steps.has_value()) {
            for (size_t i = 0; i < state.planner_decision.steps->size(); ++i) {
                steps.push_back((*state.planner_decision.steps)[i].to_json());
            }
        }

        String analysis_goal;
        if (state.planner_decision.analysis_goal.has_value()) {
            analysis_goal = *state.planner_decision.analysis_goal;
        }

        state.production_payload = build_production_payload(
            analysis_goal,
            steps,
            *state.backend_data_obj,
            std::chrono::system_clock::now()
        );

        trace.output = state.production_payload->to_json();
        state.tool_trace.push_back(trace);

        ExecutionStep step2;
        step2.step = 7;
        step2.phase = "compute_production";
        step2.description = "Metrics computation completed";
        state.execution_steps.push_back(step2);

    } catch (const std::exception& e) {
        ToolTraceEntry trace;
        trace.name = "production_operators";
        trace.ok = false;
        trace.error = e.what();
        state.tool_trace.push_back(trace);
        state.error = e.what();
    }

    return NodeName::ANSWER_PRODUCTION;
}

}
