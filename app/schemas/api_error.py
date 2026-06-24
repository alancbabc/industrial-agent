"""HTTP API 统一错误体（不暴露 traceback）。"""

from __future__ import annotations

from pydantic import BaseModel, ConfigDict, Field


class ErrorResponse(BaseModel):
    model_config = ConfigDict(extra="forbid")

    error: str = Field(..., description="错误类型或代码")
    message: str = Field(..., description="面向调用方的说明")
    request_id: str | None = Field(default=None, description="若请求中携带则回显")
