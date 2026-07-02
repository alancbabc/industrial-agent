"""设备 log 逐行分类解析：Bridge / CameraData / YOLO / Process。"""

from __future__ import annotations

import re
from collections.abc import Iterable
from dataclasses import dataclass, field
from datetime import datetime, timedelta, timezone
from enum import Enum
from typing import Any

TZ_CN = timezone(timedelta(hours=8))

_TS_PREFIX = r"^(?P<ts>\d{4}-\d{2}-\d{2} \d{2}:\d{2}:\d{2}\.\d{3})"


class LogEventKind(str, Enum):
    BRIDGE = "bridge"
    RECEIVE_IMAGE = "receive_image"
    GO_TO_DETECT = "go_to_detect"
    BOTTLE_RESULT = "bottle_result"
    YOLO_PREFLIGHT = "yolo_preflight"
    YOLO_INFER_START = "yolo_infer_start"
    YOLO_INFER_END = "yolo_infer_end"
    YOLO_DETECT = "yolo_detect"
    GROUP_PLC_COMPLETE = "group_plc_complete"
    UNKNOWN = "unknown"


@dataclass
class LogEvent:
    kind: LogEventKind
    timestamp: datetime | None
    raw_line: str
    line_no: int | None = None
    payload: dict[str, Any] = field(default_factory=dict)


_RE_BRIDGE = re.compile(
    _TS_PREFIX + r".*?\[WuLiangYeProcess::onBridgeDataChanged@\d+\].*?PLC信号桥收到 (?P<scan_pass>\d+)",
)
_RE_RECEIVE = re.compile(
    _TS_PREFIX + r".*?\[CameraData::setReceiveImage@\d+\] 相机 (?P<camera>[A-Z0-9]+), "
    r"物料 (?P<trigger>\d+), 触发->收图 (?P<ms>\d+)ms",
)
_RE_GO_DETECT = re.compile(
    _TS_PREFIX + r".*?\[CameraData::setGoToDetect@\d+\] 相机 (?P<camera>[A-Z0-9]+), "
    r"物料 (?P<trigger>\d+), 收图->toDetect (?P<ms>\d+)ms",
)
_RE_BOTTLE = re.compile(
    _TS_PREFIX + r".*?\[CameraData::setBottleResult@\d+\] 相机 (?P<camera>[A-Z0-9]+), "
    r"物料 (?P<trigger>\d+), toDetect->getResult (?P<ms>\d+)ms",
)
_RE_YOLO_204 = re.compile(
    _TS_PREFIX + r".*?\[YOLODetector::doWork@204\].*?预计可输入深度学习的图像数量 = (?P<count>\d+)",
)
_RE_YOLO_278 = re.compile(
    _TS_PREFIX + r".*?\[YOLODetector::doWork@278\].*?outDefectListSize = (?P<size>\d+), 耗时ms = (?P<ms>\d+)",
)
_RE_YOLO_301 = re.compile(
    _TS_PREFIX + r".*?\[YOLODetector::doWork@301\] 相机 (?P<camera>[A-Z0-9]+) 触发ID (?P<trigger>\d+) "
    r"检测完成，isOK = (?P<is_ok>[01]), 结果 = (?P<result>.+)$",
)
_RE_GROUP_PLC = re.compile(_TS_PREFIX + r".*?\[WuLiangYeProcess::doWork@394\] 业务主干向PLC发送批次处理结果")


def _parse_ts(ts_str: str) -> datetime:
    return datetime.strptime(ts_str, "%Y-%m-%d %H:%M:%S.%f").replace(tzinfo=TZ_CN)


def parse_log_line(raw_line: str, *, line_no: int | None = None) -> LogEvent:
    """将单行 raw log 分类为结构化 LogEvent。"""
    line = raw_line.rstrip("\n")

    m = _RE_BRIDGE.search(line)
    if m:
        sp = int(m.group("scan_pass"))
        return LogEvent(
            kind=LogEventKind.BRIDGE,
            timestamp=_parse_ts(m.group("ts")),
            raw_line=line,
            line_no=line_no,
            payload={"scan_pass": sp if sp in (1, 2, 3) else None, "bridge_signal": sp},
        )

    for kind, pattern, key_ms in (
        (LogEventKind.RECEIVE_IMAGE, _RE_RECEIVE, "latency_trigger_to_receive_ms"),
        (LogEventKind.GO_TO_DETECT, _RE_GO_DETECT, "latency_receive_to_detect_ms"),
        (LogEventKind.BOTTLE_RESULT, _RE_BOTTLE, "latency_todetect_to_result_ms"),
    ):
        m = pattern.search(line)
        if m:
            return LogEvent(
                kind=kind,
                timestamp=_parse_ts(m.group("ts")),
                raw_line=line,
                line_no=line_no,
                payload={
                    "camera_uuid": m.group("camera"),
                    "trigger_id": int(m.group("trigger")),
                    key_ms: int(m.group("ms")),
                },
            )

    m = _RE_YOLO_204.search(line)
    if m:
        return LogEvent(
            kind=LogEventKind.YOLO_PREFLIGHT,
            timestamp=_parse_ts(m.group("ts")),
            raw_line=line,
            line_no=line_no,
            payload={"yolo_image_count": int(m.group("count"))},
        )

    if "YOLODetector::doWork@231" in line and "深度学习接口开始推理" in line:
        ts_m = re.match(_TS_PREFIX, line)
        ts = _parse_ts(ts_m.group("ts")) if ts_m else None
        return LogEvent(
            kind=LogEventKind.YOLO_INFER_START,
            timestamp=ts,
            raw_line=line,
            line_no=line_no,
            payload={},
        )

    m = _RE_YOLO_278.search(line)
    if m:
        return LogEvent(
            kind=LogEventKind.YOLO_INFER_END,
            timestamp=_parse_ts(m.group("ts")),
            raw_line=line,
            line_no=line_no,
            payload={
                "yolo_infer_ms": int(m.group("ms")),
                "out_defect_list_size": int(m.group("size")),
            },
        )

    m = _RE_YOLO_301.search(line)
    if m:
        codes = tuple(c.strip() for c in m.group("result").split(",") if c.strip())
        return LogEvent(
            kind=LogEventKind.YOLO_DETECT,
            timestamp=_parse_ts(m.group("ts")),
            raw_line=line,
            line_no=line_no,
            payload={
                "camera_uuid": m.group("camera"),
                "trigger_id": int(m.group("trigger")),
                "is_ok": m.group("is_ok") == "1",
                "result_codes": codes,
            },
        )

    m = _RE_GROUP_PLC.search(line)
    if m:
        return LogEvent(
            kind=LogEventKind.GROUP_PLC_COMPLETE,
            timestamp=_parse_ts(m.group("ts")),
            raw_line=line,
            line_no=line_no,
            payload={},
        )

    return LogEvent(
        kind=LogEventKind.UNKNOWN,
        timestamp=None,
        raw_line=line,
        line_no=line_no,
        payload={},
    )


def parse_log_lines(
    raw_lines: list[str] | Iterable[str],
    *,
    line_offset: int = 1,
) -> list[LogEvent]:
    """批量解析 raw 行；``line_offset`` 为起始行号（默认 1）。"""
    events: list[LogEvent] = []
    for i, raw in enumerate(raw_lines):
        events.append(parse_log_line(raw, line_no=line_offset + i))
    return events
