"""math_expression Skill：将 TaskPlan 中的表达式交给底层计算器工具。

规范说明见项目内 Cursor Skill：``.cursor/skills/math-expression/SKILL.md``。
"""

from __future__ import annotations

from typing import Any

from app.tools.calculator import invoke_calculator_tool


def run_math_expression_skill(expression: str) -> dict[str, Any]:
    """
    Skill 层：编排并委托底层 ``invoke_calculator_tool``。

    返回可序列化 dict，供 ``tool_trace`` 与 ``Result.data`` 使用。
    """
    tool_result = invoke_calculator_tool(expression)
    return {
        "skill": "math_expression",
        "expression": expression,
        "delegates_to": "safe_calculator",
        "tool_result": tool_result,
    }
