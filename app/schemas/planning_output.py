"""一次 LLM 调用的完整输出：ExecutionPlan + DataRequest（production_analysis 专用）。"""

from __future__ import annotations

from typing import Literal

from pydantic import BaseModel, ConfigDict, Field

from app.schemas.data_request import AVAILABLE_FIELDS


class PlanStep(BaseModel):
    model_config = ConfigDict(extra="forbid")

    step: int = Field(..., ge=1)
    action: Literal["fetch_data", "compute", "summarize"]
    description: str = Field(..., min_length=1)


class PlanningOutput(BaseModel):
    """Planner 一次调用产出的完整结构（intent=production_analysis）。

    包含「解决流程」与「需要后端返回的字段列表」。
    """

    model_config = ConfigDict(extra="forbid")

    analysis_goal: str = Field(
        ...,
        min_length=1,
        description="用户想分析什么",
    )
    steps: list[PlanStep] = Field(
        ...,
        min_length=1,
        description="解决问题的步骤",
    )
    required_fields: list[AVAILABLE_FIELDS] = Field(
        ...,
        min_length=1,
        description="需要从后端获取的字段列表",
    )
