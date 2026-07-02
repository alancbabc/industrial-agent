"""发往后端的数据需求声明。"""

from __future__ import annotations

from datetime import datetime
from typing import Literal

from pydantic import BaseModel, ConfigDict, Field

PRODUCTION_FIELDS = Literal[
    "machine_id",
    "machine_start_time",
    "output_count",
    "downtime_minutes",
    "target_output",
]

DEFECT_FIELDS = Literal[
    "batch_id",
    "group_id",
    "line_id",
    "device_id",
    "time_range_start",
    "time_range_end",
    "total_caps",
    "ok_count",
    "ng_count",
    "defect_rate",
    "defect_by_type",
    "defect_by_camera",
    "defect_by_row",
    "defect_by_scan_pass",
    "ng_records",
    "avg_latency_trigger_to_receive_ms",
    "avg_latency_receive_to_detect_ms",
    "avg_latency_todetect_to_result_ms",
    "avg_yolo_infer_ms",
    "scan_count",
    "group_count",
    "detection_stats",
]

AVAILABLE_FIELDS = Literal[
    "machine_id",
    "machine_start_time",
    "output_count",
    "downtime_minutes",
    "target_output",
    "batch_id",
    "group_id",
    "line_id",
    "device_id",
    "time_range_start",
    "time_range_end",
    "total_caps",
    "ok_count",
    "ng_count",
    "defect_rate",
    "defect_by_type",
    "defect_by_camera",
    "defect_by_row",
    "defect_by_scan_pass",
    "ng_records",
    "avg_latency_trigger_to_receive_ms",
    "avg_latency_receive_to_detect_ms",
    "avg_latency_todetect_to_result_ms",
    "avg_yolo_infer_ms",
    "scan_count",
    "group_count",
    "detection_stats",
]

DataRequestIntent = Literal["production_analysis", "defect_detection"]


class DataRequest(BaseModel):
    """Agent 告诉后端「我需要哪些数据」，后端自行决定怎么查。"""

    model_config = ConfigDict(extra="forbid")

    request_id: str = Field(..., description="与本次对话关联的追踪 ID")
    intent: DataRequestIntent = Field(
        default="production_analysis",
        description="数据需求所属业务 intent",
    )
    required_fields: list[AVAILABLE_FIELDS] = Field(
        ...,
        min_length=1,
        description="需要后端返回的字段列表",
    )
    batch_id: str | None = Field(default=None, description="缺陷检测：可选 batch 过滤（B{n}）")
    group_id: str | None = Field(default=None, description="缺陷检测：可选分析组过滤（G{n}）")
    camera_uuid: str | None = Field(default=None, description="缺陷检测：可选相机 UUID 过滤")
    time_range_start: datetime | None = Field(
        default=None,
        description="缺陷检测：cap.timestamp 下限（查询过滤；也可作为返回字段）",
    )
    time_range_end: datetime | None = Field(
        default=None,
        description="缺陷检测：cap.timestamp 上限（查询过滤；也可作为返回字段）",
    )
    line_id: str | None = Field(default=None, description="缺陷检测：可选产线过滤")
    device_id: str | None = Field(default=None, description="缺陷检测：可选设备过滤")
