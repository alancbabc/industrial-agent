#pragma once

#include "schemas/types.h"
#include <optional>

namespace industrial_agent {

/** Aggregate cap-level records into BackendData-shaped JSON. */
json aggregate_defect_records(
    const json& records,
    const json& meta = json::object(),
    const std::optional<json>& scans = std::nullopt,
    const std::optional<json>& groups = std::nullopt);

/** Build reproducible defect metrics from BackendData-shaped JSON. */
json build_defect_metrics(const json& backend_data);

/** Build explanatory observation strings from backend data and metrics. */
json build_defect_observations(const json& backend_data, const json& metrics);

/** Package defect-path context for the answer node. */
json build_defect_payload(
    const String& analysis_goal,
    const json& steps,
    const json& backend_data,
    const String& user_message = "");

}  // namespace industrial_agent
