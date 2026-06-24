#pragma once

#include "schemas/types.h"

namespace industrial_agent {

struct ExecutionPlanStep {
    Int step;
    String action;
    String description;

    json to_json() const;
    static ExecutionPlanStep from_json(const json& j);
};

struct MathTaskPlan {
    static constexpr const char* INTENT = "math_expression";
    String intent = INTENT;
    String expression;

    json to_json() const;
    static MathTaskPlan from_json(const json& j);
};

struct ProductionTaskPlan {
    static constexpr const char* INTENT = "production_analysis";
    String intent = INTENT;
    String analysis_goal;
    List<ExecutionPlanStep> steps;
    List<String> required_fields;

    json to_json() const;
    static ProductionTaskPlan from_json(const json& j);
};

struct GeneralChatPlan {
    static constexpr const char* INTENT = "general_chat";
    String intent = INTENT;
    String message;

    json to_json() const;
    static GeneralChatPlan from_json(const json& j);
};

using TaskPlan = Variant<MathTaskPlan, ProductionTaskPlan, GeneralChatPlan>;

class TaskPlanHelper {
public:
    static String get_intent(const json& j);
    static json to_json(const TaskPlan& plan);
    static TaskPlan from_json(const json& j);
};

}
