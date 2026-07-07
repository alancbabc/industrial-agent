# C++ 第三方集成说明

本文档描述产线 C++ 软件如何通过 `industrial-agent-cpp` 库调用缺陷 log 统计与 LLM 故障分析能力。

## 1. 集成假设（待第三方确认时可调整）

| 项 | 默认假设 |
|----|----------|
| 部署 OS | Linux x86_64 已验证；Windows x64/MSVC SDK 为当前切换目标 |
| 数据 | 第三方仅写入 **raw log** 到 SQLite `detection_log` 表 |
| DB 访问 | 约定共享 SQLite 文件路径；本库 **只读** |
| 时区 | log 行首时间戳为 **UTC+8** |
| `source_file` | 单设备固定逻辑名，如 `device_01.log` |
| LLM | 产线机可访问 DashScope；`DASHSCOPE_API_KEY` 由环境变量提供 |
| 并发 | MVP 同步调用；库内部不加锁，多线程并行调用需宿主自行串行化 |
| MVP API | Phase A 结构化 `industrial_agent_analyze_defect`（无 Planner） |

## 2. Raw Log 表契约

与 Python [`app/services/db_backend.py`](../app/services/db_backend.py) 一致：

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

- `raw_line`：设备 log 整行，格式见 [`data_example/LOG_FIELD_MAP.md`](../data_example/LOG_FIELD_MAP.md)
- 第三方 **不需要** 写入 cap/scan/group 物化表

## 3. C ABI（Phase A）

头文件：[`industrial-agent-cpp/include/industrial_agent/c_api/defect_analysis.h`](../industrial-agent-cpp/include/industrial_agent/c_api/defect_analysis.h)

```c
typedef struct {
    const char* time_start_iso;   /* 2026-06-14T02:45:33+08:00 */
    const char* time_end_iso;
    const char* question;
    int invoke_llm;               /* 0/1 */
    const char* db_dsn;           /* sqlite:///path/to/detection.db */
    const char* log_source_file;
    const char* line_id;          /* 可选，默认 CAP-LINE-01 */
    const char* device_id;        /* 可选，默认 DETECTOR-01 */
    const char* batch_id;         /* 可选，批次过滤 */
    const char* group_id;         /* 可选，分析组过滤 */
    const char* camera_uuid;      /* 可选，相机过滤 */
} IndustrialAgentDefectRequest;

/* 成功：JSON 字符串；失败：{"error":"...", "message":"..."} */
const char* industrial_agent_analyze_defect(const IndustrialAgentDefectRequest* req);
void industrial_agent_free_string(const char* s);
```

### 成功响应 JSON 字段

| 字段 | 说明 |
|------|------|
| `query` | 请求元数据（时间窗、dsn、source_file） |
| `observations` | 系统预计算中文观察结论 |
| `llm_stats_view` | 四维度统计（NG cap 全明细，OK 汇总） |
| `metrics_summary` | 扁平指标（不含完整 detection_stats） |
| `llm_answer` | 仅当 `invoke_llm=1` 且 API 可用 |

对齐 Python [`scripts/run_defect_analysis.py`](../scripts/run_defect_analysis.py) 的 `--json-out` 输出。

## 4. C ABI（Phase B — 完整 Agent）

```c
const char* industrial_agent_chat(const char* request_json);
```

- 请求：`ChatRequest` JSON（`message`, 可选 `session_id`, `context`）
- 响应：`ChatResponse` JSON
- 支持 `defect_detection` 意图（自然语言 → Planner → 取数 → 统计 → LLM）

## 5. 错误码与错误 JSON

| `error` | 含义 |
|---------|------|
| `invalid_argument` | 缺少 time_start/end、db_dsn 等 |
| `db_error` | SQLite 打开/查询失败 |
| `parse_error` | log 解析失败 |
| `llm_error` | DashScope 调用失败（invoke_llm=1 时） |
| `internal_error` | 其他异常 |

示例：

```json
{"error":"db_error","message":"cannot open database: /path/to/db"}
```

## 6. 环境变量

| 变量 | 说明 |
|------|------|
| `DASHSCOPE_API_KEY` | 通义 API Key（LLM 必需） |
| `DASHSCOPE_BASE_URL` | 默认 DashScope OpenAI 兼容端点 |
| `QWEN_MODEL` | 默认 `qwen-plus` |
| `QWEN_ANSWER_TEMPERATURE` | Answer 温度，默认 0.2 |

## 7. 回归基准（Golden Fixtures）

Python 参考输出位于 [`tests/fixtures/defect_golden/`](../tests/fixtures/defect_golden/)：

| 文件 | 场景 |
|------|------|
| `t1_snippet.json` | log_snippet，24 cap / 1 NG |
| `t2_10min_stats.json` | 10 分钟窗，336 cap / 10 NG |
| `*_slim.json` | C++ 单测断言用精简 overall |

C++ 测试：`client_test_defect` 与 `test_defect_golden` 对比上述数值。

## 8. 构建与测试

```bash
cd industrial-agent-cpp
mkdir -p build && cd build
cmake .. -DBUILD_TESTS=ON
cmake --build .
./bin/client_test_defect --fixture ../../tests/fixtures/defect_golden/t1_snippet_slim.json
```

依赖：C++20、SQLite3、libcurl、Threads。

Windows SDK 构建建议见 [`THIRD_PARTY_CPP_WINDOWS_SDK.md`](THIRD_PARTY_CPP_WINDOWS_SDK.md)。首版 Windows 验证建议先使用 `invoke_llm=0` 跑通确定性统计链路，再处理 libcurl/LLM 运行时依赖。

## 9. 第三方调用示例

```cpp
#include "industrial_agent/c_api/defect_analysis.h"
#include <cstdio>

int main() {
    IndustrialAgentDefectRequest req{};
    req.time_start_iso = "2026-06-14T02:45:50+08:00";
    req.time_end_iso = "2026-06-14T02:46:15+08:00";
    req.question = "该时段 NG 原因？";
    req.invoke_llm = 0;
    req.db_dsn = "sqlite:///../data/detection.db";
    req.log_source_file = "log_snippet.txt";

    const char* json = industrial_agent_analyze_defect(&req);
    if (json) {
        std::printf("%s\n", json);
        industrial_agent_free_string(json);
    }
    return 0;
}
```
