#pragma once

#include "schemas/types.h"
#include <utility>

namespace industrial_agent {

/** Filter scans/groups to the same trigger/group scope as caps. */
std::pair<json, json> filter_scans_and_groups(
    const json& caps,
    const json& scans = json::array(),
    const json& groups = json::array());

/** Aggregate detection statistics across overall / group / camera / scan dimensions. */
json build_detection_stats(
    const json& caps,
    const json& scans = json::array(),
    const json& groups = json::array(),
    const json& meta = json::object());

}  // namespace industrial_agent
