"""通义千问：通过 DashScope 的 OpenAI 兼容接口使用 langchain-openai ChatOpenAI。"""

from __future__ import annotations

import os
from typing import Any

from langchain_openai import ChatOpenAI
from pydantic import SecretStr

from app.core.config import AppSettings, get_settings


def _resolve_api_key(settings: AppSettings) -> str:
    key = (settings.dashscope_api_key or os.environ.get("DASHSCOPE_API_KEY", "")).strip()
    if not key:
        msg = "缺少 DASHSCOPE_API_KEY，请在环境变量或 .env 中配置通义 API Key。"
        raise ValueError(msg)
    return key


def build_qwen_chat_model(
    *,
    temperature: float = 0.0,
    model: str | None = None,
    settings: AppSettings | None = None,
) -> ChatOpenAI:
    """
    构造指向通义千问的 ChatOpenAI 客户端。

    使用 DashScope OpenAI 兼容模式，需设置 ``DASHSCOPE_API_KEY``。
    可选：``DASHSCOPE_BASE_URL``、``QWEN_MODEL``（见 ``app.core.config``）。
    """
    s = settings or get_settings()
    key = _resolve_api_key(s)
    m = model if model is not None else s.qwen_model
    chat_model_cls: Any = ChatOpenAI
    return chat_model_cls(
        model=m,
        api_key=SecretStr(key),
        base_url=s.dashscope_base_url,
        temperature=temperature,
    )


def build_planner_llm(*, settings: AppSettings | None = None) -> ChatOpenAI:
    """Planner：低温度，稳定结构化输出。"""
    s = settings or get_settings()
    return build_qwen_chat_model(temperature=s.qwen_planner_temperature, settings=s)


def build_answer_llm(*, settings: AppSettings | None = None) -> ChatOpenAI:
    """Answer 润色：略高温度，仍避免胡编数值（由 prompt 约束）。"""
    s = settings or get_settings()
    return build_qwen_chat_model(temperature=s.qwen_answer_temperature, settings=s)


def build_general_chat_llm(*, settings: AppSettings | None = None) -> ChatOpenAI:
    """普通闲聊：较高温度，回复更自然。"""
    s = settings or get_settings()
    return build_qwen_chat_model(temperature=s.qwen_chat_temperature, settings=s)


def extract_text_from_llm_message(msg: Any) -> str:
    """
    从 ``ChatModel.invoke`` 返回的 ``AIMessage`` 等取纯文本。

    通义/部分兼容实现可能将 ``content`` 表现为 ``str`` 或分段 ``list``，
    直接 ``str(list)`` 会产生误导性内容；此处统一为文本。
    """
    if msg is None:
        return ""
    c = getattr(msg, "content", None)
    if c is None:
        return ""
    if isinstance(c, str):
        return c.strip()
    if isinstance(c, (list, tuple)):
        parts: list[str] = []
        for part in c:
            if isinstance(part, str):
                parts.append(part)
            elif isinstance(part, dict):
                t = part.get("text")
                if t is not None:
                    parts.append(str(t))
        return "".join(parts).strip()
    return str(c).strip()
