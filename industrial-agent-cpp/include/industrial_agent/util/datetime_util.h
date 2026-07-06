#pragma once

#include "schemas/types.h"
#include <optional>

namespace industrial_agent {

/** Parse log line prefix or ISO8601; returns milliseconds since Unix epoch (UTC). */
Optional<Int64> parse_timestamp_ms(const String& text);

String format_iso8601_cn(Int64 epoch_ms);

struct TimeRange {
    Optional<Int64> start_ms;
    Optional<Int64> end_ms;
};

TimeRange parse_time_range_iso(const String& start_iso, const String& end_iso);

}  // namespace industrial_agent
