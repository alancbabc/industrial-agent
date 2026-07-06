#include "graph/nodes/defect_pipeline.h"

#include "core/config.h"
#include "schemas/defect_request.h"
#include "services/defect_analysis_run.h"

namespace industrial_agent {

NodeName DEFECT_PIPELINE_node(AgentState& state) {
    ExecutionStep step;
    step.step = static_cast<Int>(state.execution_steps.size() + 1);
    step.phase = "analyzer";
    step.description = "Defect pipeline: DB fetch, stats, optional LLM";
    state.execution_steps.push_back(step);

    try {
        const AppSettings& settings = get_settings();
        DefectAnalysisRunRequest req;
        req.time_start_iso = state.planner_decision.time_range_start.value_or("2026-06-14T02:45:50+08:00");
        req.time_end_iso = state.planner_decision.time_range_end.value_or("2026-06-14T02:46:15+08:00");
        req.question = state.user_message;
        req.invoke_llm = true;
        req.db_dsn = settings.db_dsn;
        req.log_source_file = settings.db_log_source_file;
        req.backend_mode = settings.backend_mode;

        const json result = run_defect_analysis(req);
        state.defect_detection_payload = result;
        state.backend_data = result;
        if (result.contains("llm_answer") && result["llm_answer"].is_string()) {
            state.answer = result["llm_answer"].get<std::string>();
        } else if (result.contains("observations") && result["observations"].is_array()) {
            String joined;
            for (const auto& line : result["observations"]) {
                if (!joined.empty()) joined += "\n";
                joined += line.get<std::string>();
            }
            state.answer = joined;
        } else {
            state.answer = result.dump(2);
        }
    } catch (const std::exception& ex) {
        state.error = ex.what();
        state.answer = String("缺陷分析失败: ") + ex.what();
    }

    return NodeName::END;
}

}  // namespace industrial_agent
