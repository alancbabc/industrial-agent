#pragma once

#include "schemas/types.h"
#include "schemas/planning_output.h"

namespace industrial_agent {

constexpr const char* INTENT_MATH_EXPRESSION = "math_expression";
constexpr const char* INTENT_PRODUCTION_ANALYSIS = "production_analysis";
constexpr const char* INTENT_DEFECT_DETECTION = "defect_detection";
constexpr const char* INTENT_GENERAL_CHAT = "general_chat";

enum class IntentType {
    GENERAL_CHAT,
    MATH_EXPRESSION,
    PRODUCTION_ANALYSIS
};

struct PlannerDecision {
    String intent;
    Optional<String> expression;
    Optional<String> analysis_goal;
    Optional<List<PlanStep>> steps;
    Optional<List<String>> required_fields;
    Optional<String> message;
    Optional<String> reasoning;
    Optional<String> time_range_start;
    Optional<String> time_range_end;

    void validate() const;
    json to_json() const;
    static PlannerDecision from_json(const json& j);
};

}
