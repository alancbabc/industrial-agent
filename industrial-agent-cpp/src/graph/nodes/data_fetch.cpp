#include "graph/nodes/data_fetch.h"
#include "services/backend.h"
#include "core/config.h"

namespace industrial_agent {

NodeName DATA_FETCH_node(AgentState& state) {
    ExecutionStep step1;
    step1.step = 4;
    step1.phase = "data_fetch";
    step1.description = "Fetch production data from backend";
    state.execution_steps.push_back(step1);

    try {
        ToolTraceEntry trace;
        trace.name = "fetch_production_backend_data";
        trace.ok = true;

        const auto& settings = get_settings();
        auto backend = create_backend_client(
            settings.backend_mode,
            settings.backend_base_url,
            settings.backend_fetch_path,
            settings.backend_timeout_seconds,
            settings.backend_max_retries
        );

        DataRequest req;
        req.request_id = state.request_id;
        req.intent = "production_analysis";
        if (state.planner_decision.required_fields.has_value()) {
            req.required_fields = *state.planner_decision.required_fields;
        }

        Map<String, String> context;
        context["session_id"] = state.session_id;

        state.backend_data_obj = backend->fetch_data(req, context);
        state.backend_data = state.backend_data_obj->to_json();
        trace.output = state.backend_data;

        delete backend;

        state.tool_trace.push_back(trace);

        ExecutionStep step2;
        step2.step = 5;
        step2.phase = "data_fetch";
        step2.description = "Data fetch completed";
        state.execution_steps.push_back(step2);

    } catch (const std::exception& e) {
        ToolTraceEntry trace;
        trace.name = "fetch_production_backend_data";
        trace.ok = false;
        trace.error = e.what();
        state.tool_trace.push_back(trace);
        state.error = e.what();
    }

    return NodeName::COMPUTE_PRODUCTION;
}

}
