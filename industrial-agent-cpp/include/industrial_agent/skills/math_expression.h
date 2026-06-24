#pragma once

#include "schemas/types.h"
#include "tools/calculator.h"

namespace industrial_agent {

nlohmann::json run_math_expression_skill(const String& expression);

}
