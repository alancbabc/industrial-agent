"""defect_detection 路径的确定性统计算子。"""

from __future__ import annotations

from typing import Any

from app.prompts.defect_analysis_context import build_fault_analysis_prompt, build_llm_stats_view
from app.schemas.backend_data import BackendData
from app.services.mock_defect_backend import aggregate_defect_records


def build_defect_metrics(backend_data: BackendData) -> dict[str, Any]:
    """基于后端数据生成可复现缺陷指标。"""
    metrics: dict[str, Any] = {}

    total = backend_data.total_caps
    ng = backend_data.ng_count
    ok = backend_data.ok_count

    if total is not None and ng is not None:
        metrics["ng_rate"] = backend_data.defect_rate if backend_data.defect_rate is not None else (
            round(ng / total, 4) if total else 0.0
        )
    if ok is not None and total is not None:
        metrics["ok_rate"] = round(ok / total, 4) if total else 0.0

    if backend_data.defect_by_type:
        by_type = backend_data.defect_by_type
        total_defects = sum(by_type.values())
        metrics["defect_by_type"] = by_type
        metrics["total_defect_events"] = total_defects
        if total_defects:
            top_type = max(by_type.items(), key=lambda x: x[1])
            metrics["top_defect_type"] = top_type[0]
            metrics["top_defect_type_count"] = top_type[1]
            metrics["top_defect_type_share"] = round(top_type[1] / total_defects, 4)

    if backend_data.defect_by_camera:
        by_cam = backend_data.defect_by_camera
        metrics["defect_by_camera"] = by_cam
        if by_cam:
            worst_cam = max(by_cam.items(), key=lambda x: x[1])
            metrics["worst_camera"] = worst_cam[0]
            metrics["worst_camera_ng_count"] = worst_cam[1]

    if backend_data.defect_by_row:
        by_row = backend_data.defect_by_row
        metrics["defect_by_row"] = by_row
        if by_row:
            worst_row = max(by_row.items(), key=lambda x: x[1])
            metrics["worst_row"] = worst_row[0]
            metrics["worst_row_ng_count"] = worst_row[1]

    if backend_data.defect_by_scan_pass:
        metrics["defect_by_scan_pass"] = backend_data.defect_by_scan_pass

    if backend_data.avg_latency_trigger_to_receive_ms is not None:
        metrics["avg_latency_trigger_to_receive_ms"] = backend_data.avg_latency_trigger_to_receive_ms
    if backend_data.avg_latency_receive_to_detect_ms is not None:
        metrics["avg_latency_receive_to_detect_ms"] = backend_data.avg_latency_receive_to_detect_ms
    if backend_data.avg_latency_todetect_to_result_ms is not None:
        metrics["avg_latency_todetect_to_result_ms"] = backend_data.avg_latency_todetect_to_result_ms
    if backend_data.avg_yolo_infer_ms is not None:
        metrics["avg_yolo_infer_ms"] = backend_data.avg_yolo_infer_ms
    if backend_data.scan_count is not None:
        metrics["scan_count"] = backend_data.scan_count
    if backend_data.group_count is not None:
        metrics["group_count"] = backend_data.group_count

    if backend_data.detection_stats:
        stats = backend_data.detection_stats
        metrics["detection_stats"] = stats
        overall = stats.get("overall") or {}
        if overall.get("total_caps") is not None and overall.get("ng_count") is not None:
            metrics.setdefault("ng_rate", overall.get("ng_rate"))
        if stats.get("by_group"):
            metrics["group_stats_count"] = len(stats["by_group"])
        if stats.get("by_camera"):
            metrics["camera_stats_count"] = len(stats["by_camera"])
        if stats.get("caps") is not None:
            metrics["cap_record_count"] = len(stats["caps"])

    return metrics


def build_defect_observations(
    backend_data: BackendData,
    metrics: dict[str, Any],
) -> list[str]:
    """根据指标生成解释性观察结论。"""
    obs: list[str] = []
    if backend_data.batch_id:
        obs.append(f"当前分析批次为 {backend_data.batch_id}。")
    if backend_data.group_id:
        obs.append(f"分析组 {backend_data.group_id}。")
    if backend_data.line_id:
        obs.append(f"产线 {backend_data.line_id}。")
    if backend_data.device_id:
        obs.append(f"检测设备 {backend_data.device_id}。")
    if backend_data.total_caps is not None and backend_data.ng_count is not None:
        rate_pct = (metrics.get("ng_rate") or 0) * 100
        obs.append(
            f"共检测 {backend_data.total_caps} 个瓶盖，NG {backend_data.ng_count} 个，"
            f"不良率 {rate_pct:.2f}%。",
        )
    if "top_defect_type" in metrics:
        share_pct = (metrics.get("top_defect_type_share") or 0) * 100
        obs.append(
            f"主要缺陷类型为 {metrics['top_defect_type']}，"
            f"占缺陷事件 {share_pct:.1f}%。",
        )
    if "worst_camera" in metrics:
        obs.append(
            f"NG 最多的相机为 {metrics['worst_camera']}，"
            f"共 {metrics['worst_camera_ng_count']} 个 NG。",
        )
    if "worst_row" in metrics:
        obs.append(
            f"NG 最多的排为 {metrics['worst_row']}，"
            f"共 {metrics['worst_row_ng_count']} 个 NG。",
        )
    if backend_data.avg_yolo_infer_ms is not None:
        obs.append(f"平均 YOLO 推理耗时 {backend_data.avg_yolo_infer_ms:.0f} ms。")
    if backend_data.avg_latency_todetect_to_result_ms is not None:
        obs.append(
            f"平均送检到结果耗时 {backend_data.avg_latency_todetect_to_result_ms:.0f} ms。",
        )
    if backend_data.detection_stats:
        stats = backend_data.detection_stats
        by_group = stats.get("by_group") or {}
        by_camera = stats.get("by_camera") or {}
        if by_group:
            worst_group = max(by_group.values(), key=lambda g: g.get("ng_rate", 0))
            if worst_group.get("ng_count", 0) > 0:
                obs.append(
                    f"NG 率最高的分析组为 {worst_group.get('group_id')}，"
                    f"NG {worst_group.get('ng_count')}/{worst_group.get('total_caps')} "
                    f"（{worst_group.get('ng_rate', 0) * 100:.2f}%）。",
                )
        if by_camera:
            worst_cam = max(by_camera.values(), key=lambda c: c.get("ng_rate", 0))
            if worst_cam.get("ng_count", 0) > 0:
                obs.append(
                    f"NG 率最高的相机为 {worst_cam.get('camera_uuid')}，"
                    f"NG {worst_cam.get('ng_count')}/{worst_cam.get('total_caps')} "
                    f"（{worst_cam.get('ng_rate', 0) * 100:.2f}%）。",
                )
        by_scan = stats.get("by_scan") or {}
        slow_scans = [
            s for s in by_scan.values()
            if s.get("yolo_infer_ms") is not None and int(s["yolo_infer_ms"]) > 600
        ]
        if slow_scans:
            worst = max(slow_scans, key=lambda s: int(s["yolo_infer_ms"]))
            obs.append(
                f"YOLO 推理偏慢的扫描 {worst.get('scan_id')}，"
                f"耗时 {worst.get('yolo_infer_ms')} ms。",
            )
        incomplete_plc = [
            g for g in by_group.values() if g.get("plc_group_complete") is False
        ]
        if incomplete_plc:
            obs.append(
                f"{len(incomplete_plc)} 个分析组未检测到 PLC 批次回写完成信号（plc_group_complete=false）。",
            )
    return obs


def build_defect_payload(
    *,
    analysis_goal: str,
    steps: list[dict[str, Any]],
    backend_data: BackendData,
    user_message: str = "",
) -> dict[str, Any]:
    """封装 defect 路径供 answer 节点使用的上下文。"""
    metrics = build_defect_metrics(backend_data)
    observations = build_defect_observations(backend_data, metrics)
    payload: dict[str, Any] = {
        "analysis_goal": analysis_goal,
        "steps": steps,
        "metrics": metrics,
        "observations": observations,
        "backend_summary": backend_data.to_prompt_text(),
        "detection_stats": backend_data.detection_stats,
    }
    payload["llm_stats_view"] = build_llm_stats_view(backend_data.detection_stats)
    payload["llm_context"] = build_fault_analysis_prompt(
        payload,
        user_message=user_message or analysis_goal,
    )
    return payload


def metrics_from_records(records: list[dict[str, Any]], meta: dict[str, Any] | None = None) -> dict[str, Any]:
    """从行级 log 聚合后再出 metrics（供 normalize 脚本复用）。"""
    aggregated = aggregate_defect_records(records, meta=meta)
    bd = BackendData.model_validate(aggregated)
    return build_defect_metrics(bd)
