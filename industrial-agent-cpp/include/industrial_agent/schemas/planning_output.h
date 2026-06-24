#pragma once

#include "schemas/types.h"

namespace industrial_agent {

struct PlanStep {
    Int step;
    String action;
    String description;

    json to_json() const;
    static PlanStep from_json(const json& j);
};

struct PlanningOutput {
    String analysis_goal;
    List<PlanStep> steps;
    List<String> required_fields;

    json to_json() const;
    static PlanningOutput from_json(const json& j);
};

}
