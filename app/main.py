"""FastAPI 应用入口。"""

from __future__ import annotations

import json
import logging
import os
import traceback

from fastapi import FastAPI, Request
from fastapi.exceptions import RequestValidationError
from fastapi.responses import JSONResponse

from app.api.routes.chat import router as chat_router
from app.schemas.api_error import ErrorResponse

logger = logging.getLogger(__name__)


def create_app() -> FastAPI:
    """创建并配置 FastAPI 应用。"""
    app = FastAPI(
        title="industrial-agent",
        version="0.1.0",
        description="工业场景 Agent + Skills demo",
    )
    app.include_router(chat_router)

    @app.exception_handler(RequestValidationError)
    async def validation_handler(
        request: Request,
        exc: RequestValidationError,
    ) -> JSONResponse:
        body = await request.body()
        rid = None
        try:
            data = json.loads(body.decode() or "{}")
            rid = data.get("request_id")
        except (json.JSONDecodeError, TypeError, ValueError):
            pass
        payload = ErrorResponse(
            error="validation_error",
            message="请求体不符合约定格式，请检查 JSON 与字段类型。",
            request_id=str(rid) if rid else None,
        ).model_dump(mode="json")
        return JSONResponse(status_code=422, content=payload)

    @app.exception_handler(Exception)
    async def unhandled_handler(request: Request, exc: Exception) -> JSONResponse:
        logger.exception("未处理异常: %s", exc)
        tb = traceback.format_exc()
        logger.debug("traceback:\n%s", tb)
        payload = ErrorResponse(
            error="internal_error",
            message="服务内部错误，请稍后重试。",
            request_id=None,
        ).model_dump(mode="json")
        if os.getenv("INDUSTRIAL_AGENT_DEBUG_ERRORS", "").strip().lower() in {"1", "true", "yes"}:
            payload["detail"] = str(exc)
        return JSONResponse(status_code=500, content=payload)

    return app


app = create_app()
