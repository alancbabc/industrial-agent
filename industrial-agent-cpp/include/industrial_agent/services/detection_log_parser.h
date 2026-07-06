#pragma once

#include "schemas/types.h"

namespace industrial_agent {

struct DetectionRecords {
    json caps;    // array
    json scans;   // array
    json groups;  // array
};

DetectionRecords build_detection_records(
    const List<String>& raw_lines,
    const String& line_id = "CAP-LINE-01",
    const String& device_id = "DETECTOR-01",
    Bool complete_groups_only = true);

json filter_caps(
    const json& caps,
    Optional<Int64> time_range_start_ms = std::nullopt,
    Optional<Int64> time_range_end_ms = std::nullopt,
    Optional<String> group_id = std::nullopt,
    Optional<String> batch_id = std::nullopt,
    Optional<String> camera_uuid = std::nullopt);

}  // namespace industrial_agent
