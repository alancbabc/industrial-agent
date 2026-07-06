#pragma once

#include "schemas/types.h"

namespace industrial_agent {

/** Load project background and field hints (docs/BACKGROUND.md when present). */
String load_project_background(Int max_chars = 6000);

/** LLM-friendly stats view: full NG cap detail, OK caps summarized. */
json build_llm_stats_view(const json& detection_stats, Int max_ok_cap_samples = 0);

/** Assemble HumanMessage body for defect fault analysis. */
String build_fault_analysis_prompt(
    const json& payload,
    const String& user_message,
    Int max_ok_cap_samples = 0);

}  // namespace industrial_agent
