#include "schemas/planner_decision.h"

namespace industrial_agent {

void PlannerDecision::validate() const {
    if (intent == INTENT_MATH_EXPRESSION) {
        if (!expression.has_value() || expression->empty()) {
            throw std::runtime_error("intent=math_expression 时 expression 不能为空");
        }
        return;
    }
    if (intent == INTENT_GENERAL_CHAT) {
        return;
    }
    if (intent == INTENT_PRODUCTION_ANALYSIS) {
        if (!analysis_goal.has_value() || analysis_goal->empty()) {
            throw std::runtime_error("intent=production_analysis 时 analysis_goal 不能为空");
        }
        if (!steps.has_value() || steps->empty()) {
            throw std::runtime_error("intent=production_analysis 时 steps 不能为空");
        }
        if (!required_fields.has_value() || required_fields->empty()) {
            throw std::runtime_error("intent=production_analysis 时 required_fields 不能为空");
        }
        return;
    }
    throw std::runtime_error("Unknown intent: " + intent);
}

json PlannerDecision::to_json() const {
    json j;
    j["intent"] = intent;
    if (expression) j["expression"] = *expression;
    if (analysis_goal) j["analysis_goal"] = *analysis_goal;
    if (steps) {
        j["steps"] = json::array();
        for (size_t i = 0; i < steps->size(); ++i) {
            j["steps"].push_back((*steps)[i].to_json());
        }
    }
    if (required_fields) {
        j["required_fields"] = json::array();
        for (size_t i = 0; i < required_fields->size(); ++i) {
            j["required_fields"].push_back((*required_fields)[i]);
        }
    }
    if (message) j["message"] = *message;
    return j;
}

PlannerDecision PlannerDecision::from_json(const json& j) {
    PlannerDecision dec;
    dec.intent = j.at("intent").get<std::string>();
    if (j.contains("expression") && !j["expression"].is_null()) {
        dec.expression = j["expression"].get<std::string>();
    }
    if (j.contains("analysis_goal") && !j["analysis_goal"].is_null()) {
        dec.analysis_goal = j["analysis_goal"].get<std::string>();
    }
    if (j.contains("steps") && j["steps"].is_array()) {
        dec.steps = List<PlanStep>();
        const json& steps_array = j["steps"];
        for (size_t i = 0; i < steps_array.size(); ++i) {
            dec.steps->push_back(PlanStep::from_json(steps_array[i]));
        }
    }
    if (j.contains("required_fields") && j["required_fields"].is_array()) {
        dec.required_fields = List<String>();
        const json& fields_array = j["required_fields"];
        for (size_t i = 0; i < fields_array.size(); ++i) {
            dec.required_fields->push_back(fields_array[i].get<std::string>());
        }
    }
    if (j.contains("message") && !j["message"].is_null()) {
        dec.message = j["message"].get<std::string>();
    }
    return dec;
}

}
