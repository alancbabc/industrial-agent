"""调试用 JSON 落盘工具：将中间产物写入目录（默认可在仓库/运行目录下）。"""

from __future__ import annotations

import json
import os
import re
from datetime import date, datetime
from pathlib import Path
from typing import Any, Mapping

from pydantic import BaseModel


def _is_enabled() -> bool:
    """是否启用 JSON 调试落盘。默认启用，可用环境变量关闭。"""
    raw = os.getenv("INDUSTRIAL_AGENT_DUMP_JSON", "1").strip().lower()
    return raw not in {"0", "false", "off", "no"}


_DEFAULT_DUMP_FOLDER = "industrial-agent-debug"


def _base_dir() -> Path:
    """获取落盘根目录。

    默认：当前工作目录（``Path.cwd()``）下的 ``industrial-agent-debug/``。
    可通过 ``INDUSTRIAL_AGENT_DUMP_DIR`` 设为绝对或相对路径覆盖。
    """
    custom = os.getenv("INDUSTRIAL_AGENT_DUMP_DIR", "").strip()
    if custom:
        return Path(custom).expanduser().resolve()
    return (Path.cwd() / _DEFAULT_DUMP_FOLDER).resolve()


def _retain_limit() -> int:
    """保留的请求目录数量上限。<=0 表示不清理。"""
    raw = os.getenv("INDUSTRIAL_AGENT_DUMP_RETAIN", "200").strip()
    try:
        return int(raw)
    except ValueError:
        return 200


def _cleanup_old_request_dirs(base_dir: Path) -> None:
    """按最近修改时间保留最近 N 个请求目录。"""
    limit = _retain_limit()
    if limit <= 0:
        return
    if not base_dir.exists():
        return

    dirs = [p for p in base_dir.iterdir() if p.is_dir()]
    if len(dirs) <= limit:
        return

    dirs.sort(key=lambda p: p.stat().st_mtime, reverse=True)
    for stale in dirs[limit:]:
        for child in stale.glob("**/*"):
            if child.is_file():
                child.unlink(missing_ok=True)
        for child in sorted(stale.glob("**/*"), reverse=True):
            if child.is_dir():
                child.rmdir()
        stale.rmdir()


def _json_default(value: Any) -> Any:
    """让 datetime / pydantic 对象可序列化。"""
    if isinstance(value, BaseModel):
        return value.model_dump(mode="json")
    if isinstance(value, (datetime, date)):
        return value.isoformat()
    return str(value)


def _safe_name(name: str) -> str:
    """文件名清洗，避免非法字符。"""
    return re.sub(r"[^a-zA-Z0-9._-]+", "_", name).strip("_") or "artifact"


def dump_json_artifact(request_id: str, name: str, payload: Any) -> Path | None:
    """将单个 JSON 产物写到落盘根目录下的 ``<request_id>/``。"""
    if not _is_enabled():
        return None
    req = _safe_name(request_id)
    fname = f"{_safe_name(name)}.json"
    base_dir = _base_dir()
    _cleanup_old_request_dirs(base_dir)
    out_dir = base_dir / req
    out_dir.mkdir(parents=True, exist_ok=True)
    out_path = out_dir / fname
    out_path.write_text(
        json.dumps(payload, ensure_ascii=False, indent=2, default=_json_default),
        encoding="utf-8",
    )
    return out_path


def dump_turn_artifacts(
    request_id: str,
    state: Mapping[str, Any],
    response: BaseModel | Mapping[str, Any],
    *,
    summary: Mapping[str, Any] | None = None,
) -> list[Path]:
    """落盘单轮执行中的关键中间 JSON。"""
    artifacts: list[tuple[str, Any]] = []
    if summary is not None:
        artifacts.append(("00_run_summary", dict(summary)))
    artifacts.extend([
        ("01_task_plan", state.get("task_plan")),
        ("02_data_request", state.get("data_request")),
        ("03_backend_data", state.get("backend_data")),
        ("04_tool_trace", state.get("tool_trace")),
        ("05_execution_steps", state.get("execution_steps")),
        ("06_result", state.get("result")),
    ])
    if state.get("production_analysis_payload") is not None:
        artifacts.append(("07_production_analysis_payload", state.get("production_analysis_payload")))
    if state.get("defect_detection_payload") is not None:
        artifacts.append(("08_defect_detection_payload", state.get("defect_detection_payload")))
    artifacts.append(("99_chat_response", response))

    dumped: list[Path] = []
    for name, payload in artifacts:
        if payload is None:
            continue
        path = dump_json_artifact(request_id, name, payload)
        if path is not None:
            dumped.append(path)
    return dumped

