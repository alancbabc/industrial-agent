"""Planner 结构化输出协议。"""

from __future__ import annotations

from datetime import datetime
from typing import Literal

from pydantic import BaseModel, ConfigDict, Field, model_validator

from app.schemas.data_request import AVAILABLE_FIELDS
from app.schemas.planning_output import PlanStep

AnalysisIntent = Literal["production_analysis", "defect_detection"]


class PlannerDecision(BaseModel):
    """统一的 Planner 输出：可覆盖 math / production / defect / chat 路径。"""

    model_config = ConfigDict(extra="forbid")

    intent: Literal[
        "math_expression",
        "production_analysis",
        "defect_detection",
        "general_chat",
    ]
    expression: str | None = Field(default=None, description="math_expression 的算式")

    analysis_goal: str | None = Field(
        default=None,
        description="production_analysis / defect_detection 的分析目标",
    )
    steps: list[PlanStep] | None = Field(default=None, description="分析类 intent 的执行计划")
    required_fields: list[AVAILABLE_FIELDS] | None = Field(
        default=None,
        description="需要从后端获取的字段列表",
    )
    message: str | None = Field(default=None, description="general_chat 的用户消息（可选）")

    time_range_start: datetime | None = Field(
        default=None,
        description="defect_detection：cap.timestamp 下限（ISO8601）",
    )
    time_range_end: datetime | None = Field(
        default=None,
        description="defect_detection：cap.timestamp 上限（ISO8601）",
    )
    camera_uuid: str | None = Field(default=None, description="defect_detection：相机 UUID 过滤")
    group_id: str | None = Field(default=None, description="defect_detection：分析组 G{n} 过滤")
    batch_id: str | None = Field(default=None, description="defect_detection：批次 B{n} 过滤")

    @model_validator(mode="after")
    def validate_by_intent(self) -> "PlannerDecision":
        if self.intent == "math_expression":
            if not (self.expression or "").strip():
                msg = "intent=math_expression 时 expression 不能为空"
                raise ValueError(msg)
            return self

        if self.intent == "general_chat":
            return self

        if self.intent == "production_analysis":
            if not (self.analysis_goal or "").strip():
                msg = "intent=production_analysis 时 analysis_goal 不能为空"
                raise ValueError(msg)
            if not self.steps:
                msg = "intent=production_analysis 时 steps 不能为空"
                raise ValueError(msg)
            if not self.required_fields:
                msg = "intent=production_analysis 时 required_fields 不能为空"
                raise ValueError(msg)
            return self

        if self.intent == "defect_detection":
            if not (self.analysis_goal or "").strip():
                msg = "intent=defect_detection 时 analysis_goal 不能为空"
                raise ValueError(msg)
            if not self.steps:
                msg = "intent=defect_detection 时 steps 不能为空"
                raise ValueError(msg)
            if not self.required_fields:
                msg = "intent=defect_detection 时 required_fields 不能为空"
                raise ValueError(msg)
            return self

        return self
