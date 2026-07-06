#pragma once

#include "schemas/defect_request.h"
#include "services/detection_log_parser.h"

struct sqlite3;

namespace industrial_agent {

/** Parse ``sqlite:///path/to/db`` or ``sqlite:///:memory:`` to a filesystem path. */
String resolve_sqlite_path(const String& dsn);

/** Open SQLite connection; creates parent directories for file-backed DSNs. */
sqlite3* connect_sqlite(const String& dsn);

void close_sqlite(sqlite3* conn);

/**
 * Coarse time filter on raw log lines (line prefix timestamp + buffer).
 * Falls back to all lines when the filter yields nothing (Python parity).
 */
List<String> fetch_raw_by_time_range(
    sqlite3* conn,
    const String& source_file,
    Optional<Int64> time_start_ms = std::nullopt,
    Optional<Int64> time_end_ms = std::nullopt,
    Int buffer_minutes = 5);

/**
 * Read detection records from DB (materialized tables if present, else raw log parse).
 * Applies cap/scan/group filtering; does not write materialized tables.
 */
DetectionRecords fetch_detection_records(
    const DefectDataRequest& req,
    const String& dsn,
    const String& source_file,
    const String& default_line_id = "CAP-LINE-01",
    const String& default_device_id = "DETECTOR-01");

}  // namespace industrial_agent
