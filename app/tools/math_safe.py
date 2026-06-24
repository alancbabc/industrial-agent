"""受限算术表达式求值（仅数字与 + - * / ** 与括号）。"""

from __future__ import annotations

import ast
import operator
from typing import Any


_ALLOWED_BINOPS: dict[type[ast.operator], Any] = {
    ast.Add: operator.add,
    ast.Sub: operator.sub,
    ast.Mult: operator.mul,
    ast.Div: operator.truediv,
    ast.Pow: operator.pow,
    ast.Mod: operator.mod,
    ast.FloorDiv: operator.floordiv,
}

_ALLOWED_UNARY: dict[type[ast.unaryop], Any] = {
    ast.UAdd: operator.pos,
    ast.USub: operator.neg,
}


def _eval_node(node: ast.AST) -> float | int:
    if isinstance(node, ast.Constant):
        v = node.value
        if isinstance(v, bool):
            msg = "不允许布尔字面量"
            raise ValueError(msg)
        if isinstance(v, (int, float)):
            return v
        msg = f"不支持的常量类型: {type(v).__name__}"
        raise ValueError(msg)
    if isinstance(node, ast.BinOp):
        op = type(node.op)
        if op not in _ALLOWED_BINOPS:
            msg = f"不支持的二元运算符: {op.__name__}"
            raise ValueError(msg)
        left = _eval_node(node.left)
        right = _eval_node(node.right)
        return _ALLOWED_BINOPS[op](left, right)
    if isinstance(node, ast.UnaryOp):
        op = type(node.op)
        if op not in _ALLOWED_UNARY:
            msg = f"不支持的一元运算符: {op.__name__}"
            raise ValueError(msg)
        return _ALLOWED_UNARY[op](_eval_node(node.operand))
    if isinstance(node, ast.Expr):
        return _eval_node(node.value)
    msg = f"不支持的语法节点: {type(node).__name__}"
    raise ValueError(msg)


def safe_eval_math(expression: str) -> float | int:
    """
    对 ``expression`` 做安全求值。

    仅允许 ``ast.parse(..., mode='eval')`` 可解析的纯算术子集。
    """
    raw = expression.strip()
    if not raw:
        msg = "表达式为空"
        raise ValueError(msg)

    tree = ast.parse(raw, mode="eval")
    if not isinstance(tree, ast.Expression):
        msg = "表达式解析失败"
        raise ValueError(msg)
    out = _eval_node(tree.body)
    if isinstance(out, float) and out.is_integer():
        return int(out)
    return out
