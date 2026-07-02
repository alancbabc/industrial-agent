"""LangGraph 状态：与 ``ChatResponse`` 字段对齐。"""

from __future__ import annotations

import operator
from typing import Annotated, Any, TypedDict


class AgentState(TypedDict):
    """单次对话在图内的累积状态。"""

    request_id: str
    user_message: str
    session_id: str
    session_context: dict[str, str]

    # planner 产出
    intent: str | None
    task_plan: dict[str, Any] | None
    data_request: dict[str, Any] | None

    # data_fetch 产出
    backend_data: dict[str, Any] | None
    production_analysis_payload: dict[str, Any] | None
    defect_detection_payload: dict[str, Any] | None

    # math 路径
    computed_value: float | int | None

    # 通用累积
    tool_trace: Annotated[list[dict[str, Any]], operator.add]
    execution_steps: Annotated[list[dict[str, Any]], operator.add]
    result: dict[str, Any] | None
    answer: str
    error: str | None
