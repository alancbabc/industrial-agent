#include "graph/nodes/planner.h"
#include "llm/qwen_client.h"
#include "core/config.h"
#include <sstream>

namespace industrial_agent {

static String build_planner_system_prompt() {
    std::stringstream ss;
    ss << "You are an intelligent industrial assistant task planner.\n";
    ss << "Based on user input, identify user intent and output structured task plan.\n\n";
    ss << "Supported intents:\n";
    ss << "1. math_expression - Safe arithmetic expression evaluation\n";
    ss << "2. production_analysis - Production data analysis\n";
    ss << "3. general_chat - General conversation\n\n";
    ss << "For math_expression intent:\n";
    ss << "- Extract expression directly\n";
    ss << "- Response format: {\"intent\": \"math_expression\", \"expression\": \"expr\"}\n\n";
    ss << "For production_analysis intent:\n";
    ss << "- Analyze production metrics user wants to know\n";
    ss << "- Response format with intent, analysis_goal, steps, required_fields\n\n";
    ss << "For general_chat intent:\n";
    ss << "- Pass through to general chat node\n";
    ss << "- Response format: {\"intent\": \"general_chat\", \"message\": \"user message\"}\n";
    return ss.str();
}

NodeName PLANNER_node(AgentState& state) {
    const auto& settings = get_settings();

    QwenClient llm(
        settings.dashscope_api_key,
        settings.dashscope_base_url,
        settings.qwen_model
    );

    ExecutionStep step1;
    step1.step = 1;
    step1.phase = "planner";
    step1.description = "Start parsing user intent";
    state.execution_steps.push_back(step1);

    String user_prompt = state.user_message;

    try {
        SessionContext ctx;
        auto decision = llm.plan(user_prompt, ctx);

        state.planner_decision = decision;

        if (decision.intent == INTENT_PRODUCTION_ANALYSIS) {
            json plan_json = json::object();
            plan_json["intent"] = decision.intent;
            if (decision.analysis_goal.has_value()) {
                plan_json["analysis_goal"] = *decision.analysis_goal;
            }
            state.task_plan = plan_json;
        } else if (decision.intent == INTENT_MATH_EXPRESSION) {
            json plan_json = json::object();
            plan_json["intent"] = decision.intent;
            if (decision.expression.has_value()) {
                plan_json["expression"] = *decision.expression;
            }
            state.task_plan = plan_json;
        } else if (decision.intent == INTENT_GENERAL_CHAT) {
            json plan_json = json::object();
            plan_json["intent"] = decision.intent;
            if (decision.message.has_value()) {
                plan_json["message"] = *decision.message;
            }
            state.task_plan = plan_json;
        }

        ExecutionStep step2;
        step2.step = 2;
        step2.phase = "planner";
        step2.description = "Intent parsing completed: " + decision.intent;
        state.execution_steps.push_back(step2);

    } catch (const std::exception& e) {
        state.error = e.what();
    }

    return NodeName::ORCHESTRATOR;
}

}