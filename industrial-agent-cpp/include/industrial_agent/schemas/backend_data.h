#pragma once

#include "schemas/types.h"

namespace industrial_agent {

struct BackendData {
    Optional<String> machine_id;
    Optional<Timestamp> machine_start_time;
    Optional<Int> output_count;
    Optional<Int> downtime_minutes;
    Optional<Int> target_output;

    String to_prompt_text() const;
    json to_json() const;
    static BackendData from_json(const json& j);
};

}
