#!/usr/bin/env python3
"""Compare C++ simulator output with Python run_defect_analysis baseline."""

from __future__ import annotations

import argparse
import json
import subprocess
import sys
from pathlib import Path

_REPO = Path(__file__).resolve().parents[1]


def _load(path: Path) -> dict:
    return json.loads(path.read_text(encoding="utf-8"))


def _overall(d: dict) -> dict:
    return (d.get("llm_stats_view") or {}).get("overall") or {}


def compare_stats(cpp: dict, py: dict) -> list[str]:
    errors: list[str] = []
    co, po = _overall(cpp), _overall(py)
    for key in ("total_caps", "ok_count", "ng_count", "ng_rate"):
        if co.get(key) != po.get(key):
            errors.append(f"overall.{key}: cpp={co.get(key)!r} python={po.get(key)!r}")
    return errors


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--case", choices=["t1", "t2"], default="t1")
    parser.add_argument("--skip-python", action="store_true")
    args = parser.parse_args()

    if args.case == "t1":
        t_start, t_end = "2026-06-14 02:45:50", "2026-06-14 02:46:15"
        log_file = "log_snippet.txt"
        source = "device_01.log"
        db_dsn = f"sqlite:///{(_REPO / 'data' / 'test_third_party.db').as_posix()}"
    else:
        t_start, t_end = "2026-06-14 02:45:33", "2026-06-14 02:55:33"
        log_file = "app_20260613_180017.log"
        source = "device_01.log"
        db_dsn = f"sqlite:///{(_REPO / 'data' / 'test_third_party.db').as_posix()}"

    cpp_path = _REPO / "data" / f"cpp_e2e_{args.case}.json"
    py_path = _REPO / "data" / f"python_e2e_{args.case}_stats.json"

    if not args.skip_python:
        subprocess.run(
            [
                sys.executable,
                str(_REPO / "scripts" / "run_defect_analysis.py"),
                "--time-start", t_start,
                "--time-end", t_end,
                "--json-out", str(py_path),
            ],
            check=True,
            cwd=_REPO,
            env={
                **dict(__import__("os").environ),
                "BACKEND_MODE": "db",
                "DB_DSN": db_dsn,
                "DB_LOG_SOURCE_FILE": source,
            },
        )

    if not cpp_path.is_file():
        print(f"Missing C++ output: {cpp_path}", file=sys.stderr)
        return 1
    if not py_path.is_file():
        print(f"Missing Python output: {py_path}", file=sys.stderr)
        return 1

    cpp = _load(cpp_path)
    py = _load(py_path)
    errors = compare_stats(cpp, py)
    if errors:
        print("COMPARE FAIL:")
        for e in errors:
            print(f"  - {e}")
        return 2

    print(f"COMPARE PASS {args.case}: stats match Python baseline")
    if cpp.get("llm_answer"):
        print("  llm_answer: present (C++)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
