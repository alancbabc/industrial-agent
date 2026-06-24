"""Planner 结构化输出协议。"""

from __future__ import annotations

from typing import Literal

from pydantic import BaseModel, ConfigDict, Field, model_validator

from app.schemas.data_request import AVAILABLE_FIELDS
from app.schemas.planning_output import PlanStep


class PlannerDecision(BaseModel):
    """统一的 Planner 输出：可覆盖 math 与 production 两种路径。"""

    model_config = ConfigDict(extra="forbid")

    intent: Literal["math_expression", "production_analysis", "general_chat"]
    expression: str | None = Field(default=None, description="math_expression 的算式")

    analysis_goal: str | None = Field(default=None, description="production_analysis 的分析目标")
    steps: list[PlanStep] | None = Field(default=None, description="production_analysis 的执行计划")
    required_fields: list[AVAILABLE_FIELDS] | None = Field(
        default=None,
        description="production_analysis 需要的后端字段",
    )
    message: str | None = Field(default=None, description="general_chat 的用户消息（可选）")

    @model_validator(mode="after")
    def validate_by_intent(self) -> "PlannerDecision":
        if self.intent == "math_expression":
            if not (self.expression or "").strip():
                msg = "intent=math_expression 时 expression 不能为空"
                raise ValueError(msg)
            return self

        if self.intent == "general_chat":
            return self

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

