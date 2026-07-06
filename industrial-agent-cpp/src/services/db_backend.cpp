#include "services/db_backend.h"

#include "util/datetime_util.h"

#include <sqlite3.h>

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <stdexcept>

namespace industrial_agent {
namespace {

constexpr Int64 kBufferMs = 5LL * 60LL * 1000LL;

String trim_copy(const String& s) {
    const auto start = s.find_first_not_of(" \t\r\n");
    if (start == String::npos) return "";
    const auto end = s.find_last_not_of(" \t\r\n");
    return s.substr(start, end - start + 1);
}

String to_lower_ascii(String s) {
    for (char& c : s) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return s;
}

Optional<String> parse_sqlite_scheme(const String& dsn) {
    const String trimmed = trim_copy(dsn);
    const String lower = to_lower_ascii(trimmed);
    if (lower.rfind("sqlite:", 0) != 0) {
        return std::nullopt;
    }
    if (lower.rfind("sqlite://", 0) == 0) {
        return trimmed.substr(9);
    }
    if (lower.rfind("sqlite:/", 0) == 0) {
        return trimmed.substr(8);
    }
    return trimmed.substr(7);
}

void init_schema(sqlite3* conn) {
    static const char* kSchema = R"SQL(
CREATE TABLE IF NOT EXISTS detection_log (
  id INTEGER PRIMARY KEY AUTOINCREMENT,
  source_file TEXT NOT NULL,
  line_no INTEGER NOT NULL,
  raw_line TEXT NOT NULL,
  imported_at TEXT NOT NULL,
  UNIQUE(source_file, line_no)
);
CREATE INDEX IF NOT EXISTS idx_log_source ON detection_log(source_file);

CREATE TABLE IF NOT EXISTS detection_log_file (
  source_file TEXT PRIMARY KEY,
  line_count INTEGER NOT NULL,
  file_size_bytes INTEGER,
  imported_at TEXT NOT NULL
);

CREATE TABLE IF NOT EXISTS cap_detection (
  id INTEGER PRIMARY KEY AUTOINCREMENT,
  source_file TEXT NOT NULL,
  trigger_id INTEGER NOT NULL,
  camera_uuid TEXT NOT NULL,
  group_id TEXT NOT NULL,
  batch_id TEXT NOT NULL,
  scan_id TEXT NOT NULL,
  scan_pass INTEGER,
  timestamp TEXT NOT NULL,
  result TEXT NOT NULL,
  payload_json TEXT NOT NULL,
  UNIQUE(source_file, trigger_id, camera_uuid)
);
CREATE INDEX IF NOT EXISTS idx_cap_timestamp ON cap_detection(timestamp);
CREATE INDEX IF NOT EXISTS idx_cap_group ON cap_detection(group_id);
CREATE INDEX IF NOT EXISTS idx_cap_camera ON cap_detection(camera_uuid);

CREATE TABLE IF NOT EXISTS scan_detection (
  id INTEGER PRIMARY KEY AUTOINCREMENT,
  source_file TEXT NOT NULL,
  scan_id TEXT NOT NULL,
  trigger_id INTEGER NOT NULL,
  group_id TEXT NOT NULL,
  payload_json TEXT NOT NULL,
  UNIQUE(source_file, scan_id)
);
CREATE INDEX IF NOT EXISTS idx_scan_group ON scan_detection(group_id);

CREATE TABLE IF NOT EXISTS group_detection (
  id INTEGER PRIMARY KEY AUTOINCREMENT,
  source_file TEXT NOT NULL,
  group_id TEXT NOT NULL,
  payload_json TEXT NOT NULL,
  UNIQUE(source_file, group_id)
);
)SQL";
    char* err = nullptr;
    if (sqlite3_exec(conn, kSchema, nullptr, nullptr, &err) != SQLITE_OK) {
        String msg = err ? String(err) : "schema init failed";
        sqlite3_free(err);
        throw std::runtime_error(msg);
    }
}

List<String> fetch_all_raw_lines(sqlite3* conn, const String& source_file) {
    List<String> lines;
    sqlite3_stmt* stmt = nullptr;
    const char* sql =
        "SELECT raw_line FROM detection_log WHERE source_file = ? ORDER BY line_no";
    if (sqlite3_prepare_v2(conn, sql, -1, &stmt, nullptr) != SQLITE_OK) {
        throw std::runtime_error(sqlite3_errmsg(conn));
    }
    sqlite3_bind_text(stmt, 1, source_file.c_str(), -1, SQLITE_TRANSIENT);
    while (sqlite3_step(stmt) == SQLITE_ROW) {
        const unsigned char* text = sqlite3_column_text(stmt, 0);
        lines.emplace_back(text ? reinterpret_cast<const char*>(text) : "");
    }
    sqlite3_finalize(stmt);
    return lines;
}

Optional<json> load_caps_from_materialized(
    sqlite3* conn,
    const String& source_file,
    Optional<Int64> time_start_ms,
    Optional<Int64> time_end_ms) {
    String sql = "SELECT payload_json FROM cap_detection WHERE source_file = ?";
    List<String> params;
    params.push_back(source_file);

    if (time_start_ms.has_value()) {
        sql += " AND timestamp >= ?";
        params.push_back(format_iso8601_cn(*time_start_ms));
    }
    if (time_end_ms.has_value()) {
        sql += " AND timestamp <= ?";
        params.push_back(format_iso8601_cn(*time_end_ms));
    }
    sql += " ORDER BY timestamp";

    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(conn, sql.c_str(), -1, &stmt, nullptr) != SQLITE_OK) {
        throw std::runtime_error(sqlite3_errmsg(conn));
    }
    for (int i = 0; i < static_cast<int>(params.size()); ++i) {
        sqlite3_bind_text(stmt, i + 1, params[static_cast<size_t>(i)].c_str(), -1, SQLITE_TRANSIENT);
    }

    json caps = json::array();
    while (sqlite3_step(stmt) == SQLITE_ROW) {
        const unsigned char* text = sqlite3_column_text(stmt, 0);
        if (!text) continue;
        caps.push_back(json::parse(reinterpret_cast<const char*>(text)));
    }
    sqlite3_finalize(stmt);
    if (caps.empty()) {
        return std::nullopt;
    }
    return caps;
}

json load_json_rows(
    sqlite3* conn,
    const char* sql,
    const String& source_file,
    const char* order_clause) {
    String full_sql = String(sql) + " WHERE source_file = ? " + order_clause;
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(conn, full_sql.c_str(), -1, &stmt, nullptr) != SQLITE_OK) {
        throw std::runtime_error(sqlite3_errmsg(conn));
    }
    sqlite3_bind_text(stmt, 1, source_file.c_str(), -1, SQLITE_TRANSIENT);

    json rows = json::array();
    while (sqlite3_step(stmt) == SQLITE_ROW) {
        const unsigned char* text = sqlite3_column_text(stmt, 0);
        if (!text) continue;
        rows.push_back(json::parse(reinterpret_cast<const char*>(text)));
    }
    sqlite3_finalize(stmt);
    return rows;
}

json filter_scans_and_groups(const json& caps, const json& scans, const json& groups) {
    if (!caps.is_array() || caps.empty()) {
        return json{{"scans", json::array()}, {"groups", json::array()}};
    }

    std::unordered_map<Int64, Bool> trigger_ids;
    std::unordered_map<String, Bool> group_ids;
    for (const auto& cap : caps) {
        if (cap.contains("trigger_id") && !cap["trigger_id"].is_null()) {
            trigger_ids[cap["trigger_id"].get<Int64>()] = true;
        }
        if (cap.contains("group_id") && cap["group_id"].is_string()) {
            group_ids[cap["group_id"].get<std::string>()] = true;
        }
    }

    json filtered_scans = json::array();
    if (scans.is_array()) {
        for (const auto& scan : scans) {
            if (scan.contains("trigger_id") && !scan["trigger_id"].is_null()) {
                const Int64 tid = scan["trigger_id"].get<Int64>();
                if (trigger_ids.count(tid) > 0) {
                    filtered_scans.push_back(scan);
                }
            }
        }
    }

    json filtered_groups = json::array();
    if (groups.is_array()) {
        for (const auto& group : groups) {
            if (group.contains("group_id") && group["group_id"].is_string()) {
                const String gid = group["group_id"].get<std::string>();
                if (group_ids.count(gid) > 0) {
                    filtered_groups.push_back(group);
                }
            }
        }
    }

    return json{{"scans", filtered_scans}, {"groups", filtered_groups}};
}

}  // namespace

String resolve_sqlite_path(const String& dsn) {
    const String trimmed = trim_copy(dsn);
    if (trimmed.empty()) {
        throw std::runtime_error("DB_DSN 未配置");
    }
    const Optional<String> path_part = parse_sqlite_scheme(trimmed);
    if (!path_part.has_value()) {
        throw std::runtime_error("当前仅支持 sqlite DSN，收到: " + trimmed);
    }
    String path = *path_part;
    if (path == "/:memory:" || path == ":memory:" || trimmed.find(":memory:") != String::npos) {
        return ":memory:";
    }
    if (path.size() > 2 && path[0] == '/' && path[2] == ':') {
        path = path.substr(1);
    } else if (!path.empty() && path[0] == '/') {
        path = path.substr(1);
    }
    return path;
}

sqlite3* connect_sqlite(const String& dsn) {
    const String trimmed = trim_copy(dsn);
    if (trimmed.empty()) {
        throw std::runtime_error("DB_DSN 未配置");
    }
    const String lower = to_lower_ascii(trimmed);
    if (lower.rfind("sqlite:", 0) != 0) {
        throw std::runtime_error("当前仅支持 sqlite DSN，收到: " + trimmed);
    }

    const String path = resolve_sqlite_path(trimmed);
    sqlite3* conn = nullptr;
    int rc = SQLITE_OK;
    if (path == ":memory:") {
        rc = sqlite3_open_v2("file:memdb1?mode=memory&cache=shared", &conn, SQLITE_OPEN_READWRITE | SQLITE_OPEN_URI, nullptr);
    } else {
        std::error_code ec;
        const std::filesystem::path parent = std::filesystem::path(path).parent_path();
        if (!parent.empty()) {
            std::filesystem::create_directories(parent, ec);
        }
        rc = sqlite3_open(path.c_str(), &conn);
    }
    if (rc != SQLITE_OK) {
        const String msg = conn ? sqlite3_errmsg(conn) : "sqlite open failed";
        if (conn) sqlite3_close(conn);
        throw std::runtime_error(msg);
    }
    return conn;
}

void close_sqlite(sqlite3* conn) {
    if (conn) {
        sqlite3_close(conn);
    }
}

List<String> fetch_raw_by_time_range(
    sqlite3* conn,
    const String& source_file,
    Optional<Int64> time_start_ms,
    Optional<Int64> time_end_ms,
    Int buffer_minutes) {
    const List<String> lines = fetch_all_raw_lines(conn, source_file);
    if (!time_start_ms.has_value() && !time_end_ms.has_value()) {
        return lines;
    }

    const Int64 buffer = static_cast<Int64>(buffer_minutes) * 60LL * 1000LL;
    Optional<Int64> lo = time_start_ms;
    Optional<Int64> hi = time_end_ms;
    if (lo.has_value()) {
        lo = *lo - buffer;
    }
    if (hi.has_value()) {
        hi = *hi + buffer;
    }

    List<String> filtered;
    filtered.reserve(lines.size());
    for (const String& line : lines) {
        if (line.size() < 23) {
            continue;
        }
        const Optional<Int64> ts_ms = parse_timestamp_ms(line.substr(0, 23));
        if (!ts_ms.has_value()) {
            filtered.push_back(line);
            continue;
        }
        if (lo.has_value() && *ts_ms < *lo) {
            continue;
        }
        if (hi.has_value() && *ts_ms > *hi) {
            continue;
        }
        filtered.push_back(line);
    }
    return filtered.empty() ? lines : filtered;
}

DetectionRecords fetch_detection_records(
    const DefectDataRequest& req,
    const String& dsn,
    const String& source_file,
    const String& default_line_id,
    const String& default_device_id) {
    if (trim_copy(dsn).empty()) {
        throw std::runtime_error("BACKEND_MODE=db 时必须配置 DB_DSN");
    }
    if (trim_copy(source_file).empty()) {
        throw std::runtime_error("必须配置 DB_LOG_SOURCE_FILE 或传入 source_file");
    }

    const String line_id = req.line_id.value_or(default_line_id);
    const String device_id = req.device_id.value_or(default_device_id);

    sqlite3* conn = connect_sqlite(dsn);
    DetectionRecords records;
    try {
        init_schema(conn);

        const Optional<json> caps_mat = load_caps_from_materialized(
            conn, source_file, req.time_range_start_ms, req.time_range_end_ms);
        if (caps_mat.has_value()) {
            records.caps = *caps_mat;
            records.scans = load_json_rows(
                conn,
                "SELECT payload_json FROM scan_detection",
                source_file,
                "ORDER BY trigger_id");
            records.groups = load_json_rows(
                conn,
                "SELECT payload_json FROM group_detection",
                source_file,
                "ORDER BY group_id");
        } else {
            const List<String> raw_lines = fetch_raw_by_time_range(
                conn,
                source_file,
                req.time_range_start_ms,
                req.time_range_end_ms);
            records = build_detection_records(raw_lines, line_id, device_id, true);
        }
    } catch (...) {
        close_sqlite(conn);
        throw;
    }
    close_sqlite(conn);

    const json filtered_caps = filter_caps(
        records.caps,
        req.time_range_start_ms,
        req.time_range_end_ms,
        req.group_id,
        req.batch_id,
        req.camera_uuid);

    const json filtered = filter_scans_and_groups(filtered_caps, records.scans, records.groups);
    return DetectionRecords{
        filtered_caps,
        filtered["scans"],
        filtered["groups"],
    };
}

}  // namespace industrial_agent
