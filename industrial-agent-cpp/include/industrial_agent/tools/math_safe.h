#pragma once

#include "schemas/types.h"

namespace industrial_agent {

Variant<Int, Double> safe_eval_math(const String& expression);

}
