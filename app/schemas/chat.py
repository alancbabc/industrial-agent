"""对客户端固定返回的 ChatResponse JSON 外壳。"""

from __future__ import annotations

from typing import Any, Literal

from pydantic import BaseModel, ConfigDict, Field

from app.schemas.backend_data import BackendData
from app.schemas.data_request import DataRequest
from app.schemas.result import Result
from app.schemas.session_context import SessionContext
from app.schemas.task_plan import (
    DefectDetectionTaskPlan,
    GeneralChatTaskPlan,
    MathTaskPlan,
    ProductionTaskPlan,
    TaskPlan,
)


class ExecutionStep(BaseModel):
    """流水线顺序说明（与 task_plan / tool_trace 互补：偏「给人看的步骤」）。"""

    model_config = ConfigDict(extra="forbid")

    step: int = Field(..., ge=1, description="从 1 开始的步骤序号")
    phase: Literal[
        "planner", "orchestrator", "skill", "tool",
        "data_fetch", "analyzer", "result", "answer", "fallback",
    ] = Field(
        ...,
        description="所处阶段，对应架构中的角色；fallback 表示工具/取数失败后由对话模型兜底",
    )
    description: str = Field(..., description="该步骤在做什么（自然语言）")


class ToolTraceEntry(BaseModel):
    """单次 Tool / Skill 调用的可追溯记录。"""

    model_config = ConfigDict(extra="forbid")

    name: str = Field(..., description="工具或 Skill 名称")
    arguments: dict[str, Any] = Field(default_factory=dict, description="调用参数")
    output: Any = Field(default=None, description="原始返回值（可被序列化为 JSON）")
    ok: bool = Field(default=True, description="是否执行成功")
    error: str | None = Field(default=None, description="失败时的简短说明")


class ChatResponse(BaseModel):
    """
    单次对话/请求的固定 JSON 形态：Planner → Orchestrator → Tool → Result → Answer。

    字段在成功与失败路径下均可组装；失败时 ``error`` 非空，其余可按实现置空或保留部分草稿。
    """

    model_config = ConfigDict(extra="forbid")

    request_id: str = Field(..., description="请求追踪 ID")
    session_id: str = Field(
        default="default",
        description="会话 ID（多轮上下文；与 SessionStore 对齐）",
    )
    resolved_session: SessionContext = Field(
        default_factory=SessionContext,
        description="本轮合并后的会话上下文（Planner/取数已使用）",
    )
    execution_steps: list[ExecutionStep] = Field(
        default_factory=list,
        description="按顺序说明 Planner→Orchestrator→Skill/Tool→Result→Answer 在做什么",
    )
    task_plan: (
        MathTaskPlan | ProductionTaskPlan | DefectDetectionTaskPlan | GeneralChatTaskPlan | None
    ) = Field(
        default=None, description="Planner 输出的 TaskPlan",
    )
    data_request: DataRequest | None = Field(
        default=None, description="发往后端的数据需求声明（production / defect 路径）",
    )
    backend_data: BackendData | None = Field(
        default=None, description="后端返回的原始数据（production / defect 路径）",
    )
    tool_trace: list[ToolTraceEntry] = Field(
        default_factory=list,
        description="按调用顺序记录的工具/Skill 轨迹",
    )
    result: Result | None = Field(default=None, description="结构化执行结果")
    answer: str = Field(default="", description="面向用户的自然语言答案")
    error: str | None = Field(default=None, description="顶层错误信息（如 Planner 失败）")
