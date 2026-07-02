# 项目背景知识

本文档描述 **industrial-agent** 所服务的业务场景、检测设备形态、数据流与交付目标，供开发、对接与 AI 辅助编码时统一理解上下文。

**相关文档**

- 运行与架构：[`README.md`](../README.md)
- 示例数据字段：[`data_example/README.md`](../data_example/README.md)
- 目录说明：[`PROJECT_LAYOUT.md`](PROJECT_LAYOUT.md)

---

## 1. 业务场景

在**五粮液酒瓶盖子**产线上，于**单台检测设备**上部署缺陷检测 **Agent**。该 Agent 不替代设备内置的视觉检测模型，而是基于设备运行过程中产生的检测日志，提供**查询、统计与智能分析**能力，供产线软件调用。

---

## 2. 检测设备与成像

| 项目 | 说明 |
|------|------|
| 检测对象 | 酒瓶盖子（瓶盖） |
| 相机数量 | **4 台**，自上而下俯视拍摄 |
| 批次布局 | 1 批 **3 排**，每排 **4 个瓶盖**（共 12 个/批） |
| 扫描方式 | 相机分 **3 次**扫描；每次 4 台相机各拍当前排（`scan_pass` 与 `row` 一一对应） |

示意：

```text
         Camera1  Camera2  Camera3  Camera4
Scan 1 →  排1-1    排1-2    排1-3    排1-4
Scan 2 →  排2-1    排2-2    排2-3    排2-4
Scan 3 →  排3-1    排3-2    排3-3    排3-4
```

---

## 3. 检测流程（设备侧）

检测在**检测设备内置软件**中完成，与本 Agent 项目的边界如下。

1. **采集**：相机拍摄原始图像。
2. **目标检测**：设备内置 **YOLO 系列**模型，对每个瓶盖分别做目标检测。
3. **结构化输出**（单瓶盖粒度）：经后处理可得到例如：
   - 缺陷位置（如 `bbox`）
   - 缺陷类型（`type`）
   - 置信度（`confidence`）
   - 判定结果（OK / NG）及时间戳等
4. **日志落库**：运行过程中持续生成 **log 日志**，写入**数据库**。

本仓库当前以 [`data_example/mock_batch_001.json`](../data_example/mock_batch_001.json) 与 [`mock_defect_backend`](../app/services/mock_defect_backend.py) 模拟上述聚合数据；Phase 2 通过 [`db_backend`](../app/services/db_backend.py) 对接真实数据库。

---

## 4. 本项目的职责（Agent 侧）

```text
检测设备运行 → 产生 log → 写入数据库
                              ↓
                    本项目查询数据库
                              ↓
                    脚本/算子做各项统计
                              ↓
                    大模型解读统计结果（非改写数值）
                              ↓
                    固定 JSON + 自然语言答复
                              ↓
              封装为 DLL 等，供 C++ / 产线软件调用
```

| 层级 | 职责 |
|------|------|
| 数据获取 | 按 `DataRequest` 从数据库（或 mock）拉取批次/相机/时间范围等检测数据 |
| 确定性计算 | **纯代码**完成 NG 率、缺陷类型/相机/排次分布等统计（见 [`app/operators/defect.py`](../app/operators/defect.py)） |
| 智能分析 | LLM **仅解读**已算好的统计结果，生成面向操作员的自然语言（见 `defect_detection` 路径） |
| 对外形态 | 为**单台检测设备**上部署的软件提供功能调用；最终需封装为 **DLL** 等形式，供 **C++** 及其他宿主程序集成（参见 [`industrial-agent-cpp/`](../industrial-agent-cpp/)） |

**不在本项目范围内**：训练/运行 YOLO 模型、相机驱动、实时图像采集与产线 PLC 控制。

---

## 5. 数据与编码约定（摘要）

完整字段见 [`data_example/README.md`](../data_example/README.md)。

- **1 批** = 3 排 × 4 瓶盖 = **12** 个瓶盖记录
- **3 次扫描**：第 `scan_pass` 次对应第 `row` 排，4 台相机各对应一个瓶盖
- 单条记录含：`batch_id`（派生）、`scan_pass`、`row`、`camera_uuid`、`cap_index`、`result`、`defects[]`、`timestamp`

Agent 技能名：`defect_detection`（五粮液瓶盖缺陷检测），注册于 [`config/skills.yaml`](../config/skills.yaml)。

---

## 6. 交付与集成目标

| 阶段 | 形态 | 说明 |
|------|------|------|
| 当前（MVP） | Python 包 + CLI / FastAPI | 验证 Planner → 取数 → 统计 → 答复 全链路 |
| 目标 | **C++ 可调用的 DLL / 库** | 与产线检测软件同机部署，稳定 ABI 与固定 JSON 协议（`ChatResponse`） |
| 参考实现 | `industrial-agent-cpp/` | C++ 侧图编排、Schema、Mock 后端与 HTTP 服务骨架 |

集成方（产线软件）典型调用方式：

- 传入用户问题或分析意图（及可选 `session_id`、批次/设备上下文）
- 获得固定结构 JSON（含 `result` 统计与 `answer` 自然语言）
- 不依赖 Python 运行时（最终态以 C++ 封装为准）

---

## 7. 术语表

| 术语 | 含义 |
|------|------|
| 批（batch） | 一次上料的 12 个瓶盖检测单元 |
| 扫描（scan_pass） | 第几次四相机同步拍摄（1–3） |
| NG / OK | 单瓶盖不良 / 合格判定 |
| Agent | 本项目的 LangGraph 编排：规划 → 取数 → 计算 → 答复 |
| Backend | 检测 log 的数据源（mock JSON / 数据库 / HTTP） |

---

## 8. 文档维护

- 业务规则、设备参数或 log 字段变更时，请同步更新本文档与 `data_example/README.md`。
- 新增对接真实 log 时，在 `data_example/` 补充样例并在本文档 §3、§5 注明映射关系。
