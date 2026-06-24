"""HTTP chat 请求体。"""

from __future__ import annotations

from pydantic import BaseModel, ConfigDict, Field

from app.schemas.session_context import SessionContext


class ChatRequest(BaseModel):
    """`/chat` 接口请求。"""

    model_config = ConfigDict(extra="forbid")

    message: str = Field(..., min_length=1, description="用户输入消息")
    request_id: str | None = Field(default=None, description="可选：外部传入追踪 ID")
    session_id: str | None = Field(
        default=None,
        description="可选：会话 ID；不传则使用环境变量 INDUSTRIAL_AGENT_SESSION_ID 或 default",
    )
    context: SessionContext | None = Field(
        default=None,
        description="可选：本轮显式上下文（覆盖会话记忆中同名字段）",
    )

