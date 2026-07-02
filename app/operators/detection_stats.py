"""检测 log 四维度统计：整体 / 组 / 相机 / 瓶盖。"""

from __future__ import annotations

from collections import Counter, defaultdict
from datetime import datetime
from typing import Any

_CAP_SUMMARY_KEYS = (
    "group_id",
    "batch_id",
    "scan_id",
    "trigger_id",
    "scan_pass",
    "row",
    "camera_uuid",
    "cap_index",
    "result",
    "is_ok",
    "defects",
    "timestamp",
    "latency_trigger_to_receive_ms",
    "latency_receive_to_detect_ms",
    "latency_todetect_to_result_ms",
)


def _avg(values: list[int | float]) -> float | None:
    if not values:
        return None
    return round(sum(values) / len(values), 2)


def _cap_bucket(caps: list[dict[str, Any]]) -> dict[str, Any]:
    """对 cap 列表计算计数与 NG 分布。"""
    total = len(caps)
    ng_caps = [c for c in caps if c.get("result") == "NG"]
    ok_count = total - len(ng_caps)
    ng_count = len(ng_caps)

    by_type: Counter[str] = Counter()
    by_scan: Counter[str] = Counter()
    lat_trigger: list[int] = []
    lat_receive: list[int] = []
    lat_result: list[int] = []

    for cap in caps:
        if v := cap.get("latency_trigger_to_receive_ms"):
            lat_trigger.append(int(v))
        if v := cap.get("latency_receive_to_detect_ms"):
            lat_receive.append(int(v))
        if v := cap.get("latency_todetect_to_result_ms"):
            lat_result.append(int(v))

    for cap in ng_caps:
        scan = str(cap.get("scan_pass", ""))
        by_scan[scan] += 1
        for defect in cap.get("defects") or []:
            by_type[str(defect.get("type", "unknown"))] += 1

    timestamps: list[datetime] = []
    for cap in caps:
        ts = cap.get("timestamp")
        if ts:
            timestamps.append(datetime.fromisoformat(str(ts)))

    bucket: dict[str, Any] = {
        "total_caps": total,
        "ok_count": ok_count,
        "ng_count": ng_count,
        "ng_rate": round(ng_count / total, 4) if total else 0.0,
        "defect_by_type": dict(by_type),
        "defect_by_scan_pass": {f"pass_{k}": v for k, v in sorted(by_scan.items())},
        "avg_latency_trigger_to_receive_ms": _avg(lat_trigger),
        "avg_latency_receive_to_detect_ms": _avg(lat_receive),
        "avg_latency_todetect_to_result_ms": _avg(lat_result),
    }
    if timestamps:
        bucket["time_range_start"] = min(timestamps).isoformat()
        bucket["time_range_end"] = max(timestamps).isoformat()
    return bucket


def _cap_summary(cap: dict[str, Any]) -> dict[str, Any]:
    return {k: cap[k] for k in _CAP_SUMMARY_KEYS if k in cap}


def filter_scans_and_groups(
    caps: list[dict[str, Any]],
    scans: list[dict[str, Any]] | None,
    groups: list[dict[str, Any]] | None,
) -> tuple[list[dict[str, Any]], list[dict[str, Any]]]:
    """将 scan/group 限定在与 caps 相同的 trigger / group 范围内。"""
    if not caps:
        return [], []
    trigger_ids = {c["trigger_id"] for c in caps if "trigger_id" in c}
    group_ids = {c["group_id"] for c in caps if c.get("group_id")}
    filtered_scans = [s for s in (scans or []) if s.get("trigger_id") in trigger_ids]
    filtered_groups = [g for g in (groups or []) if g.get("group_id") in group_ids]
    return filtered_scans, filtered_groups


def build_detection_stats(
    caps: list[dict[str, Any]],
    *,
    scans: list[dict[str, Any]] | None = None,
    groups: list[dict[str, Any]] | None = None,
    meta: dict[str, Any] | None = None,
) -> dict[str, Any]:
    """按整体、组、相机、瓶盖四个维度聚合统计。"""
    meta = meta or {}
    scans, groups = filter_scans_and_groups(caps, scans, groups)

    overall = _cap_bucket(caps)
    yolo_times = [int(s["yolo_infer_ms"]) for s in scans if s.get("yolo_infer_ms") is not None]
    overall["avg_yolo_infer_ms"] = _avg(yolo_times)
    overall["scan_count"] = len(scans)
    overall["group_count"] = len(groups)
    if meta.get("line_id"):
        overall["line_id"] = meta["line_id"]
    if meta.get("device_id"):
        overall["device_id"] = meta["device_id"]

    group_meta: dict[str, dict[str, Any]] = {g["group_id"]: g for g in groups if g.get("group_id")}
    by_group: dict[str, dict[str, Any]] = {}
    caps_by_group: dict[str, list[dict[str, Any]]] = defaultdict(list)
    for cap in caps:
        gid = cap.get("group_id")
        if gid:
            caps_by_group[str(gid)].append(cap)

    for group_id, group_caps in sorted(caps_by_group.items()):
        entry = _cap_bucket(group_caps)
        entry["group_id"] = group_id
        entry["batch_id"] = group_caps[0].get("batch_id") if group_caps else None
        gmeta = group_meta.get(group_id, {})
        entry["trigger_ids"] = gmeta.get("trigger_ids")
        entry["scan_count"] = len({c.get("trigger_id") for c in group_caps})
        entry["plc_group_complete"] = gmeta.get("plc_group_complete")
        if gmeta.get("timestamp_start"):
            entry["timestamp_start"] = gmeta["timestamp_start"]
        if gmeta.get("timestamp_end"):
            entry["timestamp_end"] = gmeta["timestamp_end"]
        group_triggers = {c.get("trigger_id") for c in group_caps}
        group_yolo = [
            int(s["yolo_infer_ms"])
            for s in scans
            if s.get("trigger_id") in group_triggers and s.get("yolo_infer_ms") is not None
        ]
        entry["avg_yolo_infer_ms"] = _avg(group_yolo)
        by_group[group_id] = entry

    by_camera: dict[str, dict[str, Any]] = {}
    caps_by_camera: dict[str, list[dict[str, Any]]] = defaultdict(list)
    for cap in caps:
        cam = cap.get("camera_uuid")
        if cam:
            caps_by_camera[str(cam)].append(cap)

    for camera_uuid, camera_caps in sorted(caps_by_camera.items()):
        entry = _cap_bucket(camera_caps)
        entry["camera_uuid"] = camera_uuid
        by_camera[camera_uuid] = entry

    cap_summaries = [_cap_summary(c) for c in caps]

    by_scan: dict[str, dict[str, Any]] = {}
    caps_by_trigger: dict[int, list[dict[str, Any]]] = defaultdict(list)
    for cap in caps:
        tid = cap.get("trigger_id")
        if tid is not None:
            caps_by_trigger[int(tid)].append(cap)

    for scan in scans:
        scan_id = str(scan.get("scan_id") or f"S{scan.get('trigger_id')}")
        trigger_id = scan.get("trigger_id")
        scan_caps = caps_by_trigger.get(int(trigger_id), []) if trigger_id is not None else []
        entry = _cap_bucket(scan_caps)
        entry["scan_id"] = scan_id
        entry["trigger_id"] = trigger_id
        entry["scan_pass"] = scan.get("scan_pass")
        entry["group_id"] = scan.get("group_id")
        entry["yolo_image_count"] = scan.get("yolo_image_count")
        entry["yolo_infer_ms"] = scan.get("yolo_infer_ms")
        if scan.get("timestamp_start"):
            entry["timestamp_start"] = scan["timestamp_start"]
        if scan.get("timestamp_end"):
            entry["timestamp_end"] = scan["timestamp_end"]
        by_scan[scan_id] = entry

    return {
        "overall": overall,
        "by_group": by_group,
        "by_camera": by_camera,
        "by_scan": by_scan,
        "caps": cap_summaries,
    }
