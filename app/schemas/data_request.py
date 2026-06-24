"""JSON 2：发往后端的数据需求声明。"""

from __future__ import annotations

from typing import Literal

from pydantic import BaseModel, ConfigDict, Field

AVAILABLE_FIELDS = Literal[
    "machine_id",
    "machine_start_time",
    "output_count",
    "downtime_minutes",
    "target_output",
]


class DataRequest(BaseModel):
    """Agent 告诉后端「我需要哪些数据」，后端自行决定怎么查。"""

    model_config = ConfigDict(extra="forbid")

    request_id: str = Field(..., description="与本次对话关联的追踪 ID")
    intent: Literal["production_analysis"] = "production_analysis"
    required_fields: list[AVAILABLE_FIELDS] = Field(
        ...,
        min_length=1,
        description="需要后端返回的字段列表",
    )
