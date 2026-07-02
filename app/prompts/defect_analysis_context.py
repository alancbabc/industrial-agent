"""缺陷检测 LLM 上下文：背景知识 + 四维度统计视图 + 故障排查 prompt。"""

from __future__ import annotations

import json
from pathlib import Path
from typing import Any

_REPO_ROOT = Path(__file__).resolve().parents[2]

_DEFECT_CODE_HINT = """\
缺陷结果码（设备 log 原生）：
- OK：合格
- HD：划痕类缺陷（Hua Hen / 划痕）
- ZW：脏污类缺陷
- QL：缺料/缺盖类缺陷
"""

_LAYOUT_HINT = """\
设备布局：4 台相机自上而下俯视；1 分析组 = 连续 3 次 trigger × 4 相机 = 12 瓶盖。
scan_pass / row：第几次扫描（1–3），与排号一一对应。
group_id / batch_id：分析派生 ID（如 G3334 / B3334），设备本身无批次编号。
"""


def load_project_background(*, max_chars: int = 6000) -> str:
    """加载项目背景与字段说明（裁剪后供 LLM 使用）。"""
    parts: list[str] = [
        "## 业务场景\n",
        "五粮液瓶盖产线单台检测设备：基于检测 log 做查询、统计与故障分析；"
        "Agent 不替代 YOLO 模型，只解读已计算的统计结果。\n",
        _LAYOUT_HINT,
        _DEFECT_CODE_HINT,
    ]
    bg_path = _REPO_ROOT / "docs" / "BACKGROUND.md"
    if bg_path.is_file():
        text = bg_path.read_text(encoding="utf-8")
        for section in ("## 2. 检测设备与成像", "## 3. 检测流程", "## 7. 术语表"):
            if section in text:
                start = text.index(section)
                end = text.find("\n## ", start + 1)
                chunk = text[start:end] if end > 0 else text[start:]
                parts.append(chunk.strip())
                parts.append("")
    field_map = _REPO_ROOT / "data_example" / "LOG_FIELD_MAP.md"
    if field_map.is_file():
        parts.append("## Log 字段与统计粒度\n")
        parts.append(field_map.read_text(encoding="utf-8")[:2000])
    combined = "\n".join(parts).strip()
    if len(combined) > max_chars:
        return combined[: max_chars - 20] + "\n\n...(背景已截断)"
    return combined


def build_llm_stats_view(
    detection_stats: dict[str, Any] | None,
    *,
    max_ok_cap_samples: int = 0,
) -> dict[str, Any]:
    """生成 LLM 友好统计视图：NG cap 全明细，OK cap 仅汇总。"""
    if not detection_stats:
        return {}

    caps = list(detection_stats.get("caps") or [])
    ng_caps = [c for c in caps if c.get("result") == "NG"]
    ok_caps = [c for c in caps if c.get("result") != "NG"]

    ok_summary = {
        "ok_count": len(ok_caps),
        "note": "OK 瓶盖明细已省略，见 by_group / by_camera 汇总。",
    }
    if max_ok_cap_samples > 0 and ok_caps:
        ok_summary["samples"] = ok_caps[:max_ok_cap_samples]

    view: dict[str, Any] = {
        "overall": detection_stats.get("overall"),
        "by_group": detection_stats.get("by_group"),
        "by_camera": detection_stats.get("by_camera"),
        "by_scan": detection_stats.get("by_scan"),
        "ng_caps": ng_caps,
        "ok_caps_summary": ok_summary,
    }
    if len(ng_caps) < len(caps):
        view["caps_truncation_note"] = (
            f"共 {len(caps)} 条 cap；LLM 视图含 {len(ng_caps)} 条 NG 全明细，"
            f"OK {len(ok_caps)} 条已汇总。"
        )
    return view


def build_fault_analysis_prompt(
    payload: dict[str, Any],
    user_message: str,
    *,
    max_ok_cap_samples: int = 0,
) -> str:
    """拼装缺陷故障排查 HumanMessage 正文。"""
    background = load_project_background()
    metrics = payload.get("metrics") or {}
    stats_view = build_llm_stats_view(
        metrics.get("detection_stats") or payload.get("detection_stats"),
        max_ok_cap_samples=max_ok_cap_samples,
    )
    steps_text = json.dumps(payload.get("steps", []), ensure_ascii=False, indent=2)
    observations = payload.get("observations") or []
    obs_text = "\n".join(f"- {x}" for x in observations) if observations else "- 无明显结论"
    stats_text = json.dumps(stats_view, ensure_ascii=False, indent=2)

    return (
        f"用户原话：{user_message}\n\n"
        f"分析目标：{payload.get('analysis_goal', '')}\n\n"
        f"## 项目背景与领域知识\n{background}\n\n"
        f"## 执行计划\n{steps_text}\n\n"
        f"## 四维度统计数据（不得改写其中数值）\n{stats_text}\n\n"
        f"## 系统预计算观察结论\n{obs_text}\n\n"
        f"## 扁平指标摘要\n{json.dumps({k: v for k, v in metrics.items() if k != 'detection_stats'}, ensure_ascii=False, indent=2)}\n\n"
        "请按系统要求的结构输出故障排查与原因分析。"
    )
