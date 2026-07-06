#include "schemas/task_plan.h"

namespace industrial_agent {

json ExecutionPlanStep::to_json() const {
    json j;
    j["step"] = step;
    j["action"] = action;
    j["description"] = description;
    return j;
}

ExecutionPlanStep ExecutionPlanStep::from_json(const json& j) {
    ExecutionPlanStep s;
    s.step = j.at("step").get<Int>();
    s.action = j.at("action").get<std::string>();
    s.description = j.at("description").get<std::string>();
    return s;
}

json MathTaskPlan::to_json() const {
    json j;
    j["intent"] = intent;
    j["expression"] = expression;
    return j;
}

MathTaskPlan MathTaskPlan::from_json(const json& j) {
    MathTaskPlan p;
    p.intent = j.at("intent").get<std::string>();
    p.expression = j.at("expression").get<std::string>();
    return p;
}

json ProductionTaskPlan::to_json() const {
    json j;
    j["intent"] = intent;
    j["analysis_goal"] = analysis_goal;
    j["steps"] = json::array();
    for (const auto& step : steps) {
        j["steps"].push_back(step.to_json());
    }
    return j;
}

ProductionTaskPlan ProductionTaskPlan::from_json(const json& j) {
    ProductionTaskPlan p;
    p.intent = j.at("intent").get<std::string>();
    p.analysis_goal = j.at("analysis_goal").get<std::string>();
    if (j.contains("steps") && j["steps"].is_array()) {
        const json& steps_array = j["steps"];
        for (size_t i = 0; i < steps_array.size(); ++i) {
            p.steps.push_back(ExecutionPlanStep::from_json(steps_array[i]));
        }
    }
    return p;
}

json GeneralChatPlan::to_json() const {
    json j;
    j["intent"] = intent;
    j["message"] = message;
    return j;
}

GeneralChatPlan GeneralChatPlan::from_json(const json& j) {
    GeneralChatPlan p;
    p.intent = j.at("intent").get<std::string>();
    p.message = j.at("message").get<std::string>();
    return p;
}

String TaskPlanHelper::get_intent(const json& j) {
    if (j.contains("intent") && !j["intent"].is_null()) {
        return j["intent"].get<std::string>();
    }
    throw std::runtime_error("intent field is required");
}

json TaskPlanHelper::to_json(const TaskPlan& plan) {
    if (std::holds_alternative<MathTaskPlan>(plan)) {
        return std::get<MathTaskPlan>(plan).to_json();
    } else if (std::holds_alternative<ProductionTaskPlan>(plan)) {
        return std::get<ProductionTaskPlan>(plan).to_json();
    } else if (std::holds_alternative<GeneralChatPlan>(plan)) {
        return std::get<GeneralChatPlan>(plan).to_json();
    }
    throw std::runtime_error("Unknown TaskPlan variant");
}

TaskPlan TaskPlanHelper::from_json(const json& j) {
    String intent = get_intent(j);
    if (intent == MathTaskPlan::INTENT) {
        return MathTaskPlan::from_json(j);
    } else if (intent == ProductionTaskPlan::INTENT) {
        return ProductionTaskPlan::from_json(j);
    } else if (intent == GeneralChatPlan::INTENT) {
        return GeneralChatPlan::from_json(j);
    }
    throw std::runtime_error("Unknown intent: " + intent);
}

}
