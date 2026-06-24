#pragma once

#include "schemas/types.h"

namespace industrial_agent {

using AvailableField = String;

constexpr const char* FIELD_MACHINE_ID = "machine_id";
constexpr const char* FIELD_MACHINE_START_TIME = "machine_start_time";
constexpr const char* FIELD_OUTPUT_COUNT = "output_count";
constexpr const char* FIELD_DOWNTIME_MINUTES = "downtime_minutes";
constexpr const char* FIELD_TARGET_OUTPUT = "target_output";

struct DataRequest {
    String request_id;
    String intent = "production_analysis";
    List<AvailableField> required_fields;

    json to_json() const;
    static DataRequest from_json(const json& j);
};

}
