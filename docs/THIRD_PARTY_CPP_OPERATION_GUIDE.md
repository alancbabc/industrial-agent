# 缺陷检测 Agent 第三方 C++ 调用操作手册

本文档给第三方 C++ 开发同事使用。目标是让对方拿到集成包后，可以按步骤完成：

```text
解压集成包
  → 编译示例程序
  → 跑通内置自测
  → 在自己的 C++ 工程中写入检测日志
  → 调用缺陷检测 Agent C 接口
  → 解析返回 JSON
```

如果只想快速验证，请直接看第 3 节。

---

## 1. 当前交付内容说明

当前交付的是 **缺陷检测 Agent 的 C++ 结构化分析能力**，不是完整聊天机器人 SDK。

推荐第三方调用的接口是：

```cpp
industrial_agent_analyze_defect()
```

该接口可以完成：

- 从 SQLite 数据库读取设备 raw log
- 按时间窗口过滤检测记录
- 解析瓶盖检测结果
- 统计 OK / NG、NG 率、缺陷类型、相机分布、扫描分布、耗时指标
- 返回结构化 JSON
- 可选调用大模型生成故障分析建议

当前不建议优先使用：

```cpp
industrial_agent_chat()
```

这个接口还属于实验性质，完整 Agent 聊天链路尚未作为第三方稳定接口交付。

---

## 2. 目录结构

拿到压缩包：

```text
third_party_cpp_integration.tar.gz
```

解压：

```bash
tar -xzf third_party_cpp_integration.tar.gz
cd third_party_cpp_integration
```

解压后目录大致如下：

```text
third_party_cpp_integration/
  README.md
  include/
    industrial_agent/
      c_api/
        defect_analysis.h
  lib/
    libindustrial_agent_core.a
  examples/
    client_test_defect.cpp
    third_party_simulator.cpp
  docs/
    THIRD_PARTY_CPP_USAGE.md
    THIRD_PARTY_CPP_OPERATION_GUIDE.md
    CXX_INTEGRATION.md
  data/
  data_example/
    log_snippet.txt
  tests/
    fixtures/
      defect_golden/
        t1_snippet_slim.json
```

重要文件：

| 文件 | 用途 |
|---|---|
| `include/industrial_agent/c_api/defect_analysis.h` | 第三方需要 include 的头文件 |
| `lib/libindustrial_agent_core.a` | 需要链接的静态库 |
| `examples/client_test_defect.cpp` | 最小调用示例 |
| `examples/third_party_simulator.cpp` | 模拟第三方写 DB 并调用 Agent |
| `data_example/log_snippet.txt` | 最小测试 log |
| `docs/THIRD_PARTY_CPP_USAGE.md` | 详细接口说明 |
| `docs/THIRD_PARTY_CPP_OPERATION_GUIDE.md` | 当前操作手册 |

---

## 3. 快速自测：确认集成包能跑

第三方同事拿到包后，建议先不要接入自己的项目，先跑通自测。

### 3.1 环境要求

需要：

```text
Linux x86_64
g++，支持 C++20 或 C++2a
sqlite3 开发库
libcurl 开发库
pthread
```

如果有 sudo，可安装：

```bash
sudo apt-get update
sudo apt-get install -y g++ libsqlite3-dev libcurl4-openssl-dev
```

如果没有 sudo，需要使用已有系统库或 conda 环境，并在编译时手动加 `-I`、`-L`、`-Wl,-rpath`。

### 3.2 编译第三方模拟器

在 `third_party_cpp_integration/` 目录下执行：

```bash
g++ -std=c++20 examples/third_party_simulator.cpp \
  -I include \
  -L lib \
  -lindustrial_agent_core -lsqlite3 -lcurl -lpthread \
  -o third_party_simulator
```

如果报：

```text
g++: error: unrecognized command line option '-std=c++20'
```

说明 g++ 版本较旧，可以改成：

```bash
-std=c++2a
```

如果报：

```text
fatal error: sqlite3.h: No such file or directory
```

说明缺少 sqlite3 头文件，需要安装 `libsqlite3-dev`，或补充 include 路径：

```bash
-I /path/to/sqlite/include
```

如果报：

```text
cannot find -lsqlite3
cannot find -lcurl
```

说明链接器找不到库文件，需要补充：

```bash
-L /path/to/sqlite/lib
-L /path/to/curl/lib
```

如果运行时报找不到动态库，需要补充：

```bash
-Wl,-rpath,/path/to/lib
```

### 3.3 运行 t1 自测

```bash
INDUSTRIAL_AGENT_REPO="$PWD" ./third_party_simulator --case t1 --invoke-llm 0
```

预期输出类似：

```text
Imported 225 lines as source_file=device_01.log
Wrote .../data/cpp_e2e_t1.json
PASS t1: total_caps=24 ng_count=1
```

看到：

```text
PASS t1
```

说明以下链路已跑通：

```text
读取测试 log
  → 写入 SQLite detection_log 表
  → 调用 industrial_agent_analyze_defect()
  → 返回缺陷统计 JSON
  → 校验统计结果
```

---

## 4. 在自己的 C++ 工程中接入

### 4.1 拷贝文件

将集成包中的以下内容放入第三方工程或依赖目录：

```text
include/industrial_agent/c_api/defect_analysis.h
lib/libindustrial_agent_core.a
```

### 4.2 include 头文件

```cpp
#include "industrial_agent/c_api/defect_analysis.h"
```

### 4.3 链接库

编译第三方程序时，需要链接：

```text
industrial_agent_core
sqlite3
curl
pthread
```

示例：

```bash
g++ -std=c++20 your_app.cpp \
  -I /path/to/third_party_cpp_integration/include \
  -L /path/to/third_party_cpp_integration/lib \
  -lindustrial_agent_core -lsqlite3 -lcurl -lpthread \
  -o your_app
```

如果 sqlite3/curl 不在系统默认路径，需要加：

```bash
-I /path/to/deps/include
-L /path/to/deps/lib
-Wl,-rpath,/path/to/deps/lib
```

---

## 5. 第三方需要准备的数据库

第三方程序需要把设备 raw log 写入 SQLite。

### 5.1 建表 SQL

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

### 5.2 字段含义

| 字段 | 说明 |
|---|---|
| `source_file` | 日志源名称。可以是真实文件名，也可以是设备逻辑名 |
| `line_no` | log 行号，从 1 开始 |
| `raw_line` | 原始 log 整行文本，不要删字段、不要改格式 |
| `imported_at` | 写入时间 |

### 5.3 写入示例

伪代码：

```cpp
sqlite3* db = nullptr;
sqlite3_open("detection.db", &db);

// 建表，见上方 SQL

// 每一行 raw log 写一条
INSERT OR REPLACE INTO detection_log
  (source_file, line_no, raw_line, imported_at)
VALUES
  (?, ?, ?, ?);
```

### 5.4 `source_file` 必须匹配

如果数据库里写的是：

```text
source_file = device_01.log
```

那么调用时也必须写：

```cpp
req.log_source_file = "device_01.log";
```

否则会查不到数据。

---

## 6. 调用接口

### 6.1 请求结构体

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

### 6.2 最小调用代码

```cpp
#include "industrial_agent/c_api/defect_analysis.h"
#include <cstdio>

int main() {
    IndustrialAgentDefectRequest req{};
    req.time_start_iso = "2026-06-14T02:45:50+08:00";
    req.time_end_iso = "2026-06-14T02:46:15+08:00";
    req.question = "该时段 NG 原因是什么？";
    req.invoke_llm = 0;
    req.db_dsn = "sqlite:///path/to/detection.db";
    req.log_source_file = "device_01.log";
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

### 6.3 必填字段

| 字段 | 示例 | 说明 |
|---|---|---|
| `time_start_iso` | `2026-06-14T02:45:50+08:00` | 查询开始时间 |
| `time_end_iso` | `2026-06-14T02:46:15+08:00` | 查询结束时间 |
| `invoke_llm` | `0` | 是否调用大模型 |
| `db_dsn` | `sqlite:///path/to/detection.db` | SQLite 数据库 |
| `log_source_file` | `device_01.log` | 对应 DB 的 `source_file` |

### 6.4 可选字段

| 字段 | 示例 | 说明 |
|---|---|---|
| `question` | `该时段 NG 原因是什么？` | 给 LLM 的问题 |
| `line_id` | `CAP-LINE-01` | 产线 ID |
| `device_id` | `DETECTOR-01` | 设备 ID |
| `batch_id` | `B3337` | 只分析某批次 |
| `group_id` | `G3337` | 只分析某组 |
| `camera_uuid` | `DA8352862` | 只分析某相机 |

可选字段不用时保持 `nullptr` 即可。

---

## 7. 常见调用场景

### 7.1 只做确定性统计

```cpp
req.invoke_llm = 0;
```

优点：

- 不依赖网络
- 不依赖 API Key
- 速度更稳定
- 适合产线系统默认调用

### 7.2 调用 LLM 做故障分析

```cpp
req.invoke_llm = 1;
```

需要环境变量：

```bash
export DASHSCOPE_API_KEY="your-key"
export DASHSCOPE_BASE_URL="https://dashscope.aliyuncs.com/compatible-mode/v1"
export QWEN_MODEL="qwen-plus"
```

注意：

```text
统计指标始终由 C++ 代码计算；
LLM 只负责解释和生成排查建议。
```

### 7.3 按 group 过滤

```cpp
req.group_id = "G3337";
```

### 7.4 按相机过滤

```cpp
req.camera_uuid = "DA8352862";
```

### 7.5 按批次过滤

```cpp
req.batch_id = "B3337";
```

---

## 8. 返回结果

接口返回 JSON 字符串。

### 8.1 成功返回结构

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

### 8.2 推荐第三方优先读取的字段

| 字段 | 用途 |
|---|---|
| `metrics_summary` | 快速读取关键指标 |
| `llm_stats_view.overall` | 整体统计 |
| `llm_stats_view.by_group` | 按组统计 |
| `llm_stats_view.by_camera` | 按相机统计 |
| `llm_stats_view.by_scan` | 按扫描统计 |
| `llm_stats_view.ng_caps` | NG 明细 |
| `observations` | 系统生成的中文观察结论 |
| `llm_answer` | LLM 诊断建议，只有启用且成功时存在 |

### 8.3 `metrics_summary` 示例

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

---

## 9. 错误处理

如果失败，会返回错误 JSON，例如：

```json
{
  "error": "invalid_argument",
  "message": "missing required fields"
}
```

常见错误：

| error | 说明 |
|---|---|
| `invalid_argument` | 缺少必要参数 |
| `db_error` | 数据库打开或查询失败 |
| `parse_error` | 时间或日志解析失败 |
| `llm_error` | LLM 调用失败 |
| `internal_error` | 其他内部错误 |

注意：

如果返回 JSON 顶层没有 `error`，但有：

```json
"llm_error": "..."
```

这通常表示：

```text
统计成功，只是 LLM 诊断失败。
```

第三方不应把这种情况当成整个分析失败。

---

## 10. 内存释放要求

`industrial_agent_analyze_defect()` 返回的字符串必须释放：

```cpp
const char* out = industrial_agent_analyze_defect(&req);

if (out) {
    // use out
    industrial_agent_free_string(out);
}
```

不要这样释放：

```cpp
free(out);      // 错误
delete out;     // 错误
delete[] out;   // 错误
```

只能使用：

```cpp
industrial_agent_free_string(out);
```

---

## 11. 注意事项

### 11.1 当前只建议串行调用

当前版本未做多线程并发压测。MVP 阶段建议宿主程序串行调用：

```text
一次调用完成后，再发起下一次调用。
```

### 11.2 时间格式建议固定

推荐：

```text
2026-06-14T02:45:50+08:00
```

不推荐：

```text
2026/06/14 02:45
2026-06-14 02:45
```

### 11.3 当前 log parser 依赖现有设备日志格式

如果第三方设备 log 格式变化，例如：

- 时间格式变化
- YOLO 行格式变化
- 相机 UUID 字段变化
- OK / NG 结果字段变化
- 缺陷类型字段变化

则需要同步调整 log parser。

### 11.4 当前不是正式 DLL 包

当前提供的是：

```text
libindustrial_agent_core.a
```

不是正式：

```text
.dll
.so
```

如果后续要接 Windows 产线软件，需要再做 DLL 打包和 Windows 工程验证。

### 11.5 不要把 API Key 写死

如果启用 LLM：

```cpp
req.invoke_llm = 1;
```

请通过环境变量设置 Key，不要写死到源码里。

---

## 12. 推荐接入流程

第三方同事可以按这个顺序做：

```text
1. 解压 third_party_cpp_integration.tar.gz
2. 编译 third_party_simulator
3. 运行 t1 自测，确认 PASS
4. 在自己的工程中 include defect_analysis.h
5. 链接 libindustrial_agent_core.a / sqlite3 / curl / pthread
6. 创建 detection_log 表
7. 将真实设备 raw log 写入 detection_log
8. 构造 IndustrialAgentDefectRequest
9. 调用 industrial_agent_analyze_defect()
10. 解析 JSON
11. 在界面或业务逻辑中展示统计和诊断结果
```

---

## 13. 对接时需要反馈给我们的问题

如果第三方接入失败，请反馈以下信息：

```text
1. 操作系统和编译器版本
2. 编译命令
3. 链接错误或运行错误完整日志
4. SQLite 表结构
5. detection_log 中 source_file 示例
6. raw_line 样例 5~10 行
7. 调用时传入的 time_start_iso / time_end_iso
8. 调用时传入的 db_dsn / log_source_file
9. 返回 JSON 或错误 JSON
```

有这些信息，基本可以快速定位是：

```text
环境问题
链接问题
数据库问题
log 格式问题
时间窗口问题
接口调用问题
```
