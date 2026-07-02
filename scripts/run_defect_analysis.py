#!/usr/bin/env python3
"""时间窗口全量缺陷分析：DB 取数 → 四维度统计 → 可选通义 LLM 故障排查。"""

from __future__ import annotations

import argparse
import json
import sys
from datetime import datetime, timedelta, timezone
from pathlib import Path
from uuid import uuid4

_REPO_ROOT = Path(__file__).resolve().parents[1]
if str(_REPO_ROOT) not in sys.path:
    sys.path.insert(0, str(_REPO_ROOT))

from app.adapters.backend import fetch_defect_backend_data  # noqa: E402
from app.core.config import get_settings  # noqa: E402
from app.operators.defect import build_defect_payload  # noqa: E402
from app.prompts.defect_analysis_context import build_fault_analysis_prompt  # noqa: E402
from app.schemas.data_request import DataRequest  # noqa: E402

TZ_CN = timezone(timedelta(hours=8))

_DEFECT_ANSWER_SYSTEM = """\
你是五粮液瓶盖缺陷检测场景的故障排查分析专家。你会收到项目背景与四维度统计数据。
基于给定数据做故障排查与原因分析，输出中文自然语言（不要 JSON）。
必须包含：现象摘要、异常定位、原因假设（质量/设备/算法，须有证据）、排查建议、待确认信息。
禁止改写任何给定数值；无证据不下结论。"""


def _parse_time(raw: str) -> datetime:
    raw = raw.strip()
    for fmt in (
        "%Y-%m-%d %H:%M:%S",
        "%Y-%m-%dT%H:%M:%S",
        "%Y-%m-%d %H:%M",
    ):
        try:
            return datetime.strptime(raw, fmt).replace(tzinfo=TZ_CN)
        except ValueError:
            continue
    try:
        dt = datetime.fromisoformat(raw)
        if dt.tzinfo is None:
            dt = dt.replace(tzinfo=TZ_CN)
        return dt
    except ValueError as exc:
        msg = f"无法解析时间: {raw!r}"
        raise ValueError(msg) from exc


def main() -> int:
    parser = argparse.ArgumentParser(description="时间窗口缺陷全量分析")
    parser.add_argument("--time-start", required=True, help="窗口起始，如 2026-06-14 02:46:00")
    parser.add_argument("--time-end", required=True, help="窗口结束，如 2026-06-14 02:47:00")
    parser.add_argument(
        "--question",
        default="该时段检测异常与 NG 原因是什么？如何排查？",
        help="分析问题（送入 LLM）",
    )
    parser.add_argument("--invoke-llm", action="store_true", help="调用通义 API 生成故障分析")
    parser.add_argument("--json-out", type=Path, default=None, help="保存完整结果 JSON")
    args = parser.parse_args()

    time_start = _parse_time(args.time_start)
    time_end = _parse_time(args.time_end)
    settings = get_settings()

    req = DataRequest(
        request_id=str(uuid4()),
        intent="defect_detection",
        required_fields=[
            "time_range_start",
            "time_range_end",
            "total_caps",
            "ok_count",
            "ng_count",
            "defect_rate",
            "defect_by_type",
            "defect_by_camera",
            "ng_records",
            "detection_stats",
            "avg_yolo_infer_ms",
            "scan_count",
            "group_count",
        ],
        time_range_start=time_start,
        time_range_end=time_end,
    )

    bd = fetch_defect_backend_data(req, settings=settings)
    payload = build_defect_payload(
        analysis_goal=f"分析 {time_start.isoformat()} ~ {time_end.isoformat()} 时段缺陷与故障",
        steps=[
            {"step": 1, "action": "fetch_data", "description": "从 DB 按时间窗口读取并解析 log"},
            {"step": 2, "action": "compute", "description": "四维度统计与观察结论"},
            {"step": 3, "action": "summarize", "description": "LLM 故障排查（可选）"},
        ],
        backend_data=bd,
        user_message=args.question,
    )

    result: dict[str, object] = {
        "query": {
            "time_range_start": time_start.isoformat(),
            "time_range_end": time_end.isoformat(),
            "backend_mode": settings.backend_mode,
            "db_dsn": settings.db_dsn,
            "db_log_source_file": settings.db_log_source_file,
        },
        "observations": payload.get("observations"),
        "llm_stats_view": payload.get("llm_stats_view"),
        "metrics_summary": {
            k: v for k, v in (payload.get("metrics") or {}).items() if k != "detection_stats"
        },
    }

    stats = bd.detection_stats or {}
    overall = stats.get("overall") or {}
    print("=== 时间窗口统计摘要 ===")
    print(f"total_caps={overall.get('total_caps')} ng_count={overall.get('ng_count')} "
          f"ng_rate={overall.get('ng_rate')}")
    print(f"groups={len(stats.get('by_group') or {})} cameras={len(stats.get('by_camera') or {})} "
          f"scans={len(stats.get('by_scan') or {})}")
    print("\n=== 系统观察 ===")
    for line in payload.get("observations") or []:
        print(f"- {line}")

    llm_answer = ""
    if args.invoke_llm:
        from langchain_core.messages import HumanMessage, SystemMessage

        from app.llm.qwen import build_answer_llm, extract_text_from_llm_message

        human = payload.get("llm_context") or build_fault_analysis_prompt(payload, args.question)
        try:
            llm = build_answer_llm(settings=settings)
            ans = llm.invoke([
                SystemMessage(content=_DEFECT_ANSWER_SYSTEM),
                HumanMessage(content=human),
            ])
            llm_answer = extract_text_from_llm_message(ans)
        except Exception as exc:  # noqa: BLE001
            err = str(exc)
            if "Arrearage" in err or "overdue-payment" in err:
                print(
                    "\n通义 API 调用失败：账户欠费或未开通计费（Arrearage）。"
                    "请登录阿里云 DashScope 充值/开通后重试。",
                    file=sys.stderr,
                )
            else:
                print(f"\n通义 API 调用失败：{exc}", file=sys.stderr)
            return 1
        result["llm_answer"] = llm_answer
        print("\n=== LLM 故障排查 ===")
        print(llm_answer)
    else:
        print("\n（未加 --invoke-llm，跳过通义调用）")

    if args.json_out:
        args.json_out.parent.mkdir(parents=True, exist_ok=True)
        args.json_out.write_text(json.dumps(result, ensure_ascii=False, indent=2), encoding="utf-8")
        print(f"\n已写入 {args.json_out}")

    return 0


if __name__ == "__main__":
    raise SystemExit(main())
