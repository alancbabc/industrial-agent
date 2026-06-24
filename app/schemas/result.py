"""工具或流水线产生的结构化结果（demo：type=object）。"""

from __future__ import annotations

from datetime import datetime
from typing import Any, Literal

from pydantic import BaseModel, ConfigDict, Field


class ResultData(BaseModel):
    """载荷主体：至少包含 ``timestamp``；其余键由业务填充（demo 可为空）。"""

    model_config = ConfigDict(extra="allow")

    timestamp: datetime = Field(
        ...,
        description="数据侧时间戳（与顶层 generated_at 可同源或表示数据时效）",
    )


class Result(BaseModel):
    """
    统一结果信封。

    - ``type`` 固定为 ``object``（demo 阶段单一形态）。
    - ``generated_at``：结果生成时间；``data.timestamp``：载荷内时间戳。
    """

    model_config = ConfigDict(extra="forbid")

    type: Literal["object"] = "object"
    generated_at: datetime
    data: ResultData

    @classmethod
    def build(
        cls,
        *,
        generated_at: datetime,
        data_timestamp: datetime,
        **data_extra: Any,
    ) -> Result:
        """便捷构造：合并 ``data`` 固定字段与额外键。"""
        return cls(
            generated_at=generated_at,
            data=ResultData(timestamp=data_timestamp, **data_extra),
        )
