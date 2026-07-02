# 五粮液瓶盖缺陷检测 — 示例数据说明

本目录存放检测 log 样例，供 mock 后端、SQLite 导入与解析对齐。

## 文件

| 文件 | 说明 |
|------|------|
| `mock_batch_001.json` | MVP mock：1 批 12 瓶盖（3 排 × 4 相机），含 4 个 NG |
| `app_20260613_180017.log` | 设备真实 log（约 10 万行） |
| `log_snippet.txt` | 从上述 log 截取的测试片段（含 B3334、B3337 两批） |

## 数据库存储（原生 log）

入库时**不拆字段**，每行 log 对应 SQLite 一行：

| DB 字段 | 说明 |
|---------|------|
| `source_file` | 文件名，如 `app_20260613_180017.log` |
| `line_no` | 文件内行号（从 1 起） |
| `raw_line` | 与源文件该行**完全一致**的文本 |

导入命令（项目根目录）：

```bash
python scripts/import_detection_log.py \
  --log data_example/app_20260613_180017.log \
  --replace
```

环境变量（`.env`）：

```bash
BACKEND_MODE=db
DB_DSN=sqlite:///data/detection.db
DB_LOG_SOURCE_FILE=app_20260613_180017.log
```

## 查询时解析 → cap 级字段

Agent 在 `BACKEND_MODE=db` 时从 DB 读 `raw_line`，由 [`detection_log_parser.py`](../app/services/detection_log_parser.py) 解析 YOLO 行：

| 原始 log（YOLO 行） | cap 字段 | 规则 |
|--------------------|---------|------|
| `触发ID 3334/3335/3336` | `batch_id` | `B3334`（该批最小 trigger） |
| 同上 | `scan_pass` / `row` | trigger 在批内序号 1–3 |
| `相机 DA8352810` 等 UUID | `camera_uuid` | 原样保留，**不**映射为 1–4 序号 |
| 同上 + `scan_pass` | 瓶盖位置 | 第几次扫描 + 相机 UUID 唯一确定 |
| `触发ID n/n+1/n+2` | `batch_id` | 派生 ID `B{n}`（设备无批次概念，仅供分析分组） |
| `结果 = OK` | `result` | `OK`，`defects=[]` |
| `结果 = HD` / `ZW` / `QL` | `result` / `defects` | `NG`，`[{type:"HD"}, ...]` |
| 行首时间 | `timestamp` | ISO8601 |
| （无） | `confidence` / `bbox` | 源 log 无，不填充 |

**批次切分**：连续 3 个 trigger（n, n+1, n+2）各 4 相机 = 12 条 YOLO 记录视为一批；`batch_id=B{n}` 为分析用派生 ID（设备本身无批次编号）。暂用 trigger 连续规则切批，未使用 PLC「向PLC发送批次处理结果」校验。

## 单条 cap 级记录字段（解析后）

| 字段 | 类型 | 说明 |
|------|------|------|
| `batch_id` | string | 批次 ID，如 `B3334` |
| `scan_pass` | int | 第几次扫描（1–3），与 `row` 相同 |
| `row` | int | 排号（1–3） |
| `camera_uuid` | string | 相机 UUID（设备原生标识） |
| `cap_index` | int | 批内顺序号 1–12（按 scan_pass + UUID 字典序枚举，非物理工位号） |
| `result` | `"OK"` / `"NG"` | 判定结果 |
| `defects` | array | 缺陷列表：`type`（真实 log 无 confidence/bbox） |
| `timestamp` | ISO8601 | 检测时间 |

## 相关代码

- 原生存储 / 查询：[`app/services/db_backend.py`](../app/services/db_backend.py)
- Log 解析：[`app/services/detection_log_parser.py`](../app/services/detection_log_parser.py)
- 导入脚本：[`scripts/import_detection_log.py`](../scripts/import_detection_log.py)
- Mock 聚合：[`app/services/mock_defect_backend.py`](../app/services/mock_defect_backend.py)
- 统计算子：[`app/operators/defect.py`](../app/operators/defect.py)
