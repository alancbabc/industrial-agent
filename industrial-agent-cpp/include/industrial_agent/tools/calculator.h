#pragma once

#include "schemas/types.h"

namespace industrial_agent {

nlohmann::json invoke_calculator_tool(const String& expression);

}
