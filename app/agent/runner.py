"""单次对话：运行图并输出固定 ``ChatResponse`` JSON。"""

from __future__ import annotations

import os
import time
from typing import Any
from uuid import uuid4

from app.core.debug_dump import dump_turn_artifacts
from app.core.session_store import (
    extract_updates_from_final_state,
    merge_context,
    persist_context,
)
from app.graph.builder import build_agent_graph
from app.graph.state import AgentState
from app.schemas.backend_data import BackendData
from app.schemas.chat import ChatResponse, ExecutionStep, ToolTraceEntry
from app.schemas.data_request import DataRequest
from app.schemas.result import Result
from app.schemas.session_context import SessionContext
from app.schemas.task_plan import (
    DefectDetectionTaskPlan,
    GeneralChatTaskPlan,
    MathTaskPlan,
    ProductionTaskPlan,
)


def _coerce_task_plan(raw: dict[str, Any] | None):
    if not raw:
        return None
    intent = raw.get("intent")
    if intent == "math_expression":
        return MathTaskPlan.model_validate(raw)
    if intent == "production_analysis":
        return ProductionTaskPlan.model_validate(raw)
    if intent == "defect_detection":
        return DefectDetectionTaskPlan.model_validate(raw)
    if intent == "general_chat":
        return GeneralChatTaskPlan.model_validate(raw)
    return None


def _coerce_result(raw: dict[str, Any] | None) -> Result | None:
    if not raw:
        return None
    return Result.model_validate(raw)


def _resolve_session_context(merged: dict[str, str], updates: dict[str, str]) -> SessionContext:
    post = {**merged, **updates}
    return SessionContext(
        batch_id=post.get("batch_id"),
        line_id=post.get("line_id"),
        machine_id=post.get("machine_id"),
        device_id=post.get("device_id"),
    )


def run_agent_turn(
    user_message: str,
    *,
    request_id: str | None = None,
    session_id: str | None = None,
    context: SessionContext | None = None,
) -> ChatResponse:
    """执行一轮对话并返回固定 ``ChatResponse`` JSON。

    Phase 1：``session_id`` + ``context`` 与会话存储合并，供多轮沿用 batch/line/machine。
    """
    rid = request_id or str(uuid4())
    sid = (session_id or os.getenv("INDUSTRIAL_AGENT_SESSION_ID", "").strip() or "default")
    merged = merge_context(sid, context)

    graph = build_agent_graph()
    initial: AgentState = {
        "request_id": rid,
        "user_message": user_message.strip(),
        "session_id": sid,
        "session_context": merged,
        "intent": None,
        "task_plan": None,
        "data_request": None,
        "backend_data": None,
        "production_analysis_payload": None,
        "defect_detection_payload": None,
        "computed_value": None,
        "tool_trace": [],
        "execution_steps": [],
        "result": None,
        "answer": "",
        "error": None,
    }
    t0 = time.perf_counter()
    final = graph.invoke(initial)
    elapsed_ms = round((time.perf_counter() - t0) * 1000, 2)

    updates = extract_updates_from_final_state(final)
    persist_context(sid, {**merged, **updates})

    steps_raw = final.get("execution_steps") or []
    trace_raw = final.get("tool_trace") or []
    dreq_raw = final.get("data_request")
    bd_raw = final.get("backend_data")

    resolved = _resolve_session_context(merged, updates)

    response = ChatResponse(
        request_id=str(final.get("request_id", rid)),
        session_id=sid,
        resolved_session=resolved,
        execution_steps=[ExecutionStep.model_validate(x) for x in steps_raw],
        task_plan=_coerce_task_plan(final.get("task_plan")),
        data_request=DataRequest.model_validate(dreq_raw) if dreq_raw else None,
        backend_data=BackendData.model_validate(bd_raw) if bd_raw else None,
        tool_trace=[ToolTraceEntry.model_validate(x) for x in trace_raw],
        result=_coerce_result(final.get("result")),
        answer=str(final.get("answer", "")),
        error=final.get("error"),
    )
    intent = final.get("intent")
    if intent is None and final.get("task_plan"):
        intent = (final.get("task_plan") or {}).get("intent")
    summary = {
        "request_id": str(final.get("request_id", rid)),
        "session_id": sid,
        "elapsed_ms": elapsed_ms,
        "intent": intent,
        "response_ok": response.error is None,
        "graph_error": final.get("error"),
    }
    dump_turn_artifacts(rid, final, response, summary=summary)
    return response
