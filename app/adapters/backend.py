"""生产数据获取：mock 或 HTTP 后端。"""

from __future__ import annotations

import time

import httpx

from app.core.config import AppSettings, get_settings
from app.schemas.backend_data import BackendData
from app.schemas.data_request import DataRequest
from app.services import mock_backend


def fetch_production_backend_data(
    req: DataRequest,
    *,
    settings: AppSettings | None = None,
) -> BackendData:
    """按配置选择 mock 或 HTTP 拉取 ``BackendData``。"""
    s = settings or get_settings()
    if s.backend_mode == "mock":
        return mock_backend.fetch_backend_data(req)
    return _fetch_via_http(req, s)


def _fetch_via_http(req: DataRequest, s: AppSettings) -> BackendData:
    base = (s.backend_base_url or "").strip().rstrip("/")
    if not base:
        msg = "BACKEND_MODE=http 时必须配置非空 BACKEND_BASE_URL"
        raise ValueError(msg)
    path = (s.backend_fetch_path or "").strip()
    if not path.startswith("/"):
        path = "/" + path
    url = f"{base}{path}"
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
