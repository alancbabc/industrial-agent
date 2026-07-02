"""后端返回给 Agent 的数据结构。"""

from __future__ import annotations

import json
from datetime import datetime
from typing import Any

from pydantic import BaseModel, ConfigDict, Field


class BackendData(BaseModel):
    """后端按 ``DataRequest.required_fields`` 返回的载荷。

    ``extra="allow"`` 以兼容后端多返字段的场景。
    """

    model_config = ConfigDict(extra="allow")

    # production_analysis
    machine_id: str | None = Field(default=None)
    machine_start_time: datetime | None = Field(default=None)
    output_count: int | None = Field(default=None)
    downtime_minutes: int | None = Field(default=None)
    target_output: int | None = Field(default=None)

    # defect_detection
    batch_id: str | None = Field(default=None)
    group_id: str | None = Field(default=None)
    line_id: str | None = Field(default=None)
    device_id: str | None = Field(default=None)
    time_range_start: datetime | None = Field(default=None)
    time_range_end: datetime | None = Field(default=None)
    total_caps: int | None = Field(default=None)
    ok_count: int | None = Field(default=None)
    ng_count: int | None = Field(default=None)
    defect_rate: float | None = Field(default=None)
    defect_by_type: dict[str, int] | None = Field(default=None)
    defect_by_camera: dict[str, int] | None = Field(default=None)
    defect_by_row: dict[str, int] | None = Field(default=None)
    defect_by_scan_pass: dict[str, int] | None = Field(default=None)
    ng_records: list[dict[str, Any]] | None = Field(default=None)
    avg_latency_trigger_to_receive_ms: float | None = Field(default=None)
    avg_latency_receive_to_detect_ms: float | None = Field(default=None)
    avg_latency_todetect_to_result_ms: float | None = Field(default=None)
    avg_yolo_infer_ms: float | None = Field(default=None)
    scan_count: int | None = Field(default=None)
    group_count: int | None = Field(default=None)
    detection_stats: dict[str, Any] | None = Field(
        default=None,
        description="四维度统计：overall / by_group / by_camera / caps",
    )

    def to_prompt_text(self) -> str:
        """将非空字段转为可嵌入 prompt 的文本。"""
        lines: list[str] = []
        data = {k: v for k, v in self.model_dump().items() if v is not None}
        for k, v in data.items():
            if isinstance(v, (dict, list)):
                lines.append(f"- {k}: {json.dumps(v, ensure_ascii=False)}")
            else:
                lines.append(f"- {k}: {v}")
        return "\n".join(lines) if lines else "(无数据)"
