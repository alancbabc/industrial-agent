#include "tools/calculator.h"
#include "tools/math_safe.h"

namespace industrial_agent {

nlohmann::json invoke_calculator_tool(const String& expression) {
    Variant<Int, Double> result = safe_eval_math(expression);

    nlohmann::json output;
    if (std::holds_alternative<Int>(result)) {
        output["value"] = std::get<Int>(result);
    } else {
        output["value"] = std::get<Double>(result);
    }
    output["expression"] = expression;
    output["tool"] = "safe_calculator";
    return output;
}

}
