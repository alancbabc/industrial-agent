---
name: math-expression
description: >-
  对纯算术表达式做安全求值（仅数字与 + - * / ** % // 与括号），委托底层 AST
  计算器。在工业 Agent demo 中对应 intent=math_expression 与 Skill 名
  math_expression。当用户输入算术、Planner 产出表达式、或需复核计算结果时使用。
---

# math_expression（算术 Skill）

## 能力边界

- **做**：对单行算术表达式求值，返回数值与可追溯的中间结构。
- **不做**：单位换算、符号代数、统计、工业 KPI 口径解释、任意 Python `eval`。

## 与代码的对应关系

| 概念 | 位置 |
|------|------|
| Skill 入口 | `app/skills/math_expression.py` → `run_math_expression_skill(expression)` |
| 底层 Tool | `app/tools/calculator.py` → `invoke_calculator_tool(expression)` |
| 安全求值 | `app/tools/math_safe.py` → `safe_eval_math(expression)` |
| 图内调用 | `app/graph/nodes.py` → `node_execute_math` |

## 输入 / 输出约定

**输入**

- `expression`：`str`，待求值表达式；字符集与语法以 `safe_eval_math` 为准（`ast.parse(..., mode="eval")` 可解析的纯算术子集）。

**输出**（可 JSON 序列化的 `dict`）

- `skill`：固定 `"math_expression"`
- `expression`：入参回显
- `delegates_to`：固定 `"safe_calculator"`
- `tool_result`：`invoke_calculator_tool` 的返回值，至少含 `tool`、`expression`、`value`

## 编排说明

1. Orchestrator 校验 `TaskPlan.expression` 非空。
2. 调用 `run_math_expression_skill(expression)`。
3. 将 `tool_result["value"]` 写入图状态 `computed_value`，完整 skill 输出写入 `tool_trace`。

## 错误与降级

- 表达式非法、空串、或包含不允许的 AST 节点时，`safe_eval_math` 抛 `ValueError`；图节点应捕获并写入 `error` 与 `tool_trace.ok=false`。
- 不要求 LLM 直接改写字典中的数值；最终 `answer` 应对齐结构化 `result`。

## 示例

**输入**：`"2*(3+4)"`  
**期望 `tool_result`**：含 `"value": 14`（类型为 `int` 或 `float`，由求值结果决定）。

**输入**：`"1+1"`  
**期望 `tool_result`**：含 `"value": 2`。
