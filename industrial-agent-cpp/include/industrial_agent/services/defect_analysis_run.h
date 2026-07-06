#pragma once

#include "schemas/defect_request.h"
#include "schemas/types.h"

namespace industrial_agent {

/**
 * End-to-end defect window analysis (DB fetch → stats → optional LLM).
 * JSON shape matches scripts/run_defect_analysis.py output.
 */
json run_defect_analysis(const DefectAnalysisRunRequest& req);

}  // namespace industrial_agent
