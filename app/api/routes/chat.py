"""Chat 路由。"""

from __future__ import annotations

import logging
import os

from fastapi import APIRouter
from fastapi.responses import JSONResponse
from starlette.concurrency import run_in_threadpool

from app.agent.runner import run_agent_turn
from app.schemas.api_error import ErrorResponse
from app.schemas.chat import ChatResponse
from app.schemas.chat_request import ChatRequest
from app.skills.registry import load_skill_registry

logger = logging.getLogger(__name__)

router = APIRouter(prefix="", tags=["chat"])


@router.post("/chat", response_model=ChatResponse)
async def chat(payload: ChatRequest) -> ChatResponse | JSONResponse:
    """执行一轮 Agent 对话并返回固定 ChatResponse。

    使用线程池执行同步图；线程内异常无法被 ASGI 层统一捕获，故在此显式转为 500 JSON。
    """
    try:
        return await run_in_threadpool(
            lambda: run_agent_turn(
                payload.message,
                request_id=payload.request_id,
                session_id=payload.session_id,
                context=payload.context,
            ),
        )
    except Exception as exc:  # noqa: BLE001
        # 默认不打 exception 栈，避免测试/日志刷屏；排查问题时设 INDUSTRIAL_AGENT_DEBUG_ERRORS=1
        if os.getenv("INDUSTRIAL_AGENT_DEBUG_ERRORS", "").strip().lower() in {"1", "true", "yes"}:
            logger.exception("chat 执行失败")
        else:
            logger.warning("chat 执行失败: %s", exc)
        body = ErrorResponse(
            error="internal_error",
            message="服务内部错误，请稍后重试。",
            request_id=payload.request_id,
        ).model_dump(mode="json")
        if os.getenv("INDUSTRIAL_AGENT_DEBUG_ERRORS", "").strip().lower() in {"1", "true", "yes"}:
            body["detail"] = str(exc)
        return JSONResponse(status_code=500, content=body)


@router.get("/healthz")
def healthz() -> dict[str, str]:
    """健康检查。"""
    return {"status": "ok"}


@router.get("/skills")
def list_skills() -> dict:
    """返回 ``config/skills.yaml`` 注册表内容（治理/文档）。"""
    return load_skill_registry()

