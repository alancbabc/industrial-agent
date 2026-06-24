#include "graph/nodes/math_executor.h"
#include "skills/math_expression.h"
#include "core/session_store.h"
#include <sstream>

namespace industrial_agent {

NodeName MATH_EXECUTOR_node(AgentState& state) {
    if (!state.planner_decision.expression.has_value()) {
        state.error = "MathExecutor requires a valid expression";
        return NodeName::END;
    }

    const String& expression = *state.planner_decision.expression;

    ExecutionStep step1;
    step1.step = 4;
    step1.phase = "math_executor";
    step1.description = "Executing math expression: " + expression;
    state.execution_steps.push_back(step1);

    try {
        ToolTraceEntry trace;
        trace.name = "safe_calculator";
        trace.ok = true;
        
        Map<String, json> args;
        args["expression"] = expression;
        trace.arguments = args;

        auto result = run_math_expression_skill(expression);

        trace.output = result;
        state.tool_trace.push_back(trace);

        auto now = std::chrono::system_clock::now();
        auto data_ts = std::chrono::system_clock::to_time_t(now);

        Map<String, nlohmann::json> extra;
        extra["expression"] = expression;
        extra["result"] = result;

        state.result = Result::build(now, std::chrono::system_clock::from_time_t(data_ts), extra);

        std::stringstream ss;
        ss << expression << " = " << result.dump();
        state.answer = ss.str();

        ExecutionStep step2;
        step2.step = 5;
        step2.phase = "math_executor";
        step2.description = "Calculation completed";
        state.execution_steps.push_back(step2);

    } catch (const std::exception& e) {
        ToolTraceEntry trace;
        trace.name = "safe_calculator";
        trace.ok = false;
        
        Map<String, json> args;
        args["expression"] = expression;
        trace.arguments = args;
        
        trace.error = e.what();
        state.tool_trace.push_back(trace);
        state.error = e.what();
    }

    return NodeName::END;
}

}