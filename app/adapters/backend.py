"""后端数据获取：按 intent 分发 mock / HTTP / DB。"""

from __future__ import annotations

import time

import httpx

from app.core.config import AppSettings, get_settings
from app.schemas.backend_data import BackendData
from app.schemas.data_request import DataRequest
from app.services import db_backend, mock_backend
from app.services import mock_defect_backend


def fetch_backend_data(
    req: DataRequest,
    *,
    settings: AppSettings | None = None,
) -> BackendData:
    """按 intent 与配置选择后端实现。"""
    if req.intent == "defect_detection":
        return fetch_defect_backend_data(req, settings=settings)
    return fetch_production_backend_data(req, settings=settings)


def fetch_production_backend_data(
    req: DataRequest,
    *,
    settings: AppSettings | None = None,
) -> BackendData:
    """production_analysis：mock 或 HTTP。"""
    s = settings or get_settings()
    if s.backend_mode == "mock":
        return mock_backend.fetch_backend_data(req)
    return _fetch_via_http(req, s, path=s.backend_fetch_path)


def fetch_defect_backend_data(
    req: DataRequest,
    *,
    settings: AppSettings | None = None,
) -> BackendData:
    """defect_detection：mock / db(stub) / HTTP。"""
    s = settings or get_settings()
    if s.backend_mode == "mock":
        return mock_defect_backend.fetch_defect_backend_data(req)
    if s.backend_mode == "db":
        detection = db_backend.fetch_detection_records(
            req,
            dsn=s.db_dsn,
            source_file=s.db_log_source_file,
        )
        records = detection.caps
        meta: dict[str, object] = {}
        if req.group_id:
            meta["group_id"] = req.group_id
        elif records:
            meta["group_id"] = records[0].get("group_id")
        if req.batch_id:
            meta["batch_id"] = req.batch_id
        elif records:
            meta["batch_id"] = records[0].get("batch_id")
        if req.line_id:
            meta["line_id"] = req.line_id
        elif records:
            meta["line_id"] = records[0].get("line_id")
        if req.device_id:
            meta["device_id"] = req.device_id
        elif records:
            meta["device_id"] = records[0].get("device_id")
        aggregated = mock_defect_backend.aggregate_defect_records(
            records,
            meta=meta,
            scans=detection.scans,
            groups=detection.groups,
        )
        return mock_defect_backend.backend_data_from_aggregated(req, aggregated)
    path = s.backend_defect_fetch_path or s.backend_fetch_path
    return _fetch_via_http(req, s, path=path)


def _fetch_via_http(req: DataRequest, s: AppSettings, *, path: str) -> BackendData:
    base = (s.backend_base_url or "").strip().rstrip("/")
    if not base:
        msg = "BACKEND_MODE=http 时必须配置非空 BACKEND_BASE_URL"
        raise ValueError(msg)
    fetch_path = (path or "").strip()
    if not fetch_path.startswith("/"):
        fetch_path = "/" + fetch_path
    url = f"{base}{fetch_path}"
    payload = req.model_dump(mode="json")
    last_exc: Exception | None = None
    for attempt in range(s.backend_max_retries + 1):
        try:
            with httpx.Client(timeout=s.backend_timeout_seconds) as client:
                resp = client.post(url, json=payload)
                resp.raise_for_status()
                return BackendData.model_validate(resp.json())
        except Exception as exc:  # noqa: BLE001
            last_exc = exc
            if attempt < s.backend_max_retries:
                time.sleep(min(2.0, 0.25 * (2**attempt)))
    assert last_exc is not None
    raise last_exc
