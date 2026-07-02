# Raw Log → Cap / Scan / Group 字段对照

本文档描述 [`app_20260613_180017.log`](app_20260613_180017.log) 类设备 log 与解析产物字段的映射。实现见 [`app/services/log_event_parser.py`](../app/services/log_event_parser.py)、[`app/services/detection_log_parser.py`](../app/services/detection_log_parser.py)。

## 关联键

| 键 | log 表现 |
|----|---------|
| `trigger_id` | `物料 N` / `触发ID N` |
| `camera_uuid` | `相机 DA8352810` 等 |
| Join | `(trigger_id, camera_uuid)` |

## Log 类型 → 解析粒度

| log 标签 | 粒度 | 提取字段 | 统计用途 |
|---------|------|---------|---------|
| `BridgeDataChanged` / `onBridgeDataChanged` | scan | `scan_pass` (1/2/3) | 扫描序号 |
| `CameraData::setReceiveImage` | cap | `latency_trigger_to_receive_ms` | 取图耗时 |
| `CameraData::setGoToDetect` | cap | `latency_receive_to_detect_ms` | 预处理排队 |
| `CameraData::setBottleResult` | cap | `latency_todetect_to_result_ms` | 端到端耗时 |
| `YOLODetector::doWork@204` | scan | `yolo_image_count` | 扫描完整性 |
| `YOLODetector::doWork@231` | scan | `timestamp_start` | 推理开始 |
| `YOLODetector::doWork@278` | scan | `yolo_infer_ms`, `timestamp_end` | 模型推理耗时 |
| `YOLODetector::doWork@301` | cap | `result`, `is_ok`, `defects`, `timestamp` | 质量统计 |
| `WuLiangYeProcess::doWork@394` | group | `plc_group_complete` | 分析组边界校验 |

## CapDetection 字段

| 字段 | 来源 |
|------|------|
| `trigger_id`, `camera_uuid` | @301 / CameraData |
| `scan_pass`, `row` | Bridge 1/2/3 或 group 内序号 |
| `timestamp` | @301 行首时间 |
| `result`, `defects`, `is_ok` | @301 |
| `latency_*_ms` | 三段 CameraData |
| `scan_id` | `S{trigger_id}` |
| `group_id` | `G{group_start_trigger}`（分析组，非设备批次） |
| `batch_id` | 兼容字段，同 `B{n}` |

## ScanRecord / GroupRecord

见 [`detection_log_parser.py`](../app/services/detection_log_parser.py) 中 `build_detection_records` 返回值。
