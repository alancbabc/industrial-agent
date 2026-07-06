#pragma once

#include "schemas/types.h"

namespace industrial_agent {

enum class LogEventKind {
    Bridge,
    ReceiveImage,
    GoToDetect,
    BottleResult,
    YoloPreflight,
    YoloInferStart,
    YoloInferEnd,
    YoloDetect,
    GroupPlcComplete,
    Unknown,
};

String log_event_kind_to_string(LogEventKind kind);

struct LogEvent {
    LogEventKind kind = LogEventKind::Unknown;
    Optional<Int64> timestamp_ms;
    String raw_line;
    Optional<Int> line_no;
    json payload = json::object();
};

LogEvent parse_log_line(const String& raw_line, Optional<Int> line_no = std::nullopt);

List<LogEvent> parse_log_lines(const List<String>& raw_lines, Int line_offset = 1);

}  // namespace industrial_agent
