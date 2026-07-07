# 第三方 C++ 程序调用缺陷检测 Agent 使用文档

本文面向需要在产线 C++ 软件中调用本项目缺陷检测分析能力的同事或第三方集成方。

当前推荐集成的是 **Phase A：结构化缺陷分析 C ABI**，即：

```text
第三方 C++ 程序写入检测 raw log 到 SQLite
  → 调用 industrial_agent_analyze_defect()
  → 获得缺陷统计、异常观察、可选 LLM 故障分析 JSON
```

完整自然语言 Agent 聊天接口 `industrial_agent_chat()` 已有入口，但当前仍属于实验能力，不建议作为第三方首选集成方式。

---

## 1. 当前实现程度

### 1.1 已实现且已验证的能力

| 能力 | 状态 | 说明 |
|---|---|---|
| C++ 缺陷 log 解析 | 已实现 | 解析设备 raw log 中的 YOLO 检测行、触发/接收/耗时事件 |
| SQLite raw log 查询 | 已实现 | 从 `detection_log` 表读取 raw log 并按时间窗粗筛 |
| 时间窗口分析 | 已实现 | 支持传入 `time_start_iso` / `time_end_iso` |
| 缺陷统计 | 已实现 | overall / by_group / by_camera / by_scan / NG cap 明细 |
| 过滤字段 | 已实现 | 支持 batch_id / group_id / camera_uuid / line_id / device_id |
| C ABI 调用 | 已实现 | `industrial_agent_analyze_defect()` 返回堆分配 JSON 字符串 |
| LLM 故障分析 | 可选实现 | `invoke_llm=1` 时调用 DashScope；失败不影响确定性统计 |
| 第三方 C++ 模拟器 | 已实现 | `third_party_simulator` 模拟写库与调用 C ABI |
| CTest 注册 | 已实现 | `ctest` 可运行 defect golden 与 third-party simulator 测试 |

### 1.2 已验证测试结果

| 测试 | 结果 |
|---|---|
| `defect_golden` | 通过，t1 snippet：24 cap / 1 NG |
| `third_party_simulator_t1` | 通过，写入 snippet raw log 后 C ABI 统计 24 cap / 1 NG |
| `third_party_simulator_t2` | 通过，写入真实大 log 后 C ABI 统计 336 cap / 10 NG |
| Python/C++ t1 compare | 通过，overall 指标与 Python baseline 一致 |
| Python/C++ t2 compare | 通过，overall 指标与 Python baseline 一致 |

### 1.3 尚未完成或不建议作为首选依赖的能力

| 能力 | 当前状态 | 建议 |
|---|---|---|
| DLL/SO 正式打包 | 未产品化 | 当前先以静态库 + 头文件 + 示例方式集成 |
| `industrial_agent_chat()` 完整 Agent | 半成品 | 暂不作为第三方主接口 |
| C++ HTTP server | Windows 骨架为主 | 第三方本地集成优先使用 C ABI |
| production/general_chat/math 路径 | 有骨架但非重点 | 当前交付重点是 defect analysis |
| 多线程并发调用 | 未做压力验证 | MVP 阶段建议宿主串行化调用 |
| 任意设备 log 格式 | 未泛化 | 当前针对现有瓶盖检测设备 log 格式 |

---

## 2. 总体调用架构

```text
┌──────────────────────────┐
│ 第三方 C++ 产线软件       │
│ - 采集/接收设备 raw log  │
│ - 写入 SQLite            │
└─────────────┬────────────┘
              │
              ▼
┌──────────────────────────┐
│ SQLite detection_log      │
│ source_file / line_no     │
│ raw_line / imported_at    │
└─────────────┬────────────┘
              │
              ▼
┌──────────────────────────┐
│ industrial_agent_core     │
│ - 读取 raw log            │
│ - 解析检测事件            │
│ - 聚合 cap/scan/group     │
│ - 计算缺陷统计            │
│ - 可选 LLM 故障分析       │
└─────────────┬────────────┘
              │
              ▼
┌──────────────────────────┐
│ JSON 结果                 │
│ - query                   │
│ - observations            │
│ - llm_stats_view          │
│ - metrics_summary         │
│ - llm_answer / llm_error  │
└──────────────────────────┘
```

---

## 3. 交付文件清单

第三方最小集成需要以下内容。

### 3.1 必需头文件

主入口头文件：

```text
industrial-agent-cpp/include/industrial_agent/c_api/defect_analysis.h
```

推荐第三方代码这样 include：

```cpp
#include "industrial_agent/c_api/defect_analysis.h"
```

### 3.2 必需库文件

当前构建后生成静态库：

```text
industrial-agent-cpp/build/lib/libindustrial_agent_core.a
```

第三方链接时还需要系统/环境库：

```text
pthread
sqlite3
curl
```

### 3.3 示例代码

```text
industrial-agent-cpp/examples/client_test_defect.cpp
industrial-agent-cpp/examples/third_party_simulator.cpp
```

### 3.4 测试数据和 golden

```text
data_example/log_snippet.txt
data_example/app_20260613_180017.log
tests/fixtures/defect_golden/
```

### 3.5 文档

```text
docs/THIRD_PARTY_CPP_USAGE.md
docs/CXX_INTEGRATION.md
```

### 3.6 交付包自测目录

交付包会包含一个空的：

```text
data/
```

用于示例程序写入：

```text
data/test_third_party.db
```

交付包默认只内置 t1 最小样例 `log_snippet.txt`。t2 大日志场景需要完整项目中的：

```text
data_example/app_20260613_180017.log
```

---

## 4. 构建要求

### 4.1 已验证环境

| 项 | 要求 |
|---|---|
| OS | Linux x86_64 已验证；Windows DLL 尚未产品化 |
| C++ 标准 | C++20 |
| CMake | 3.16+ |
| SQLite | 需要 sqlite3 header 和 lib |
| libcurl | 需要 curl header 和 lib；仅 invoke_llm=1 或 HTTP 能力时实际使用 |
| Threads | pthread |
| JSON | `industrial-agent-cpp/third_party/json.hpp` 已随项目提供 |

### 4.2 构建命令

在项目根目录：

```bash
cmake -S industrial-agent-cpp -B industrial-agent-cpp/build -DBUILD_TESTS=ON
cmake --build industrial-agent-cpp/build
```

构建成功后会生成：

```text
industrial-agent-cpp/build/lib/libindustrial_agent_core.a
industrial-agent-cpp/build/bin/client_test_defect
industrial-agent-cpp/build/bin/third_party_simulator
industrial-agent-cpp/build/bin/test_defect_golden
```

---

## 5. 数据库表结构

第三方只需要写入 raw log，不需要提前拆分字段。

### 5.1 必需表：`detection_log`

```sql
CREATE TABLE IF NOT EXISTS detection_log (
  id INTEGER PRIMARY KEY AUTOINCREMENT,
  source_file TEXT NOT NULL,
  line_no INTEGER NOT NULL,
  raw_line TEXT NOT NULL,
  imported_at TEXT NOT NULL,
  UNIQUE(source_file, line_no)
);

CREATE INDEX IF NOT EXISTS idx_log_source ON detection_log(source_file);
```

### 5.2 字段说明

| 字段 | 类型 | 必填 | 说明 |
|---|---|---:|---|
| `id` | INTEGER | 自动 | 自增主键 |
| `source_file` | TEXT | 是 | 逻辑日志源名称，例如 `device_01.log` 或真实文件名 |
| `line_no` | INTEGER | 是 | 源日志行号，从 1 开始 |
| `raw_line` | TEXT | 是 | 原始 log 整行内容，不要截断或改写 |
| `imported_at` | TEXT | 是 | 写入时间，ISO 或时间戳字符串均可 |

### 5.3 `source_file` 的重要约束

调用接口中的：

```cpp
req.log_source_file = "device_01.log";
```

必须与数据库中的：

```sql
detection_log.source_file
```

完全一致，否则查询不到数据。

### 5.4 数据写入建议

建议第三方按文件或设备流式写入：

```sql
INSERT OR REPLACE INTO detection_log
  (source_file, line_no, raw_line, imported_at)
VALUES (?, ?, ?, ?);
```

如果同一个 `source_file` 重新导入，建议先删除旧数据：

```sql
DELETE FROM detection_log WHERE source_file = ?;
```

---

## 6. C ABI 接口说明

### 6.1 头文件

```cpp
#include "industrial_agent/c_api/defect_analysis.h"
```

### 6.2 请求结构体

```cpp
typedef struct {
    const char* time_start_iso;
    const char* time_end_iso;
    const char* question;
    int invoke_llm;
    const char* db_dsn;
    const char* log_source_file;
    const char* line_id;
    const char* device_id;
    const char* batch_id;
    const char* group_id;
    const char* camera_uuid;
} IndustrialAgentDefectRequest;
```

### 6.3 字段说明

| 字段 | 必填 | 示例 | 说明 |
|---|---:|---|---|
| `time_start_iso` | 是 | `2026-06-14T02:45:50+08:00` | 查询时间窗口开始 |
| `time_end_iso` | 是 | `2026-06-14T02:46:15+08:00` | 查询时间窗口结束 |
| `question` | 否 | `该时段 NG 原因是什么？` | LLM 故障分析问题；为空时使用默认问题 |
| `invoke_llm` | 是 | `0` / `1` | `0` 只做确定性统计；`1` 额外调用 LLM |
| `db_dsn` | 是 | `sqlite:///../data/detection.db` | SQLite DSN |
| `log_source_file` | 是 | `device_01.log` | 对应 DB 中的 `source_file` |
| `line_id` | 否 | `CAP-LINE-01` | 产线标识；用于输出元数据 |
| `device_id` | 否 | `DETECTOR-01` | 设备标识；用于输出元数据 |
| `batch_id` | 否 | `B3337` | 批次过滤 |
| `group_id` | 否 | `G3337` | 分析组过滤 |
| `camera_uuid` | 否 | `DA8352862` | 相机过滤 |

### 6.4 返回值和内存释放

```cpp
const char* industrial_agent_analyze_defect(const IndustrialAgentDefectRequest* req);
void industrial_agent_free_string(const char* s);
```

返回值是堆分配的 C 字符串：

- 成功：返回 JSON 字符串
- 失败：返回错误 JSON 字符串
- 极端内存不足：可能返回 `nullptr`

调用方必须释放：

```cpp
const char* out = industrial_agent_analyze_defect(&req);
if (out) {
    // use out
    industrial_agent_free_string(out);
}
```

不要使用 `free()`、`delete` 或 `delete[]` 直接释放返回值。

---

## 7. 最小调用示例

```cpp
#include "industrial_agent/c_api/defect_analysis.h"
#include <cstdio>

int main() {
    IndustrialAgentDefectRequest req{};
    req.time_start_iso = "2026-06-14T02:45:50+08:00";
    req.time_end_iso = "2026-06-14T02:46:15+08:00";
    req.question = "该时段 NG 原因是什么？";
    req.invoke_llm = 0;
    req.db_dsn = "sqlite:///../data/detection.db";
    req.log_source_file = "log_snippet.txt";
    req.line_id = "CAP-LINE-01";
    req.device_id = "DETECTOR-01";

    const char* out = industrial_agent_analyze_defect(&req);
    if (!out) {
        std::fprintf(stderr, "industrial_agent_analyze_defect returned null\n");
        return 1;
    }

    std::printf("%s\n", out);
    industrial_agent_free_string(out);
    return 0;
}
```

---

## 8. 带过滤条件的调用示例

### 8.1 只分析某个 group

```cpp
IndustrialAgentDefectRequest req{};
req.time_start_iso = "2026-06-14T02:45:50+08:00";
req.time_end_iso = "2026-06-14T02:46:15+08:00";
req.invoke_llm = 0;
req.db_dsn = "sqlite:///../data/detection.db";
req.log_source_file = "log_snippet.txt";
req.group_id = "G3337";
```

### 8.2 只分析某个相机

```cpp
IndustrialAgentDefectRequest req{};
req.time_start_iso = "2026-06-14T02:45:50+08:00";
req.time_end_iso = "2026-06-14T02:46:15+08:00";
req.invoke_llm = 0;
req.db_dsn = "sqlite:///../data/detection.db";
req.log_source_file = "log_snippet.txt";
req.camera_uuid = "DA8352862";
```

### 8.3 启用 LLM 故障分析

```cpp
IndustrialAgentDefectRequest req{};
req.time_start_iso = "2026-06-14T02:45:50+08:00";
req.time_end_iso = "2026-06-14T02:46:15+08:00";
req.question = "请分析该时段 NG 原因，并给出排查建议。";
req.invoke_llm = 1;
req.db_dsn = "sqlite:///../data/detection.db";
req.log_source_file = "log_snippet.txt";
```

启用 LLM 时需要设置环境变量：

```bash
export DASHSCOPE_API_KEY="your-key"
export DASHSCOPE_BASE_URL="https://dashscope.aliyuncs.com/compatible-mode/v1"
export QWEN_MODEL="qwen-plus"
```

如果 LLM 调用失败，确定性统计仍然会返回，结果中会带：

```json
{
  "llm_error": "..."
}
```

---

## 9. 返回 JSON 结构

成功返回的顶层结构大致如下：

```json
{
  "query": {},
  "observations": [],
  "llm_stats_view": {},
  "metrics_summary": {},
  "llm_answer": "可选",
  "llm_error": "可选"
}
```

### 9.1 `query`

记录本次查询元数据：

```json
{
  "time_range_start": "2026-06-14T02:45:50.000+08:00",
  "time_range_end": "2026-06-14T02:46:15.000+08:00",
  "backend_mode": "db",
  "db_dsn": "sqlite:///../data/detection.db",
  "db_log_source_file": "log_snippet.txt"
}
```

### 9.2 `observations`

系统基于确定性统计生成的中文观察结论，例如：

```json
[
  "共检测 24 个瓶盖，NG 1 个，不良率 4.17%。",
  "主要缺陷类型为 HD，占缺陷事件 100.0%。",
  "NG 率最高的分析组为 G3337，NG 1/12 （8.33%）。"
]
```

### 9.3 `llm_stats_view`

给前端或 LLM 使用的完整统计视图：

```text
overall      整体统计
by_group     按分析组统计
by_camera    按相机统计
by_scan      按扫描/触发统计
ng_caps      NG 瓶盖明细
ok_caps_summary  OK 明细摘要
```

其中 `overall` 常用字段：

| 字段 | 说明 |
|---|---|
| `total_caps` | 总瓶盖数 |
| `ok_count` | OK 数 |
| `ng_count` | NG 数 |
| `ng_rate` | NG 率 |
| `defect_by_type` | 按缺陷类型分布 |
| `defect_by_scan_pass` | 按扫描轮次分布 |
| `avg_yolo_infer_ms` | 平均 YOLO 推理耗时 |
| `scan_count` | 扫描数 |
| `group_count` | 分析组数 |

### 9.4 `metrics_summary`

扁平化指标摘要，便于第三方快速读取关键字段：

```json
{
  "cap_record_count": 24,
  "ng_rate": 0.0417,
  "ok_rate": 0.9583,
  "top_defect_type": "HD",
  "worst_camera": "camera_DA8352862",
  "scan_count": 6,
  "group_count": 2
}
```

### 9.5 `llm_answer`

仅当：

```text
invoke_llm = 1
```

且 LLM 调用成功时返回。

### 9.6 `llm_error`

当 LLM 调用失败但统计成功时返回。第三方应把这种情况视为：

```text
统计成功，智能诊断失败
```

而不是整个调用失败。

---

## 10. 错误 JSON

如果 C ABI 进入异常路径，会返回类似：

```json
{
  "error": "invalid_argument",
  "message": "missing required fields"
}
```

当前错误码：

| error | 含义 |
|---|---|
| `invalid_argument` | 请求缺少必要字段 |
| `db_error` | SQLite 打开或查询失败 |
| `parse_error` | 时间窗口或 log 解析失败 |
| `llm_error` | LLM 调用失败 |
| `internal_error` | 其他未分类异常 |

注意：

- `llm_error` 作为顶层 `error` 返回时，说明主调用失败。
- `llm_error` 作为成功 JSON 的字段返回时，说明统计成功，只是 LLM 诊断失败。

---

## 11. 示例程序用法

### 11.1 `client_test_defect`

如果使用交付包，可先在交付包根目录独立编译：

```bash
g++ -std=c++20 examples/client_test_defect.cpp \
  -I include -L lib -lindustrial_agent_core -lsqlite3 -lcurl -lpthread \
  -o client_test_defect
```

如果本机 GCC 较旧、不识别 `-std=c++20`，可临时改用：

```bash
-std=c++2a
```

如果系统没有安装 sqlite3/libcurl 开发库，需要额外增加对应库路径，例如：

```bash
-L /path/to/sqlite/lib -L /path/to/curl/lib
```

查看帮助：

```bash
cd industrial-agent-cpp
./build/bin/client_test_defect --help
```

默认调用：

```bash
./build/bin/client_test_defect
```

指定 golden fixture：

```bash
./build/bin/client_test_defect \
  --fixture ../tests/fixtures/defect_golden/t1_snippet_slim.json
```

按 group 过滤：

```bash
./build/bin/client_test_defect \
  --group-id G3337 \
  --fixture /tmp/no_such_fixture
```

按相机过滤：

```bash
./build/bin/client_test_defect \
  --camera-uuid DA8352862 \
  --fixture /tmp/no_such_fixture
```

### 11.2 `third_party_simulator`

如果使用交付包，可先在交付包根目录独立编译：

```bash
g++ -std=c++20 examples/third_party_simulator.cpp \
  -I include -L lib -lindustrial_agent_core -lsqlite3 -lcurl -lpthread \
  -o third_party_simulator
```

如遇旧 GCC 或 sqlite3/libcurl 不在系统默认路径，处理方式同上。

模拟第三方软件：

```bash
cd industrial-agent-cpp
./build/bin/third_party_simulator --case t1 --invoke-llm 0
./build/bin/third_party_simulator --case t2 --invoke-llm 0
```

它会做三件事：

```text
1. 读取 data_example 中的 log 文件
2. 写入 data/test_third_party.db 的 detection_log 表
3. 调用 industrial_agent_analyze_defect 并校验结果
```

交付包内运行 t1 自测：

```bash
INDUSTRIAL_AGENT_REPO="$PWD" ./third_party_simulator --case t1 --invoke-llm 0
```

---

## 12. 测试用例

### 12.1 CTest

```bash
cd industrial-agent-cpp/build
ctest --output-on-failure
```

当前注册测试：

| 测试名 | 内容 |
|---|---|
| `defect_golden` | C++ golden fixture 校验 |
| `third_party_simulator_t1` | 第三方模拟器 t1 snippet 场景 |
| `third_party_simulator_t2` | 第三方模拟器 t2 真实大 log 场景 |

预期结果：

```text
100% tests passed, 0 tests failed out of 3
```

### 12.2 Python/C++ 对齐测试

在项目根目录：

```bash
/home/lanzhitao/miniconda3/envs/industrial-agent/bin/python \
scripts/compare_cpp_python_defect.py --case t1

/home/lanzhitao/miniconda3/envs/industrial-agent/bin/python \
scripts/compare_cpp_python_defect.py --case t2
```

预期：

```text
COMPARE PASS t1: stats match Python baseline
COMPARE PASS t2: stats match Python baseline
```

---

## 13. 约束条件与注意事项

### 13.1 时间格式

推荐传入带时区 ISO8601：

```text
2026-06-14T02:45:50+08:00
```

不要传含糊格式，例如：

```text
2026/06/14 02:45
```

### 13.2 时区

当前设备 log 按 UTC+8 解析。第三方如果传入无时区时间，后续可能产生歧义；建议始终传 `+08:00`。

### 13.3 log 格式

当前 parser 针对现有瓶盖检测设备 log，尤其是 YOLO 检测行和设备事件行。

如果第三方设备 log 格式变化，需要同步调整：

```text
industrial-agent-cpp/src/services/log_event_parser.cpp
industrial-agent-cpp/src/services/detection_log_parser.cpp
```

### 13.4 批次推导规则

当前设备 log 没有显式业务批次 ID，本项目按连续触发记录推导：

```text
连续 3 次 trigger × 4 相机 = 1 组 / 1 批分析单元
```

派生 ID 示例：

```text
batch_id = B3337
group_id = G3337
scan_id = S3337
```

如第三方后续提供真实批次字段，应优先使用真实批次字段。

### 13.5 LLM 不参与数值计算

系统设计原则：

```text
统计指标由 C++ 代码确定性计算；
LLM 只负责解释、归因假设和排查建议。
```

第三方不应把 LLM 输出作为唯一事实来源，应以 `llm_stats_view` / `metrics_summary` 中的数值为准。

### 13.6 并发

当前 MVP 不保证库内部全链路线程安全。建议第三方宿主程序：

```text
同一进程内串行调用 industrial_agent_analyze_defect
```

如需多线程并发，需要增加压力测试和锁策略。

### 13.7 内存所有权

所有由本库返回的 `const char*` 都必须通过：

```cpp
industrial_agent_free_string(out);
```

释放。

### 13.8 数据库访问

本库读取 SQLite 时会打开传入 DSN 指向的数据库。第三方如果同时写入同一 DB，需要注意 SQLite 锁竞争。

建议：

- 写入完成后再调用分析
- 或使用 WAL 模式
- 或由宿主程序控制读写时序

### 13.9 安全与密钥

如果 `invoke_llm=1`，需要在运行环境提供 DashScope Key。不要把 Key 写死在代码或提交到仓库。

---

## 14. 推荐第三方集成步骤

1. 第三方确认设备 log 格式与当前 parser 兼容。
2. 第三方创建 SQLite `detection_log` 表。
3. 第三方将设备 raw log 按行写入 DB。
4. 本项目提供 C++ 头文件、静态库、示例代码。
5. 第三方编译链接 `industrial_agent_core`。
6. 第三方构造 `IndustrialAgentDefectRequest`。
7. 调用 `industrial_agent_analyze_defect()`。
8. 解析返回 JSON。
9. 在界面/报表/告警流程中展示统计和诊断。
10. 如果需要智能诊断，再启用 `invoke_llm=1` 并配置 DashScope。

---

## 15. 当前推荐交付口径

对第三方可以这样说明：

```text
当前 C++ 版本已提供缺陷检测 Agent 的核心结构化分析能力：
第三方 C++ 程序只需要将设备 raw log 写入约定 SQLite 表，
即可通过 C ABI 调用本库，在给定时间窗口内获得缺陷统计、
异常观察结论以及可选的大模型故障分析结果。
```

同时需要明确：

```text
当前交付重点是缺陷检测结构化分析接口，不是完整聊天 Agent SDK。
完整 Agent 编排、DLL/SO 产品化、多线程并发和更多设备 log 格式适配仍在后续完善。
```
