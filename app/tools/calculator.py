"""计算器工具：对表达式调用 ``safe_eval_math``。"""

from __future__ import annotations

from typing import Any

from app.tools.math_safe import safe_eval_math


def invoke_calculator_tool(expression: str) -> dict[str, Any]:
    """底层工具返回可序列化结果，供 ``tool_trace`` 使用。"""
    value = safe_eval_math(expression)
    return {
        "tool": "safe_calculator",
        "expression": expression,
        "value": value,
    }
