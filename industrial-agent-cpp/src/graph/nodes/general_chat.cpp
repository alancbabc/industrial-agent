#include "graph/nodes/general_chat.h"
#include "llm/qwen_client.h"
#include "core/config.h"

namespace industrial_agent {

static String build_general_chat_system_prompt() {
    return "You are a friendly industrial assistant. Answer user's daily questions and casual chat.";
}

NodeName GENERAL_CHAT_node(AgentState& state) {
    ExecutionStep step;
    step.step = 4;
    step.phase = "general_chat";
    step.description = "Process general chat";
    state.execution_steps.push_back(step);

    try {
        QwenClient llm;

        String message = state.user_message;
        if (state.planner_decision.message.has_value()) {
            message = state.planner_decision.message.value();
        }

        auto response = llm.chat(message, {}, get_settings().qwen_chat_temperature);
        state.answer = response.answer;

        ExecutionStep step2;
        step2.step = 5;
        step2.phase = "general_chat";
        step2.description = "Chat processing completed";
        state.execution_steps.push_back(step2);

    } catch (const std::exception& e) {
        state.error = e.what();
    }

    return NodeName::END;
}

}
