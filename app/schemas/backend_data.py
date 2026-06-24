"""后端返回给 Agent 的数据结构。"""

from __future__ import annotations

from datetime import datetime
from typing import Any

from pydantic import BaseModel, ConfigDict, Field


class BackendData(BaseModel):
    """后端按 ``DataRequest.required_fields`` 返回的载荷。

    ``extra="allow"`` 以兼容后端多返字段的场景。
    """

    model_config = ConfigDict(extra="allow")

    machine_id: str | None = Field(default=None)
    machine_start_time: datetime | None = Field(default=None)
    output_count: int | None = Field(default=None)
    downtime_minutes: int | None = Field(default=None)
    target_output: int | None = Field(default=None)

    def to_prompt_text(self) -> str:
        """将非空字段转为可嵌入 prompt 的文本。"""
        lines: list[str] = []
        data = {k: v for k, v in self.model_dump().items() if v is not None}
        for k, v in data.items():
            lines.append(f"- {k}: {v}")
        return "\n".join(lines) if lines else "(无数据)"
