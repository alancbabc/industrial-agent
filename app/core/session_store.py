"""Phase 1：进程内会话存储（单机 demo）；后续可换 Redis/SQLite。"""

from __future__ import annotations

import threading
from typing import Any

from app.schemas.session_context import SessionContext

_lock = threading.Lock()
_store: dict[str, dict[str, str]] = {}


def _normalize(d: dict[str, str | None] | None) -> dict[str, str]:
    if not d:
        return {}
    out: dict[str, str] = {}
    for k in ("batch_id", "line_id", "machine_id", "device_id"):
        v = d.get(k)
        if v is not None and str(v).strip():
            out[k] = str(v).strip()
    return out


def merge_context(
    session_id: str,
    incoming: SessionContext | None,
) -> dict[str, str]:
    """合并：请求体中的显式字段覆盖 store 中的同名字段。"""
    with _lock:
        base = dict(_store.get(session_id, {}))
    inc = incoming.non_empty_items() if incoming else {}
    merged = {**base, **inc}
    return merged


def persist_context(session_id: str, snapshot: dict[str, str]) -> None:
    """写回会话记忆（覆盖同 session_id）。"""
    if not snapshot:
        return
    with _lock:
        cur = dict(_store.get(session_id, {}))
        cur.update(snapshot)
        _store[session_id] = cur


def extract_updates_from_final_state(final: dict[str, Any]) -> dict[str, str]:
    """从图终态提取可跨轮复用的实体。"""
    out: dict[str, str] = {}
    bd = final.get("backend_data")
    if not isinstance(bd, dict):
        return out
    for key in ("machine_id", "batch_id", "line_id", "device_id"):
        val = bd.get(key)
        if val is not None and str(val).strip():
            out[key] = str(val).strip()
    return out


def clear_session(session_id: str) -> None:
    """测试或管理用。"""
    with _lock:
        _store.pop(session_id, None)
