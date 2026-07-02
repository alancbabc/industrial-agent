"""设备检测 log 解析：5-Pass 构建 cap / scan / group 三级记录。"""

from __future__ import annotations

import logging
import re
from collections import defaultdict
from collections.abc import Iterable
from dataclasses import dataclass
from datetime import datetime, timedelta, timezone
from typing import Any

from app.services.log_event_parser import LogEventKind, parse_log_line, parse_log_lines

logger = logging.getLogger(__name__)

TZ_CN = timezone(timedelta(hours=8))

YOLO_DETECT_RE = re.compile(
    r"^(?P<ts>\d{4}-\d{2}-\d{2} \d{2}:\d{2}:\d{2}\.\d{3}).*?"
    r"相机 (?P<camera>[A-Z0-9]+) 触发ID (?P<trigger>\d+) 检测完成，"
    r"isOK = (?P<is_ok>[01]), 结果 = (?P<result>.+)$"
)


@dataclass(frozen=True, slots=True)
class YoloDetectionLine:
    timestamp: datetime
    camera_uuid: str
    trigger_id: int
    is_ok: bool
    result_codes: tuple[str, ...]
    raw_line: str


@dataclass
class DetectionRecords:
    caps: list[dict[str, Any]]
    scans: list[dict[str, Any]]
    groups: list[dict[str, Any]]


def parse_yolo_line(raw_line: str) -> YoloDetectionLine | None:
    """从单行 raw log 解析 YOLO @301；非匹配行返回 None。"""
    line = raw_line.rstrip("\n")
    if "YOLODetector::doWork@301" not in line or "检测完成" not in line:
        return None
    match = YOLO_DETECT_RE.match(line)
    if not match:
        return None
    ts = datetime.strptime(match.group("ts"), "%Y-%m-%d %H:%M:%S.%f").replace(tzinfo=TZ_CN)
    codes = tuple(code.strip() for code in match.group("result").split(",") if code.strip())
    return YoloDetectionLine(
        timestamp=ts,
        camera_uuid=match.group("camera"),
        trigger_id=int(match.group("trigger")),
        is_ok=match.group("is_ok") == "1",
        result_codes=codes,
        raw_line=line,
    )


def _result_and_defects(codes: tuple[str, ...]) -> tuple[str, list[dict[str, Any]]]:
    if len(codes) == 1 and codes[0] == "OK":
        return "OK", []
    defects = [{"type": code} for code in codes if code != "OK"]
    return "NG", defects


def _group_start_from_id(group_id: str) -> int | None:
    if group_id.startswith("G"):
        try:
            return int(group_id[1:])
        except ValueError:
            return None
    if group_id.startswith("B"):
        try:
            return int(group_id[1:])
        except ValueError:
            return None
    return None


def _normalize_group_filter(group_or_batch: str) -> tuple[str, str]:
    """返回 (group_id, batch_id) 对。"""
    if group_or_batch.startswith("G"):
        n = group_or_batch[1:]
        return group_or_batch, f"B{n}"
    if group_or_batch.startswith("B"):
        n = group_or_batch[1:]
        return f"G{n}", group_or_batch
    return f"G{group_or_batch}", f"B{group_or_batch}"


def build_detection_records(
    raw_lines: Iterable[str],
    *,
    line_id: str = "CAP-LINE-01",
    device_id: str = "DETECTOR-01",
    complete_groups_only: bool = True,
) -> DetectionRecords:
    """5-Pass 解析 raw log，输出 cap / scan / group 三级记录。"""
    lines = list(raw_lines)
    events = parse_log_lines(lines)

    trigger_scan_pass: dict[int, int] = {}
    last_scan_pass: int | None = None
    last_receive_trigger: int | None = None

    cap_latencies: dict[tuple[int, str], dict[str, int]] = defaultdict(dict)
    yolo_by_trigger: dict[int, dict[str, Any]] = defaultdict(dict)
    detections: dict[int, dict[str, YoloDetectionLine]] = defaultdict(dict)
    plc_complete_times: list[datetime] = []

    for ev in events:
        if ev.kind == LogEventKind.BRIDGE:
            sp = ev.payload.get("scan_pass")
            if sp in (1, 2, 3):
                last_scan_pass = sp
            continue

        if ev.kind == LogEventKind.RECEIVE_IMAGE:
            tid = ev.payload["trigger_id"]
            cam = ev.payload["camera_uuid"]
            last_receive_trigger = tid
            if tid not in trigger_scan_pass and last_scan_pass is not None:
                trigger_scan_pass[tid] = last_scan_pass
            cap_latencies[(tid, cam)]["latency_trigger_to_receive_ms"] = ev.payload[
                "latency_trigger_to_receive_ms"
            ]
            continue

        if ev.kind == LogEventKind.GO_TO_DETECT:
            tid = ev.payload["trigger_id"]
            cam = ev.payload["camera_uuid"]
            cap_latencies[(tid, cam)]["latency_receive_to_detect_ms"] = ev.payload[
                "latency_receive_to_detect_ms"
            ]
            continue

        if ev.kind == LogEventKind.BOTTLE_RESULT:
            tid = ev.payload["trigger_id"]
            cam = ev.payload["camera_uuid"]
            cap_latencies[(tid, cam)]["latency_todetect_to_result_ms"] = ev.payload[
                "latency_todetect_to_result_ms"
            ]
            continue

        if ev.kind == LogEventKind.YOLO_PREFLIGHT and last_receive_trigger is not None:
            yolo_by_trigger[last_receive_trigger]["yolo_image_count"] = ev.payload["yolo_image_count"]
            if ev.timestamp:
                yolo_by_trigger[last_receive_trigger].setdefault("timestamp_start", ev.timestamp)
            continue

        if ev.kind == LogEventKind.YOLO_INFER_START and last_receive_trigger is not None:
            if ev.timestamp:
                yolo_by_trigger[last_receive_trigger]["timestamp_start"] = ev.timestamp
            continue

        if ev.kind == LogEventKind.YOLO_INFER_END and last_receive_trigger is not None:
            yolo_by_trigger[last_receive_trigger]["yolo_infer_ms"] = ev.payload["yolo_infer_ms"]
            if ev.timestamp:
                yolo_by_trigger[last_receive_trigger]["timestamp_end"] = ev.timestamp
            continue

        if ev.kind == LogEventKind.YOLO_DETECT:
            parsed = parse_yolo_line(ev.raw_line)
            if parsed:
                detections[parsed.trigger_id][parsed.camera_uuid] = parsed
            continue

        if ev.kind == LogEventKind.GROUP_PLC_COMPLETE and ev.timestamp:
            plc_complete_times.append(ev.timestamp)

    trigger_ids = sorted(detections)
    caps: list[dict[str, Any]] = []
    scans: list[dict[str, Any]] = []
    groups: list[dict[str, Any]] = []

    idx = 0
    while idx < len(trigger_ids):
        if idx + 2 >= len(trigger_ids):
            break
        t0, t1, t2 = trigger_ids[idx], trigger_ids[idx + 1], trigger_ids[idx + 2]
        if t1 != t0 + 1 or t2 != t0 + 2:
            idx += 1
            continue

        group_triggers = (t0, t1, t2)
        group_id = f"G{t0}"
        batch_id = f"B{t0}"
        group_caps: list[dict[str, Any]] = []
        group_scans: list[dict[str, Any]] = []
        complete = True
        cap_index = 0

        for trigger_id in group_triggers:
            cameras = detections.get(trigger_id, {})
            if len(cameras) != 4:
                complete = False
                break

            scan_pass = trigger_scan_pass.get(trigger_id, 0)
            yolo = yolo_by_trigger.get(trigger_id, {})
            scan_id = f"S{trigger_id}"
            scan_caps = 0
            scan_ts: list[datetime] = []

            for camera_uuid, detection in sorted(cameras.items()):
                cap_index += 1
                scan_caps += 1
                scan_ts.append(detection.timestamp)
                result, defects = _result_and_defects(detection.result_codes)
                lat = cap_latencies.get((trigger_id, camera_uuid), {})
                cap = {
                    "group_id": group_id,
                    "batch_id": batch_id,
                    "scan_id": scan_id,
                    "line_id": line_id,
                    "device_id": device_id,
                    "scan_pass": scan_pass,
                    "row": scan_pass,
                    "camera_uuid": camera_uuid,
                    "cap_index": cap_index,
                    "trigger_id": trigger_id,
                    "result": result,
                    "defects": defects,
                    "is_ok": detection.is_ok,
                    "timestamp": detection.timestamp.isoformat(),
                    **lat,
                }
                group_caps.append(cap)

            ts_start = yolo.get("timestamp_start")
            ts_end = yolo.get("timestamp_end")
            if isinstance(ts_start, datetime):
                ts_start = ts_start.isoformat()
            if isinstance(ts_end, datetime):
                ts_end = ts_end.isoformat()
            group_scans.append(
                {
                    "scan_id": scan_id,
                    "trigger_id": trigger_id,
                    "scan_pass": scan_pass,
                    "group_id": group_id,
                    "yolo_image_count": yolo.get("yolo_image_count"),
                    "yolo_infer_ms": yolo.get("yolo_infer_ms"),
                    "timestamp_start": ts_start,
                    "timestamp_end": ts_end,
                    "cap_count": scan_caps,
                }
            )

        if complete and len(group_caps) == 12:
            caps.extend(group_caps)
            scans.extend(group_scans)
            cap_ts = [datetime.fromisoformat(c["timestamp"]) for c in group_caps]
            plc_group_complete = any(
                min(cap_ts) <= t <= max(cap_ts) for t in plc_complete_times
            )
            groups.append(
                {
                    "group_id": group_id,
                    "batch_id": batch_id,
                    "trigger_ids": list(group_triggers),
                    "timestamp_start": min(cap_ts).isoformat(),
                    "timestamp_end": max(cap_ts).isoformat(),
                    "scan_count": 3,
                    "cap_count": 12,
                    "plc_group_complete": plc_group_complete,
                }
            )
        elif group_caps and not complete_groups_only:
            caps.extend(group_caps)
            scans.extend(group_scans)
            cap_ts = [datetime.fromisoformat(c["timestamp"]) for c in group_caps]
            groups.append(
                {
                    "group_id": group_id,
                    "batch_id": batch_id,
                    "trigger_ids": list(group_triggers),
                    "timestamp_start": min(cap_ts).isoformat(),
                    "timestamp_end": max(cap_ts).isoformat(),
                    "scan_count": len(group_scans),
                    "cap_count": len(group_caps),
                    "plc_group_complete": False,
                }
            )
        elif group_caps:
            logger.warning(
                "跳过残缺分析组 %s：trigger=%s，cap 数=%s",
                group_id,
                group_triggers,
                len(group_caps),
            )
        idx += 3

    return DetectionRecords(caps=caps, scans=scans, groups=groups)


def filter_caps(
    caps: list[dict[str, Any]],
    *,
    time_range_start: datetime | None = None,
    time_range_end: datetime | None = None,
    group_id: str | None = None,
    batch_id: str | None = None,
    camera_uuid: str | None = None,
) -> list[dict[str, Any]]:
    """按时间范围与维度过滤 cap 记录。"""
    out = caps
    if group_id:
        gid, bid = _normalize_group_filter(group_id)
        out = [c for c in out if c.get("group_id") == gid or c.get("batch_id") == bid]
    elif batch_id:
        gid, bid = _normalize_group_filter(batch_id)
        out = [c for c in out if c.get("batch_id") == bid or c.get("group_id") == gid]
    if camera_uuid:
        out = [c for c in out if c.get("camera_uuid") == camera_uuid]
    if time_range_start or time_range_end:
        filtered: list[dict[str, Any]] = []
        for c in out:
            ts = datetime.fromisoformat(str(c["timestamp"]))
            if time_range_start and ts < time_range_start:
                continue
            if time_range_end and ts > time_range_end:
                continue
            filtered.append(c)
        out = filtered
    return out


def normalize_to_cap_records(
    raw_lines: Iterable[str],
    *,
    line_id: str = "CAP-LINE-01",
    device_id: str = "DETECTOR-01",
) -> list[dict[str, Any]]:
    """兼容入口：返回完整分析组的 cap 列表。"""
    return build_detection_records(
        raw_lines,
        line_id=line_id,
        device_id=device_id,
        complete_groups_only=True,
    ).caps
