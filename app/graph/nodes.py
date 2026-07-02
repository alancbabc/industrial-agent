"""图节点：双路径 — math_expression / production_analysis。"""

from __future__ import annotations

import json
import re
from datetime import datetime, timezone
from typing import Any, Literal

from langchain_core.messages import HumanMessage, SystemMessage
from pydantic import ValidationError

from app.graph.state import AgentState
from app.llm.qwen import (
    build_answer_llm,
    build_general_chat_llm,
    build_planner_llm,
    extract_text_from_llm_message,
)
from app.adapters.backend import fetch_backend_data
from app.operators.defect import build_defect_payload
from app.operators.production import build_production_payload
from app.schemas.backend_data import BackendData
from app.schemas.chat import ExecutionStep, ToolTraceEntry
from app.schemas.data_request import DataRequest
from app.schemas.planner_decision import PlannerDecision
from app.schemas.result import Result
from app.schemas.task_plan import (
    DefectDetectionTaskPlan,
    GeneralChatTaskPlan,
    MathTaskPlan,
    ProductionTaskPlan,
)
from app.skills.math_expression import run_math_expression_skill

# ── prompts ─────────────────────────────────────────────

_PLANNER_SYSTEM = """\
你是工业场景任务规划器。
请输出结构化对象（不要解释文字），并严格遵守以下约束：

1) intent 只允许：
- math_expression
- production_analysis
- defect_detection
- general_chat

2) 若 intent=math_expression：
- 必填 expression（仅算术表达式）
- 不要填写 production 或 defect 字段

3) 若 intent=production_analysis：
- 必填 analysis_goal、steps、required_fields
- steps.action 只允许 fetch_data / compute / summarize
- required_fields 只允许：
  machine_id, machine_start_time, output_count, downtime_minutes, target_output

4) 若 intent=defect_detection：
- 用于五粮液瓶盖缺陷检测分析（NG 率、缺陷类型、相机/排次分布、故障排查）
- 必填 analysis_goal、steps、required_fields
- steps.action 只允许 fetch_data / compute / summarize
- required_fields 只允许：
  batch_id, group_id, line_id, device_id, time_range_start, time_range_end,
  total_caps, ok_count, ng_count, defect_rate,
  defect_by_type, defect_by_camera, defect_by_row, defect_by_scan_pass, ng_records,
  avg_latency_trigger_to_receive_ms, avg_latency_receive_to_detect_ms,
  avg_latency_todetect_to_result_ms, avg_yolo_infer_ms, scan_count, group_count,
  detection_stats
- 用户提到时间段时，必须填写 time_range_start 与 time_range_end（ISO8601，如 2026-06-14T02:46:00+08:00）
- 故障/NG/原因分析类问题，required_fields 必须包含 detection_stats
- 可选过滤字段：group_id、batch_id、camera_uuid（与用户问题一致时填写）

5) 若 intent=general_chat：
- 用于普通聊天（问候、闲聊、开放问答、感谢、告别）
- 不要填写 math、production 或 defect 的业务字段
- 用户仅寒暄、无明确算式或业务分析需求时，优先选 general_chat
"""

_GENERAL_CHAT_SYSTEM = """\
你是用户在终端里聊天的工业场景助手。当前轮次是**日常对话或一般问答**（不是产线数据查询、也不是算术题）。

- 像真人聊天：自然、友好、口语化；可适当用「您好」「好的」等，但不要机械地列条款或「1.2.3.」式说明。
- 用户打招呼时，用一两句热情的话回应，并可顺带说你能帮忙做算术、分析生产相关问题等。
- 回答宜简短；用户展开话题时再详细说。
- 默认用中文；若用户全程英文，可用英文回复。"""

_PRODUCTION_ANSWER_SYSTEM = """\
你是工业场景答复生成器。你会收到：
1. 用户原话
2. 执行计划（步骤列表）
3. 已经由系统代码计算好的指标与观察结论

你的职责只包括：组织语言、解释结论、给出简洁建议。
你不能改写任何给定数值，也不要自行新增计算。
请输出中文自然语言，不要输出 JSON。"""

_DEFECT_ANSWER_SYSTEM = """\
你是五粮液瓶盖缺陷检测场景的故障排查分析专家。你会收到：
1. 用户原话与项目背景知识
2. 四维度统计数据（整体 / 组 / 相机 / 扫描 / NG 瓶盖明细）
3. 系统预计算的观察结论与扁平指标（数值已由代码确定）

你的职责是基于给定数据做故障排查与原因分析，输出中文自然语言（不要 JSON）。

输出必须包含以下结构（使用清晰小标题）：
1. **现象摘要** — 引用 overall 指标，不得改写 NG 数、不良率、计数
2. **异常定位** — 具体到 group_id、scan_pass/排、camera_uuid、NG cap（引用 ng_caps）
3. **原因假设** — 分三类列出，每条必须有数据证据：
   - 质量（来料/瓶盖物理缺陷）
   - 设备（相机取图延迟、PLC 闭环 plc_group_complete、工位）
   - 算法（YOLO 推理耗时 yolo_infer_ms、漏检/误检）
4. **排查建议** — 按优先级给出可执行步骤
5. **待确认信息** — 数据不足时明确说明，禁止无证据臆测

硬性约束：禁止改写任何给定数值；禁止自行重新统计；无证据不下结论。"""

# 通用聊天在 LLM 未配置/失败/空回复时，勿把用户原话拼成「收到：…」式复读
_GENERAL_CHAT_FALLBACK_NO_KEY = (
    "当前未配置通义 API 或 DASHSCOPE_API_KEY 无效，无法连接对话服务。"
    "请在 .env 或环境变量中正确设置后重试。"
)
_GENERAL_CHAT_FALLBACK_UNAVAILABLE = "对话服务暂不可用，请稍后再试。"
_GENERAL_CHAT_FALLBACK_EMPTY = "未收到有效回复，请换种说法或稍后再试。"


# ── helpers ─────────────────────────────────────────────

def _step(state: AgentState, phase: str, desc: str) -> dict[str, Any]:
    n = len(state.get("execution_steps", [])) + 1
    return ExecutionStep(step=n, phase=phase, description=desc).model_dump()  # type: ignore[arg-type]


def _invoke_general_chat_reply(user: str) -> str:
    """与 ``node_general_chat`` 相同：仅通用聊天 LLM + 日常对话 system。"""
    u = (user or "").strip()
    if not u:
        return "你好，我在。你可以随便聊聊，或说算术、生产分析相关的问题。"
    try:
        llm = build_general_chat_llm()
        ans = llm.invoke([
            SystemMessage(content=_GENERAL_CHAT_SYSTEM),
            HumanMessage(content=u),
        ])
        text = extract_text_from_llm_message(ans)
        if text:
            return text
        return _GENERAL_CHAT_FALLBACK_EMPTY
    except ValueError as e:
        err = str(e)
        if "DASHSCOPE" in err or "API Key" in err:
            return _GENERAL_CHAT_FALLBACK_NO_KEY
        return _GENERAL_CHAT_FALLBACK_UNAVAILABLE
    except Exception:  # noqa: BLE001
        return _GENERAL_CHAT_FALLBACK_UNAVAILABLE


def _recover_with_general_chat_only(
    state: AgentState,
    *,
    step_reason: str,
) -> dict[str, Any]:
    """任意出错/工具或取数失败时：不暴露技术错误，统一由通用聊天 LLM 像日常对话一样回复。"""
    user = (state.get("user_message") or "").strip()
    n = len(state.get("execution_steps", [])) + 1
    text = _invoke_general_chat_reply(user)
    return {
        "answer": text,
        "error": None,
        "result": None,
        "execution_steps": [
            ExecutionStep(
                step=n,
                phase="answer",
                description=step_reason,
            ).model_dump(),
        ],
    }


def _fallback_expression(text: str) -> str | None:
    s = text.strip()
    if not s:
        return None
    if re.fullmatch(r"[\d+\-*/().\s]+", s):
        return s
    m = re.search(r"[\d+\-*/().\s]{2,}", s)
    return m.group(0).strip() if m else None


def _is_conversational_turn(text: str) -> bool:
    """明显日常寒暄/闲聊：跳过 Planner LLM，直接走 general_chat（仍由对话 LLM 回复）。"""
    s = text.strip()
    if not s:
        return False
    # 含产线/设备/缺陷分析意图 → 交给 Planner
    if re.search(
        r"M\s*\d+|机台|产线|效率如何|产量|产出|稼动|OEE|良品|停机|downtime|"
        r"缺陷|瓶盖|NG|漏检|误检|相机|Camera|scratch|dent|stain|不良",
        s,
        re.I,
    ):
        return False
    # 含算术式片段 → 交给 Planner / math
    if re.search(r"\d\s*[\+\-\*\/%÷×]\s*\d|[\(\（]\s*\d", s):
        return False
    if re.fullmatch(r"[\d+\-*/().\s]+", s):
        return False
    # 常见寒暄起首
    if re.match(
        r"^(?:你好|您好|哈喽|嗨|在吗|在么|早上好|下午好|晚上好|早安|晚安|谢谢|感谢|"
        r"多谢|辛苦了|打扰|再见|拜拜|回见|嗯嗯?|好的|好吧|哈哈|呵呵|嘿嘿|"
        r"hi|hello|hey|thanks|thank\s*you|bye|morning|afternoon|evening)\b",
        s,
        re.I,
    ):
        return True
    if re.match(r"^(?:谢谢|多谢|感谢|辛苦了|打扰)", s):
        return True
    # 「你好，……」类短句且无上面排除模式
    if re.match(r"^(?:你好|您好)[，,]?\s*", s) and len(s) <= 80:
        return True
    return False


def _planner_user_payload(state: AgentState) -> str:
    """将会话上下文拼到 Planner 输入前，便于多轮沿用 batch/line/machine。"""
    msg = state["user_message"]
    ctx = state.get("session_context") or {}
    if not ctx:
        return msg
    lines = [f"- {k}: {v}" for k, v in sorted(ctx.items())]
    return (
        "【会话上下文】（若用户未否认，分析时请优先使用下列实体）\n"
        + "\n".join(lines)
        + "\n\n【用户本轮输入】\n"
        + msg
    )


def _parse_planner_output(raw_text: str) -> PlannerDecision:
    """兼容 markdown code fence 的 JSON 解析。"""
    cleaned = raw_text.strip()
    if cleaned.startswith("```"):
        cleaned = re.sub(r"^```(?:json)?\s*", "", cleaned)
        cleaned = re.sub(r"\s*```$", "", cleaned)
    data = json.loads(cleaned)
    return PlannerDecision.model_validate(data)


# ── node: planner ───────────────────────────────────────

def node_planner(state: AgentState) -> dict[str, Any]:
    """一次 LLM 调用：判 intent，产出 TaskPlan（math）或 production 计划与字段需求。"""
    msg = state["user_message"]
    planner_input = _planner_user_payload(state)

    if _is_conversational_turn(msg):
        plan = GeneralChatTaskPlan(intent="general_chat", message=msg)
        return {
            "intent": "general_chat",
            "task_plan": plan.model_dump(mode="json"),
            "data_request": None,
            "execution_steps": [
                _step(state, "planner", "Planner：识别为日常对话（规则快路径），跳过规划 LLM。"),
            ],
            "error": None,
        }

    try:
        llm = build_planner_llm()
        structured_llm = llm.with_structured_output(PlannerDecision)
        decision = structured_llm.invoke([
            SystemMessage(content=_PLANNER_SYSTEM),
            HumanMessage(content=planner_input),
        ])
    except Exception:  # noqa: BLE001
        # 结构化能力失败时，回退到普通输出 + 本地 schema 校验
        try:
            llm = build_planner_llm()
            resp = llm.invoke([
                SystemMessage(content=_PLANNER_SYSTEM),
                HumanMessage(content=planner_input),
            ])
            decision = _parse_planner_output(extract_text_from_llm_message(resp))
        except Exception as exc:  # noqa: BLE001
            # LLM 失败 → 尝试规则兜底到 math
            fb = _fallback_expression(msg)
            if fb is not None:
                plan = MathTaskPlan(intent="math_expression", expression=fb)
                return {
                    "intent": "math_expression",
                    "task_plan": plan.model_dump(mode="json"),
                    "data_request": None,
                    "execution_steps": [
                        _step(state, "planner", f"Planner：LLM 失败，已用规则提取算式。（{exc}）"),
                    ],
                    "error": None,
                }
            return {
                "intent": None,
                "task_plan": None,
                "data_request": None,
                "execution_steps": [
                    _step(state, "planner", f"Planner：解析失败。{exc}"),
                ],
                "error": f"Planner 失败且无法识别意图：{exc}",
            }

    if decision.intent == "math_expression":
        try:
            plan = MathTaskPlan(intent="math_expression", expression=decision.expression or "")
        except ValidationError:
            return {
                "intent": None,
                "task_plan": None,
                "data_request": None,
                "execution_steps": [
                    _step(state, "planner", "Planner：math_expression 的 expression 非法。"),
                ],
                "error": "Planner 产出的 expression 非法。",
            }
        return {
            "intent": "math_expression",
            "task_plan": plan.model_dump(mode="json"),
            "data_request": None,
            "execution_steps": [
                _step(state, "planner", "Planner：识别为 math_expression，生成 TaskPlan。"),
            ],
            "error": None,
        }

    if decision.intent == "general_chat":
        plan = GeneralChatTaskPlan(
            intent="general_chat",
            message=decision.message or msg,
        )
        return {
            "intent": "general_chat",
            "task_plan": plan.model_dump(mode="json"),
            "data_request": None,
            "execution_steps": [
                _step(state, "planner", "Planner：识别为 general_chat，走普通聊天分支。"),
            ],
            "error": None,
        }

    if decision.intent == "defect_detection":
        try:
            plan = DefectDetectionTaskPlan(
                intent="defect_detection",
                analysis_goal=decision.analysis_goal or "",
                steps=[
                    {"step": s.step, "action": s.action, "description": s.description}
                    for s in (decision.steps or [])
                ],
            )
            ctx = state.get("session_context") or {}
            dreq = DataRequest(
                request_id=state["request_id"],
                intent="defect_detection",
                required_fields=list(decision.required_fields or []),
                batch_id=decision.batch_id or ctx.get("batch_id"),
                group_id=decision.group_id or ctx.get("group_id"),
                line_id=ctx.get("line_id"),
                device_id=ctx.get("device_id"),
                camera_uuid=decision.camera_uuid,
                time_range_start=decision.time_range_start,
                time_range_end=decision.time_range_end,
            )
        except ValidationError as exc:
            return {
                "intent": None,
                "task_plan": None,
                "data_request": None,
                "execution_steps": [
                    _step(state, "planner", f"Planner：defect_detection 结构校验失败。{exc}"),
                ],
                "error": "Planner 产出的 defect_detection 结构不合法。",
            }
        return {
            "intent": "defect_detection",
            "task_plan": plan.model_dump(mode="json"),
            "data_request": dreq.model_dump(mode="json"),
            "execution_steps": [
                _step(
                    state,
                    "planner",
                    "Planner：识别为 defect_detection，生成 ExecutionPlan + DataRequest。",
                ),
            ],
            "error": None,
        }

    if decision.intent != "production_analysis":
        return {
            "intent": None,
            "task_plan": None,
            "data_request": None,
            "execution_steps": [
                _step(state, "planner", f"Planner：不支持的 intent={decision.intent}。"),
            ],
            "error": f"不支持的 intent：{decision.intent}",
        }

    try:
        plan = ProductionTaskPlan(
            intent="production_analysis",
            analysis_goal=decision.analysis_goal or "",
            steps=[
                {"step": s.step, "action": s.action, "description": s.description}
                for s in (decision.steps or [])
            ],
        )
        dreq = DataRequest(
            request_id=state["request_id"],
            intent="production_analysis",
            required_fields=list(decision.required_fields or []),
        )
    except ValidationError as exc:
        # LLM 失败 → 尝试规则兜底到 math
        return {
            "intent": None,
            "task_plan": None,
            "data_request": None,
            "execution_steps": [
                _step(state, "planner", f"Planner：production_analysis 结构校验失败。{exc}"),
            ],
            "error": "Planner 产出的 production_analysis 结构不合法。",
        }

    return {
        "intent": "production_analysis",
        "task_plan": plan.model_dump(mode="json"),
        "data_request": dreq.model_dump(mode="json"),
        "execution_steps": [
            _step(state, "planner",
                  "Planner：识别为 production_analysis，生成 ExecutionPlan + DataRequest。"),
        ],
        "error": None,
    }


# ── node: orchestrator ──────────────────────────────────

def node_orchestrator(state: AgentState) -> dict[str, Any]:
    """校验 plan 有效性。"""
    if state.get("error"):
        return {}
    tp = state.get("task_plan")
    if not tp:
        return {
            "execution_steps": [
                _step(state, "orchestrator", "Orchestrator：缺少有效 TaskPlan，跳过执行。"),
            ],
            "error": "无效或不支持的 TaskPlan。",
        }
    intent = tp.get("intent")
    if intent == "math_expression":
        expr = (tp.get("expression") or "").strip()
        if not expr:
            return {
                "execution_steps": [
                    _step(state, "orchestrator", "Orchestrator：expression 为空。"),
                ],
                "error": "TaskPlan.expression 为空。",
            }
        return {
            "execution_steps": [
                _step(state, "orchestrator",
                      "Orchestrator：校验 intent=math_expression，准备调用计算器。"),
            ],
        }
    if intent == "production_analysis":
        dreq_raw = state.get("data_request")
        if not dreq_raw:
            return {
                "execution_steps": [
                    _step(state, "orchestrator", "Orchestrator：缺少 DataRequest。"),
                ],
                "error": "缺少 DataRequest。",
            }
        ctx = state.get("session_context") or {}
        mid = ctx.get("machine_id")
        if isinstance(dreq_raw, dict) and mid and "machine_id" not in dreq_raw.get(
            "required_fields",
            [],
        ):
            patched = {
                **dreq_raw,
                "required_fields": ["machine_id", *dreq_raw["required_fields"]],
            }
            return {
                "data_request": patched,
                "execution_steps": [
                    _step(
                        state,
                        "orchestrator",
                        "Orchestrator：已将会话中的 machine_id 注入 required_fields（若 Planner 未请求）。",
                    ),
                ],
            }
        return {
            "execution_steps": [
                _step(state, "orchestrator",
                      "Orchestrator：校验 intent=production_analysis，准备获取后端数据。"),
            ],
        }
    if intent == "defect_detection":
        dreq_raw = state.get("data_request")
        if not dreq_raw:
            return {
                "execution_steps": [
                    _step(state, "orchestrator", "Orchestrator：缺少 DataRequest。"),
                ],
                "error": "缺少 DataRequest。",
            }
        ctx = state.get("session_context") or {}
        patched = dict(dreq_raw)
        for ctx_key, req_key in (
            ("batch_id", "batch_id"),
            ("line_id", "line_id"),
            ("device_id", "device_id"),
        ):
            val = ctx.get(ctx_key)
            if val and not patched.get(req_key):
                patched[req_key] = val
        fields = list(patched.get("required_fields") or [])
        for f in (
            "detection_stats",
            "total_caps",
            "ok_count",
            "ng_count",
            "defect_rate",
            "defect_by_type",
            "batch_id",
        ):
            if f not in fields:
                fields.append(f)
        patched["required_fields"] = fields
        if patched != dreq_raw:
            return {
                "data_request": patched,
                "execution_steps": [
                    _step(
                        state,
                        "orchestrator",
                        "Orchestrator：已注入会话上下文并补全 defect 常用字段。",
                    ),
                ],
            }
        return {
            "execution_steps": [
                _step(
                    state,
                    "orchestrator",
                    "Orchestrator：校验 intent=defect_detection，准备获取检测 log。",
                ),
            ],
        }
    if intent == "general_chat":
        return {
            "execution_steps": [
                _step(state, "orchestrator", "Orchestrator：识别普通聊天，准备直接生成回复。"),
            ],
        }
    return {
        "execution_steps": [
            _step(state, "orchestrator", f"Orchestrator：不支持的 intent={intent}。"),
        ],
        "error": f"不支持的 intent：{intent}",
    }


def node_general_chat(state: AgentState) -> dict[str, Any]:
    """普通聊天分支：无需 Skill/Tool，直接由 LLM 回答。"""
    if state.get("error"):
        return _recover_with_general_chat_only(
            state,
            step_reason="Answer：上游已标记异常，已改为仅通用聊天模型回复。",
        )
    tp = state.get("task_plan") or {}
    prompt = str(tp.get("message") or state.get("user_message") or "").strip()
    if not prompt:
        return {
            "answer": "你好，我在。你可以问我算术问题，或描述一个生产分析问题。",
            "execution_steps": [
                _step(state, "answer", "Answer：普通聊天分支返回默认问候。"),
            ],
        }
    text = _invoke_general_chat_reply(prompt)
    return {
        "answer": text,
        "execution_steps": [
            _step(state, "answer", "Answer：普通聊天分支完成回复。"),
        ],
    }


# ── node: math skill/tool ──────────────────────────────

def node_execute_math(state: AgentState) -> dict[str, Any]:
    """math_expression 路径：调 Skill + Tool。"""
    if state.get("error"):
        return {}
    tp = state.get("task_plan") or {}
    expr = str(tp.get("expression", "")).strip()
    base = len(state.get("execution_steps", []))

    try:
        skill_out = run_math_expression_skill(expr)
        tool_out = skill_out["tool_result"]
        value = tool_out["value"]
        return {
            "tool_trace": [
                ToolTraceEntry(name="math_expression_skill",
                               arguments={"expression": expr}, output=skill_out, ok=True).model_dump(mode="json"),
                ToolTraceEntry(name="invoke_calculator_tool",
                               arguments={"expression": expr}, output=tool_out, ok=True).model_dump(mode="json"),
            ],
            "execution_steps": [
                ExecutionStep(step=base + 1, phase="skill",
                              description="Skill「math_expression」：委托底层 safe_calculator。").model_dump(),
                ExecutionStep(step=base + 2, phase="tool",
                              description="Tool「invoke_calculator_tool」：安全算术求值。").model_dump(),
            ],
            "computed_value": value,
        }
    except Exception as exc:  # noqa: BLE001
        return {
            "tool_trace": [
                ToolTraceEntry(name="math_expression_skill",
                               arguments={"expression": expr}, output=None, ok=False,
                               error=str(exc)).model_dump(mode="json"),
            ],
            "execution_steps": [
                ExecutionStep(step=base + 1, phase="skill",
                              description=f"Skill/Tool 执行失败：{exc}").model_dump(),
            ],
            "error": str(exc),
        }


# ── node: data fetch ────────────────────────────────────

def node_data_fetch(state: AgentState) -> dict[str, Any]:
    """production / defect 路径：按 intent 调后端。"""
    if state.get("error"):
        return {}
    dreq_raw = state.get("data_request")
    if not dreq_raw:
        return {"error": "缺少 DataRequest，无法获取后端数据。"}

    dreq = DataRequest.model_validate(dreq_raw)
    tool_name = "fetch_backend_data"
    try:
        bd = fetch_backend_data(dreq)
        return {
            "backend_data": bd.model_dump(mode="json"),
            "tool_trace": [
                ToolTraceEntry(
                    name=tool_name,
                    arguments=dreq.model_dump(mode="json"),
                    output=bd.model_dump(mode="json"),
                    ok=True,
                ).model_dump(mode="json"),
            ],
            "execution_steps": [
                _step(state, "data_fetch",
                      f"DataFetch：向后端请求字段 {dreq.required_fields}，已获取数据。"),
            ],
        }
    except Exception as exc:  # noqa: BLE001
        return {
            "tool_trace": [
                ToolTraceEntry(name=tool_name,
                               arguments=dreq.model_dump(mode="json"),
                               output=None, ok=False, error=str(exc)).model_dump(mode="json"),
            ],
            "execution_steps": [
                _step(state, "data_fetch", f"DataFetch：后端调用失败。{exc}"),
            ],
            "error": f"后端数据获取失败：{exc}",
        }


# ── node: analyzer ──────────────────────────────────────

def node_compute_production(state: AgentState) -> dict[str, Any]:
    """production_analysis 路径：纯代码计算业务指标并产出 Result。"""
    if state.get("error"):
        return {}

    tp = state.get("task_plan") or {}
    bd_raw = state.get("backend_data") or {}
    bd = BackendData.model_validate(bd_raw)
    now = datetime.now(timezone.utc)
    payload = build_production_payload(
        analysis_goal=str(tp.get("analysis_goal", "")),
        steps=list(tp.get("steps", [])),
        backend_data=bd,
        now=now,
    )
    result = Result.build(
        generated_at=now,
        data_timestamp=now,
        **bd_raw,
        **payload["metrics"],
    )

    return {
        "result": result.model_dump(mode="json"),
        "production_analysis_payload": payload,
        "execution_steps": [
            _step(state, "analyzer",
                  "Analyzer：Operator 节点完成生产指标计算与观察结论生成。"),
        ],
    }


def node_answer_production(state: AgentState) -> dict[str, Any]:
    """production_analysis 路径：LLM 仅负责语言生成，不再承担计算。"""
    if state.get("error"):
        return _recover_with_general_chat_only(
            state,
            step_reason="Answer：产线取数/计算前置步骤未完成，已改为通用聊天回复。",
        )

    payload = state.get("production_analysis_payload") or {}
    steps_text = json.dumps(payload.get("steps", []), ensure_ascii=False, indent=2)
    metrics_text = json.dumps(payload.get("metrics", {}), ensure_ascii=False, indent=2)
    observations = payload.get("observations", [])
    obs_text = "\n".join(f"- {x}" for x in observations) if observations else "- 无明显结论"

    try:
        llm = build_answer_llm()
        ans = llm.invoke([
            SystemMessage(content=_PRODUCTION_ANSWER_SYSTEM),
            HumanMessage(content=(
                f"用户原话：{state['user_message']}\n\n"
                f"分析目标：{payload.get('analysis_goal', '')}\n\n"
                f"## 执行计划\n{steps_text}\n\n"
                f"## 已计算指标（不得改写）\n{metrics_text}\n\n"
                f"## 观察结论\n{obs_text}\n\n"
                f"## 数据摘要\n{payload.get('backend_summary', '(无数据)')}\n\n"
                "请据此生成最终答复。"
            )),
        ])
        answer = extract_text_from_llm_message(ans)
    except Exception:  # noqa: BLE001
        answer = _invoke_general_chat_reply(state.get("user_message", ""))

    return {
        "answer": answer,
        "execution_steps": [
            _step(state, "answer",
                  "Answer：第二次 LLM 仅做自然语言组织，不参与计算。"),
        ],
    }


def node_compute_defect(state: AgentState) -> dict[str, Any]:
    """defect_detection 路径：纯代码计算缺陷指标并产出 Result。"""
    if state.get("error"):
        return {}

    tp = state.get("task_plan") or {}
    bd_raw = state.get("backend_data") or {}
    bd = BackendData.model_validate(bd_raw)
    now = datetime.now(timezone.utc)
    payload = build_defect_payload(
        analysis_goal=str(tp.get("analysis_goal", "")),
        steps=list(tp.get("steps", [])),
        backend_data=bd,
        user_message=str(state.get("user_message", "")),
    )
    ts = bd.time_range_end or bd.time_range_start or now
    bd_extra = {k: v for k, v in bd_raw.items() if k not in ("ng_records",)}
    metrics = payload["metrics"]
    for key in metrics:
        bd_extra.pop(key, None)
    result = Result.build(
        generated_at=now,
        data_timestamp=ts,
        **bd_extra,
        **metrics,
    )

    return {
        "result": result.model_dump(mode="json"),
        "defect_detection_payload": payload,
        "execution_steps": [
            _step(state, "analyzer",
                  "Analyzer：Operator 节点完成缺陷指标计算与观察结论生成。"),
        ],
    }


def node_answer_defect(state: AgentState) -> dict[str, Any]:
    """defect_detection 路径：LLM 仅负责语言生成。"""
    if state.get("error"):
        return _recover_with_general_chat_only(
            state,
            step_reason="Answer：缺陷取数/计算前置步骤未完成，已改为通用聊天回复。",
        )

    payload = state.get("defect_detection_payload") or {}

    try:
        llm = build_answer_llm()
        human_content = payload.get("llm_context")
        if not human_content:
            from app.prompts.defect_analysis_context import build_fault_analysis_prompt

            human_content = build_fault_analysis_prompt(
                payload,
                str(state.get("user_message", "")),
            )
        ans = llm.invoke([
            SystemMessage(content=_DEFECT_ANSWER_SYSTEM),
            HumanMessage(content=human_content),
        ])
        answer = extract_text_from_llm_message(ans)
        if not answer:
            answer = _invoke_general_chat_reply(state.get("user_message", ""))
    except Exception:  # noqa: BLE001
        answer = _invoke_general_chat_reply(state.get("user_message", ""))

    return {
        "answer": answer,
        "execution_steps": [
            _step(state, "answer",
                  "Answer：缺陷分析第二次 LLM 仅做自然语言组织。"),
        ],
    }


# ── node: finalize (math path) ──────────────────────────

def node_finalize(state: AgentState) -> dict[str, Any]:
    """math 路径或错误路径的最终节点。"""
    n = len(state.get("execution_steps", [])) + 1
    out: dict[str, Any] = {}

    if state.get("error"):
        return _recover_with_general_chat_only(
            state,
            step_reason="Answer：算式/编排前置步骤未完成，已改为通用聊天回复。",
        )

    value = state.get("computed_value")
    tp = state.get("task_plan") or {}
    expr = str(tp.get("expression", ""))

    now = datetime.now(timezone.utc)
    result = Result.build(generated_at=now, data_timestamp=now, value=value, expression=expr)
    out["result"] = result.model_dump(mode="json")

    try:
        llm = build_answer_llm()
        ans = llm.invoke([
            HumanMessage(content=(
                f"用户原话：{state['user_message']}\n"
                f"已求值表达式：{expr}\n"
                f"数值结果：{value}\n"
                "请用一两句中文直接回答用户，不要重复 JSON。"
            )),
        ])
        answer_text = extract_text_from_llm_message(ans)
    except Exception:  # noqa: BLE001
        answer_text = f"计算结果：{value}"

    out["answer"] = answer_text
    out["execution_steps"] = [
        ExecutionStep(step=n, phase="result",
                      description="Result：写入计算值等业务字段。").model_dump(),
        ExecutionStep(step=n + 1, phase="answer",
                      description="Answer：生成面向用户的自然语言回答。").model_dump(),
    ]
    return out


# ── routing ─────────────────────────────────────────────

def route_after_planner(state: AgentState) -> Literal["orchestrator", "finalize"]:
    return "finalize" if state.get("error") else "orchestrator"


def route_after_orchestrator(
    state: AgentState,
) -> Literal["execute_math", "data_fetch", "general_chat", "finalize"]:
    if state.get("error"):
        return "finalize"
    intent = (state.get("task_plan") or {}).get("intent")
    if intent == "math_expression":
        return "execute_math"
    if intent in ("production_analysis", "defect_detection"):
        return "data_fetch"
    if intent == "general_chat":
        return "general_chat"
    return "finalize"


def route_after_data_fetch(
    state: AgentState,
) -> Literal["compute_production", "compute_defect", "finalize"]:
    if state.get("error"):
        return "finalize"
    intent = (state.get("task_plan") or {}).get("intent")
    if intent == "defect_detection":
        return "compute_defect"
    if intent == "production_analysis":
        return "compute_production"
    return "finalize"
