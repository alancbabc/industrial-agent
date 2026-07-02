"""缺陷检测 log 的 SQLite 后端：原生存储 + 查询时解析 + 可选物化表。"""

from __future__ import annotations

import json
import sqlite3
from collections.abc import Iterable
from datetime import datetime, timezone
from pathlib import Path
from typing import Any
from urllib.parse import urlparse

from app.schemas.data_request import DataRequest
from app.operators.detection_stats import filter_scans_and_groups
from app.services.detection_log_parser import (
    DetectionRecords,
    build_detection_records,
    filter_caps,
)

_SCHEMA_SQL = """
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
"""


def resolve_sqlite_path(dsn: str) -> str:
    """将 ``sqlite:///path/to/db`` 或 ``sqlite:///:memory:`` 解析为文件路径。"""
    dsn = (dsn or "").strip()
    if not dsn:
        msg = "DB_DSN 未配置"
        raise ValueError(msg)
    parsed = urlparse(dsn)
    if parsed.scheme != "sqlite":
        msg = f"当前仅支持 sqlite DSN，收到: {dsn!r}"
        raise ValueError(msg)
    if parsed.path == "/:memory:" or dsn.endswith(":memory:"):
        return ":memory:"
    path = parsed.path
    if path.startswith("/") and len(path) > 2 and path[2] == ":":
        path = path[1:]
    elif path.startswith("/"):
        path = path[1:]
    return path


def connect(dsn: str) -> sqlite3.Connection:
    dsn = (dsn or "").strip()
    if not dsn:
        msg = "DB_DSN 未配置"
        raise ValueError(msg)
    parsed = urlparse(dsn)
    if parsed.scheme != "sqlite":
        msg = f"当前仅支持 sqlite DSN，收到: {dsn!r}"
        raise ValueError(msg)
    path = resolve_sqlite_path(dsn)
    if path == ":memory:":
        conn = sqlite3.connect("file:memdb1?mode=memory&cache=shared", uri=True)
    else:
        Path(path).parent.mkdir(parents=True, exist_ok=True)
        conn = sqlite3.connect(path)
    conn.row_factory = sqlite3.Row
    return conn


def init_schema(conn: sqlite3.Connection) -> None:
    conn.executescript(_SCHEMA_SQL)
    conn.commit()


def delete_source_file(conn: sqlite3.Connection, source_file: str) -> None:
    conn.execute("DELETE FROM detection_log WHERE source_file = ?", (source_file,))
    conn.execute("DELETE FROM detection_log_file WHERE source_file = ?", (source_file,))
    conn.execute("DELETE FROM cap_detection WHERE source_file = ?", (source_file,))
    conn.execute("DELETE FROM scan_detection WHERE source_file = ?", (source_file,))
    conn.execute("DELETE FROM group_detection WHERE source_file = ?", (source_file,))
    conn.commit()


def insert_raw_log_lines(
    conn: sqlite3.Connection,
    source_file: str,
    lines: Iterable[str],
    *,
    file_size_bytes: int | None = None,
    replace: bool = False,
) -> int:
    """逐行写入 raw log；返回插入行数。"""
    init_schema(conn)
    if replace:
        delete_source_file(conn, source_file)
    imported_at = datetime.now(timezone.utc).isoformat()
    count = 0
    for line_no, raw in enumerate(lines, start=1):
        raw_line = raw.rstrip("\n")
        conn.execute(
            """
            INSERT OR REPLACE INTO detection_log
              (source_file, line_no, raw_line, imported_at)
            VALUES (?, ?, ?, ?)
            """,
            (source_file, line_no, raw_line, imported_at),
        )
        count += 1
    conn.execute(
        """
        INSERT OR REPLACE INTO detection_log_file
          (source_file, line_count, file_size_bytes, imported_at)
        VALUES (?, ?, ?, ?)
        """,
        (source_file, count, file_size_bytes, imported_at),
    )
    conn.commit()
    return count


def fetch_raw_log_lines(
    conn: sqlite3.Connection,
    *,
    source_file: str,
    offset: int = 0,
    limit: int | None = None,
) -> list[dict[str, Any]]:
    sql = """
        SELECT id, source_file, line_no, raw_line, imported_at
        FROM detection_log
        WHERE source_file = ?
        ORDER BY line_no
    """
    params: list[Any] = [source_file]
    if limit is not None:
        sql += " LIMIT ? OFFSET ?"
        params.extend([limit, max(0, offset)])
    elif offset > 0:
        sql += " LIMIT -1 OFFSET ?"
        params.append(offset)
    rows = conn.execute(sql, params).fetchall()
    return [dict(row) for row in rows]


def fetch_raw_by_time_range(
    conn: sqlite3.Connection,
    *,
    source_file: str,
    time_start: datetime | None = None,
    time_end: datetime | None = None,
    buffer_minutes: int = 5,
) -> list[str]:
    """按行首时间粗筛 raw 行；前后 buffer 防止截断 group。"""
    rows = conn.execute(
        """
        SELECT raw_line FROM detection_log
        WHERE source_file = ?
        ORDER BY line_no
        """,
        (source_file,),
    ).fetchall()
    lines = [str(row["raw_line"]) for row in rows]
    if time_start is None and time_end is None:
        return lines

    from datetime import timedelta

    from app.services.log_event_parser import TZ_CN

    lo = time_start
    hi = time_end
    if lo is not None:
        lo = lo - timedelta(minutes=buffer_minutes)
    if hi is not None:
        hi = hi + timedelta(minutes=buffer_minutes)

    filtered: list[str] = []
    for line in lines:
        if len(line) < 23:
            continue
        try:
            ts = datetime.strptime(line[:23], "%Y-%m-%d %H:%M:%S.%f").replace(tzinfo=TZ_CN)
        except ValueError:
            filtered.append(line)
            continue
        if lo is not None and ts < lo:
            continue
        if hi is not None and ts > hi:
            continue
        filtered.append(line)
    return filtered if filtered else lines


def _fetch_all_raw_lines(conn: sqlite3.Connection, source_file: str) -> list[str]:
    rows = conn.execute(
        """
        SELECT raw_line FROM detection_log
        WHERE source_file = ?
        ORDER BY line_no
        """,
        (source_file,),
    ).fetchall()
    return [str(row["raw_line"]) for row in rows]


def materialize_detection_records(
    conn: sqlite3.Connection,
    source_file: str,
    records: DetectionRecords,
) -> None:
    """将解析结果写入 cap/scan/group 物化表。"""
    init_schema(conn)
    conn.execute("DELETE FROM cap_detection WHERE source_file = ?", (source_file,))
    conn.execute("DELETE FROM scan_detection WHERE source_file = ?", (source_file,))
    conn.execute("DELETE FROM group_detection WHERE source_file = ?", (source_file,))

    for cap in records.caps:
        conn.execute(
            """
            INSERT OR REPLACE INTO cap_detection
              (source_file, trigger_id, camera_uuid, group_id, batch_id, scan_id,
               scan_pass, timestamp, result, payload_json)
            VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?)
            """,
            (
                source_file,
                cap["trigger_id"],
                cap["camera_uuid"],
                cap["group_id"],
                cap["batch_id"],
                cap["scan_id"],
                cap.get("scan_pass"),
                cap["timestamp"],
                cap["result"],
                json.dumps(cap, ensure_ascii=False),
            ),
        )

    for scan in records.scans:
        conn.execute(
            """
            INSERT OR REPLACE INTO scan_detection
              (source_file, scan_id, trigger_id, group_id, payload_json)
            VALUES (?, ?, ?, ?, ?)
            """,
            (
                source_file,
                scan["scan_id"],
                scan["trigger_id"],
                scan["group_id"],
                json.dumps(scan, ensure_ascii=False),
            ),
        )

    for group in records.groups:
        conn.execute(
            """
            INSERT OR REPLACE INTO group_detection
              (source_file, group_id, payload_json)
            VALUES (?, ?, ?)
            """,
            (source_file, group["group_id"], json.dumps(group, ensure_ascii=False)),
        )
    conn.commit()


def _load_caps_from_materialized(
    conn: sqlite3.Connection,
    source_file: str,
    *,
    time_start: datetime | None = None,
    time_end: datetime | None = None,
) -> list[dict[str, Any]] | None:
    sql = "SELECT payload_json FROM cap_detection WHERE source_file = ?"
    params: list[Any] = [source_file]
    if time_start is not None:
        sql += " AND timestamp >= ?"
        params.append(time_start.isoformat())
    if time_end is not None:
        sql += " AND timestamp <= ?"
        params.append(time_end.isoformat())
    sql += " ORDER BY timestamp"
    rows = conn.execute(sql, params).fetchall()
    if not rows:
        return None
    return [json.loads(str(row["payload_json"])) for row in rows]


def _load_scans_from_materialized(
    conn: sqlite3.Connection,
    source_file: str,
) -> list[dict[str, Any]] | None:
    rows = conn.execute(
        "SELECT payload_json FROM scan_detection WHERE source_file = ? ORDER BY trigger_id",
        (source_file,),
    ).fetchall()
    if not rows:
        return None
    return [json.loads(str(row["payload_json"])) for row in rows]


def _load_groups_from_materialized(
    conn: sqlite3.Connection,
    source_file: str,
) -> list[dict[str, Any]] | None:
    rows = conn.execute(
        "SELECT payload_json FROM group_detection WHERE source_file = ? ORDER BY group_id",
        (source_file,),
    ).fetchall()
    if not rows:
        return None
    return [json.loads(str(row["payload_json"])) for row in rows]


def fetch_detection_records(
    req: DataRequest,
    *,
    dsn: str,
    source_file: str,
    default_line_id: str = "CAP-LINE-01",
    default_device_id: str = "DETECTOR-01",
    materialize: bool = False,
) -> DetectionRecords:
    """从 DB 解析或读取物化表，返回三级记录并按 DataRequest 过滤 cap。"""
    if not dsn.strip():
        msg = "BACKEND_MODE=db 时必须配置 DB_DSN"
        raise ValueError(msg)
    if not source_file.strip():
        msg = "必须配置 DB_LOG_SOURCE_FILE 或传入 source_file"
        raise ValueError(msg)

    line_id = req.line_id or default_line_id
    device_id = req.device_id or default_device_id

    with connect(dsn) as conn:
        init_schema(conn)
        caps_mat = _load_caps_from_materialized(
            conn,
            source_file,
            time_start=req.time_range_start,
            time_end=req.time_range_end,
        )
        if caps_mat is not None:
            records = DetectionRecords(
                caps=caps_mat,
                scans=_load_scans_from_materialized(conn, source_file) or [],
                groups=_load_groups_from_materialized(conn, source_file) or [],
            )
        else:
            raw_lines = fetch_raw_by_time_range(
                conn,
                source_file=source_file,
                time_start=req.time_range_start,
                time_end=req.time_range_end,
            )
            records = build_detection_records(
                raw_lines,
                line_id=line_id,
                device_id=device_id,
            )
            if materialize:
                materialize_detection_records(conn, source_file, records)

    filtered_caps = filter_caps(
        records.caps,
        time_range_start=req.time_range_start,
        time_range_end=req.time_range_end,
        group_id=req.group_id,
        batch_id=req.batch_id,
        camera_uuid=req.camera_uuid,
    )
    filtered_scans, filtered_groups = filter_scans_and_groups(
        filtered_caps,
        records.scans,
        records.groups,
    )
    return DetectionRecords(
        caps=filtered_caps,
        scans=filtered_scans,
        groups=filtered_groups,
    )


def fetch_defect_logs(
    req: DataRequest,
    *,
    dsn: str,
    source_file: str,
    default_line_id: str = "CAP-LINE-01",
    default_device_id: str = "DETECTOR-01",
    materialize: bool = False,
) -> list[dict[str, Any]]:
    """从 DB 读取并解析为 cap 级记录（兼容旧接口）。"""
    return fetch_detection_records(
        req,
        dsn=dsn,
        source_file=source_file,
        default_line_id=default_line_id,
        default_device_id=default_device_id,
        materialize=materialize,
    ).caps
