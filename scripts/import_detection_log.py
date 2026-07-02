#!/usr/bin/env python3
"""将设备检测 log 按原生行内容导入 SQLite。"""

from __future__ import annotations

import argparse
import sys
import time
from pathlib import Path

_REPO_ROOT = Path(__file__).resolve().parents[1]
if str(_REPO_ROOT) not in sys.path:
    sys.path.insert(0, str(_REPO_ROOT))

from app.services import db_backend  # noqa: E402


def _default_dsn() -> str:
    return f"sqlite:///{(_REPO_ROOT / 'data' / 'detection.db').as_posix()}"


def main() -> int:
    parser = argparse.ArgumentParser(description="导入检测 log 到 SQLite（原生存储）")
    parser.add_argument(
        "--log",
        type=Path,
        required=True,
        help="log 文件路径",
    )
    parser.add_argument(
        "--dsn",
        default=_default_dsn(),
        help="SQLite DSN，默认 sqlite:///data/detection.db",
    )
    parser.add_argument(
        "--replace",
        action="store_true",
        help="导入前删除同 source_file 已有记录",
    )
    parser.add_argument(
        "--materialize",
        action="store_true",
        help="导入后解析并写入 cap/scan/group 物化表",
    )
    args = parser.parse_args()

    log_path = args.log.resolve()
    if not log_path.is_file():
        print(f"文件不存在: {log_path}", file=sys.stderr)
        return 1

    source_file = log_path.name
    file_size = log_path.stat().st_size
    started = time.perf_counter()

    with log_path.open(encoding="utf-8") as f:
        lines = f.readlines()

    with db_backend.connect(args.dsn) as conn:
        count = db_backend.insert_raw_log_lines(
            conn,
            source_file,
            lines,
            file_size_bytes=file_size,
            replace=args.replace,
        )
        if args.materialize:
            from app.services.detection_log_parser import build_detection_records

            records = build_detection_records(lines)
            db_backend.materialize_detection_records(conn, source_file, records)
            print(f"materialized_caps={len(records.caps)} scans={len(records.scans)} groups={len(records.groups)}")

    elapsed = time.perf_counter() - started
    print(f"source_file={source_file}")
    print(f"lines_imported={count}")
    print(f"file_size_bytes={file_size}")
    print(f"dsn={args.dsn}")
    print(f"elapsed_seconds={elapsed:.2f}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
