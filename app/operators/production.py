"""production_analysis 路径的确定性计算算子。"""

from __future__ import annotations

from datetime import datetime, timezone
from typing import Any

from app.schemas.backend_data import BackendData


def build_production_metrics(
    backend_data: BackendData,
    *,
    now: datetime | None = None,
) -> dict[str, float]:
    """基于后端结构化数据生成可复现指标。"""
    metrics: dict[str, float] = {}
    current = now or datetime.now(timezone.utc)

    if backend_data.machine_start_time is not None:
        runtime_minutes = max(
            0.0,
            (current - backend_data.machine_start_time).total_seconds() / 60.0,
        )
        metrics["runtime_minutes"] = round(runtime_minutes, 1)

    if backend_data.output_count is not None and backend_data.target_output not in (None, 0):
        output_rate = backend_data.output_count / backend_data.target_output
        metrics["output_rate"] = round(output_rate, 4)

    if (
        backend_data.downtime_minutes is not None
        and "runtime_minutes" in metrics
        and metrics["runtime_minutes"] > 0
    ):
        availability = 1.0 - (backend_data.downtime_minutes / metrics["runtime_minutes"])
        metrics["availability_rate"] = round(max(0.0, availability), 4)

    return metrics


def build_production_observations(
    backend_data: BackendData,
    metrics: dict[str, float],
) -> list[str]:
    """根据指标生成解释性观察结论。"""
    obs: list[str] = []
    if backend_data.machine_id:
        obs.append(f"当前对象为设备 {backend_data.machine_id}。")
    if "runtime_minutes" in metrics:
        obs.append(f"设备已运行约 {metrics['runtime_minutes']} 分钟。")
    if "output_rate" in metrics:
        obs.append(f"产出达成率为 {metrics['output_rate'] * 100:.2f}%。")
    if "availability_rate" in metrics:
        obs.append(f"可用率约 {metrics['availability_rate'] * 100:.2f}%。")
    return obs


def build_production_payload(
    *,
    analysis_goal: str,
    steps: list[dict[str, Any]],
    backend_data: BackendData,
    now: datetime | None = None,
) -> dict[str, Any]:
    """封装 production 路径供 answer 节点使用的上下文。"""
    metrics = build_production_metrics(backend_data, now=now)
    observations = build_production_observations(backend_data, metrics)
    return {
        "analysis_goal": analysis_goal,
        "steps": steps,
        "metrics": metrics,
        "observations": observations,
        "backend_summary": backend_data.to_prompt_text(),
    }

