"""Planner 输出的结构化任务计划。"""

from __future__ import annotations

from typing import Literal, Union

from pydantic import BaseModel, ConfigDict, Field


class ExecutionPlanStep(BaseModel):
    """ExecutionPlan 内的单个步骤。"""

    model_config = ConfigDict(extra="forbid")

    step: int = Field(..., ge=1)
    action: Literal["fetch_data", "compute", "summarize"] = Field(
        ...,
        description="动作类型",
    )
    description: str = Field(..., min_length=1, description="该步骤在做什么")


class MathTaskPlan(BaseModel):
    """intent=math_expression 时的 plan 载荷。"""

    model_config = ConfigDict(extra="forbid")

    intent: Literal["math_expression"]
    expression: str = Field(
        ...,
        min_length=1,
        description="待求值的数学表达式（如 1+1、2*(3+4)）",
    )


class ProductionTaskPlan(BaseModel):
    """intent=production_analysis 时的 plan 载荷。"""

    model_config = ConfigDict(extra="forbid")

    intent: Literal["production_analysis"]
    analysis_goal: str = Field(
        ...,
        min_length=1,
        description="用户想分析什么，如 M001 产线今天的运行效率",
    )
    steps: list[ExecutionPlanStep] = Field(
        ...,
        min_length=1,
        description="LLM 规划的解决步骤",
    )


class DefectDetectionTaskPlan(BaseModel):
    """intent=defect_detection 时的 plan 载荷。"""

    model_config = ConfigDict(extra="forbid")

    intent: Literal["defect_detection"]
    analysis_goal: str = Field(
        ...,
        min_length=1,
        description="用户想分析的缺陷检测问题，如上一批瓶盖 NG 情况",
    )
    steps: list[ExecutionPlanStep] = Field(
        ...,
        min_length=1,
        description="LLM 规划的解决步骤",
    )


class GeneralChatTaskPlan(BaseModel):
    """intent=general_chat 时的 plan 载荷。"""

    model_config = ConfigDict(extra="forbid")

    intent: Literal["general_chat"]
    message: str = Field(..., min_length=1, description="原始用户消息")


TaskPlan = Union[
    MathTaskPlan,
    ProductionTaskPlan,
    DefectDetectionTaskPlan,
    GeneralChatTaskPlan,
]
