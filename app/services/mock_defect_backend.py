"""Mock 缺陷检测后端：从示例 log 聚合为 BackendData 字段。"""

from __future__ import annotations

import json
from collections import Counter
from datetime import datetime
from pathlib import Path
from typing import Any

from app.operators.detection_stats import build_detection_stats, filter_scans_and_groups
from app.schemas.backend_data import BackendData
from app.schemas.data_request import DataRequest
from app.services.detection_log_parser import filter_caps

_DEFAULT_BATCH_FILE = (
    Path(__file__).resolve().parents[2] / "data_example" / "mock_batch_001.json"
)


def _load_batch_records(path: Path | None = None) -> tuple[dict[str, Any], list[dict[str, Any]]]:
    p = path or _DEFAULT_BATCH_FILE
    with p.open(encoding="utf-8") as f:
        raw = json.load(f)
    records = list(raw.get("records") or [])
    meta = {k: raw[k] for k in ("batch_id", "line_id", "device_id") if k in raw}
    return meta, records


def _avg(values: list[int | float]) -> float | None:
    if not values:
        return None
    return round(sum(values) / len(values), 2)


def aggregate_defect_records(
    records: list[dict[str, Any]],
    *,
    meta: dict[str, Any] | None = None,
    scans: list[dict[str, Any]] | None = None,
    groups: list[dict[str, Any]] | None = None,
) -> dict[str, Any]:
    """将 cap 级检测记录聚合为 BackendData 可用字段。"""
    meta = meta or {}
    total = len(records)
    ng_records = [r for r in records if r.get("result") == "NG"]
    ok_count = total - len(ng_records)
    ng_count = len(ng_records)
    defect_rate = round(ng_count / total, 4) if total else 0.0

    by_type: Counter[str] = Counter()
    by_camera: Counter[str] = Counter()
    by_row: Counter[str] = Counter()
    by_scan: Counter[str] = Counter()

    lat_trigger: list[int] = []
    lat_receive: list[int] = []
    lat_result: list[int] = []

    for rec in records:
        if v := rec.get("latency_trigger_to_receive_ms"):
            lat_trigger.append(int(v))
        if v := rec.get("latency_receive_to_detect_ms"):
            lat_receive.append(int(v))
        if v := rec.get("latency_todetect_to_result_ms"):
            lat_result.append(int(v))

    for rec in ng_records:
        cam_key = rec.get("camera_uuid") or rec.get("camera_id")
        cam = str(cam_key or "")
        row = str(rec.get("row", ""))
        scan = str(rec.get("scan_pass", ""))
        by_camera[cam] += 1
        by_row[row] += 1
        by_scan[scan] += 1
        for d in rec.get("defects") or []:
            dtype = str(d.get("type", "unknown"))
            by_type[dtype] += 1

    timestamps: list[datetime] = []
    for rec in records:
        ts = rec.get("timestamp")
        if ts:
            timestamps.append(datetime.fromisoformat(str(ts)))

    scans, groups = filter_scans_and_groups(records, scans, groups)

    yolo_times: list[int] = []
    if scans:
        for s in scans:
            if s.get("yolo_infer_ms") is not None:
                yolo_times.append(int(s["yolo_infer_ms"]))

    if records and not meta.get("group_id") and records[0].get("group_id"):
        meta.setdefault("group_id", records[0]["group_id"])
    if records and not meta.get("batch_id") and records[0].get("batch_id"):
        meta.setdefault("batch_id", records[0]["batch_id"])

    payload: dict[str, Any] = {
        **meta,
        "total_caps": total,
        "ok_count": ok_count,
        "ng_count": ng_count,
        "defect_rate": defect_rate,
        "defect_by_type": dict(by_type),
        "defect_by_camera": {f"camera_{k}": v for k, v in sorted(by_camera.items())},
        "defect_by_row": {f"row_{k}": v for k, v in sorted(by_row.items())},
        "defect_by_scan_pass": {f"pass_{k}": v for k, v in sorted(by_scan.items())},
        "ng_records": ng_records,
        "avg_latency_trigger_to_receive_ms": _avg(lat_trigger),
        "avg_latency_receive_to_detect_ms": _avg(lat_receive),
        "avg_latency_todetect_to_result_ms": _avg(lat_result),
        "avg_yolo_infer_ms": _avg(yolo_times),
        "scan_count": len(scans) if scans is not None else None,
        "group_count": len(groups) if groups is not None else None,
    }
    if timestamps:
        payload["time_range_start"] = min(timestamps)
        payload["time_range_end"] = max(timestamps)

    payload["detection_stats"] = build_detection_stats(
        records,
        scans=scans,
        groups=groups,
        meta=meta,
    )
    return payload


def backend_data_from_aggregated(
    req: DataRequest,
    aggregated: dict[str, Any],
) -> BackendData:
    """按 required_fields 从聚合结果组装 BackendData。"""
    payload: dict[str, Any] = {}
    for field in req.required_fields:
        if field in aggregated:
            payload[field] = aggregated[field]
    return BackendData.model_validate(payload)


def fetch_defect_backend_data(req: DataRequest) -> BackendData:
    """模拟缺陷检测后端：按 required_fields 返回聚合数据。"""
    meta, records = _load_batch_records()
    records = filter_caps(
        records,
        time_range_start=req.time_range_start,
        time_range_end=req.time_range_end,
        group_id=req.group_id,
        batch_id=req.batch_id,
        camera_uuid=req.camera_uuid,
    )
    if req.batch_id:
        meta["batch_id"] = req.batch_id
    elif records:
        meta.setdefault("batch_id", records[0].get("batch_id"))
    if req.group_id:
        meta["group_id"] = req.group_id
    elif records:
        meta.setdefault("group_id", records[0].get("group_id"))
    if req.line_id:
        meta["line_id"] = req.line_id
    if req.device_id:
        meta["device_id"] = req.device_id

    aggregated = aggregate_defect_records(records, meta=meta)
    return backend_data_from_aggregated(req, aggregated)
