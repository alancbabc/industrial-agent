"""Mock 后端：按 ``DataRequest.required_fields`` 返回假数据。"""

from __future__ import annotations

from datetime import datetime, timezone

from app.schemas.backend_data import BackendData
from app.schemas.data_request import DataRequest

_MOCK_DB: dict[str, object] = {
    "machine_id": "M001",
    "machine_start_time": datetime(2026, 4, 6, 8, 0, 0, tzinfo=timezone.utc),
    "output_count": 1250,
    "downtime_minutes": 35,
    "target_output": 1500,
}


def fetch_backend_data(req: DataRequest) -> BackendData:
    """模拟后端：只返回 ``required_fields`` 中声明的字段。"""
    payload: dict[str, object] = {}
    for field in req.required_fields:
        if field in _MOCK_DB:
            payload[field] = _MOCK_DB[field]
    return BackendData.model_validate(payload)
