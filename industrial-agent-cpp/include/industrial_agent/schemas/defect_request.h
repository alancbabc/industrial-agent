#pragma once

#include "schemas/types.h"

namespace industrial_agent {

/** Filters and time window for DB fetch (mirrors Python DataRequest defect fields). */
struct DefectDataRequest {
    Optional<Int64> time_range_start_ms;
    Optional<Int64> time_range_end_ms;
    Optional<String> group_id;
    Optional<String> batch_id;
    Optional<String> camera_uuid;
    Optional<String> line_id;
    Optional<String> device_id;
};

/** Input for run_defect_analysis (mirrors scripts/run_defect_analysis.py). */
struct DefectAnalysisRunRequest {
    String time_start_iso;
    String time_end_iso;
    String question = "该时段检测异常与 NG 原因是什么？如何排查？";
    Bool invoke_llm = false;
    String db_dsn;
    String log_source_file;
    String backend_mode = "db";
    Optional<String> group_id;
    Optional<String> batch_id;
    Optional<String> camera_uuid;
    Optional<String> line_id;
    Optional<String> device_id;
    String default_line_id = "CAP-LINE-01";
    String default_device_id = "DETECTOR-01";
    Int max_ok_cap_samples = 0;
};

}  // namespace industrial_agent
