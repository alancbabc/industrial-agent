#include "graph/nodes/answer_production.h"
#include "llm/qwen_client.h"
#include "core/config.h"

namespace industrial_agent {

static String build_production_answer_prompt(const AgentState& state) {
    std::ostringstream oss;

    oss << "You are an industrial production data analysis assistant. Please generate a professional analysis report based on the following data.\n\n";

    if (state.production_payload) {
        oss << "Analysis Goal: " << state.production_payload->analysis_goal << "\n\n";

        oss << "Production Data:\n" << state.production_payload->backend_summary << "\n\n";

        oss << "Calculated Metrics:\n";
        for (const auto& pair : state.production_payload->metrics) {
            oss << "- " << pair.first << ": " << pair.second << "\n";
        }
        oss << "\n";

        oss << "Observations:\n";
        for (size_t i = 0; i < state.production_payload->observations.size(); ++i) {
            oss << "- " << state.production_payload->observations[i] << "\n";
        }
    }

    oss << "\nPlease generate an analysis report in professional but easy-to-understand language, directly providing conclusions.";
    return oss.str();
}

NodeName ANSWER_PRODUCTION_node(AgentState& state) {
    ExecutionStep step1;
    step1.step = 8;
    step1.phase = "answer_production";
    step1.description = "Generate production analysis answer";
    state.execution_steps.push_back(step1);

    try {
        const auto& settings = get_settings();

        QwenClient llm(
            settings.dashscope_api_key,
            settings.dashscope_base_url,
            settings.qwen_model
        );

        String user_prompt = build_production_answer_prompt(state);

        SessionContext ctx;
        ChatResponse response = llm.answer(user_prompt, json::object(), ctx);
        state.answer = response.answer;

        ExecutionStep step2;
        step2.step = 9;
        step2.phase = "answer_production";
        step2.description = "Answer generation completed";
        state.execution_steps.push_back(step2);

    } catch (const std::exception& e) {
        state.error = e.what();
    }

    return NodeName::END;
}

}
