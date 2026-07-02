"""Phase 1：会话级显式上下文（批次 / 产线 / 设备等）。"""

from __future__ import annotations

from pydantic import BaseModel, ConfigDict, Field


class SessionContext(BaseModel):
    """单轮请求可携带的上下文；与 SessionStore 中的记忆合并。"""

    model_config = ConfigDict(extra="forbid")

    batch_id: str | None = Field(default=None, description="当前批次 ID")
    line_id: str | None = Field(default=None, description="产线 ID")
    machine_id: str | None = Field(default=None, description="设备/机台 ID")
    device_id: str | None = Field(default=None, description="检测设备 ID")

    def non_empty_items(self) -> dict[str, str]:
        """仅返回非空字段，供注入 Planner。"""
        out: dict[str, str] = {}
        for k in ("batch_id", "line_id", "machine_id", "device_id"):
            v = getattr(self, k)
            if v is not None and str(v).strip():
                out[k] = str(v).strip()
        return out
