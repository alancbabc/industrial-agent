#include "skills/math_expression.h"

namespace industrial_agent {

nlohmann::json run_math_expression_skill(const String& expression) {
    return invoke_calculator_tool(expression);
}

}
