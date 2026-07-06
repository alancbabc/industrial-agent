#include "schemas/planning_output.h"

namespace industrial_agent {

json PlanStep::to_json() const {
    json j;
    j["step"] = step;
    j["action"] = action;
    j["description"] = description;
    return j;
}

PlanStep PlanStep::from_json(const json& j) {
    PlanStep s;
    s.step = j.at("step").get<Int>();
    s.action = j.at("action").get<std::string>();
    s.description = j.at("description").get<std::string>();
    return s;
}

json PlanningOutput::to_json() const {
    json j;
    j["analysis_goal"] = analysis_goal;
    j["steps"] = json::array();
    for (size_t i = 0; i < steps.size(); ++i) {
        j["steps"].push_back(steps[i].to_json());
    }
    j["required_fields"] = json::array();
    for (size_t i = 0; i < required_fields.size(); ++i) {
        j["required_fields"].push_back(required_fields[i]);
    }
    return j;
}

PlanningOutput PlanningOutput::from_json(const json& j) {
    PlanningOutput out;
    out.analysis_goal = j.at("analysis_goal").get<std::string>();
    if (j.contains("steps") && j["steps"].is_array()) {
        const json& steps_array = j["steps"];
        for (size_t i = 0; i < steps_array.size(); ++i) {
            out.steps.push_back(PlanStep::from_json(steps_array[i]));
        }
    }
    if (j.contains("required_fields") && j["required_fields"].is_array()) {
        const json& fields_array = j["required_fields"];
        for (size_t i = 0; i < fields_array.size(); ++i) {
            out.required_fields.push_back(fields_array[i].get<std::string>());
        }
    }
    return out;
}

}
