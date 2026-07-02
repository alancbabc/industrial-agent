# industrial-agent

工业场景 Agent + Skills 最小 demo（**Python 3.11**，**LangChain 1.2.x**，**LangGraph 1.1.x**，**通义千问** 经 DashScope OpenAI 兼容接口）。

> **业务背景**（五粮液瓶盖缺陷检测、四相机三排扫描、log 入库与 DLL 交付目标）：见 [`docs/BACKGROUND.md`](docs/BACKGROUND.md)。

## 核心目标

程序内部仍以 **`ChatResponse` 固定 JSON** 组装结果（便于落盘与对接）；**CLI 默认只打印自然语言答复**。主链路为：

`Planner（结构化计划） → Orchestrator → Skill/Tool →（production 路径）后端取数 → Compute(Result) → Answer`

- **math_expression**：无后端，表达式安全求值。
- **production_analysis**：`mock_backend` 按 `DataRequest.required_fields` 返回数据；**指标由纯代码节点计算**，第二次 LLM 只组织自然语言。
- **defect_detection**（五粮液瓶盖缺陷检测）：`mock_defect_backend` 按检测 log 聚合返回；**NG 率/缺陷分布由纯代码计算**，第二次 LLM 只解读统计结果。

## 1. 环境与安装

- Python **3.11**（`requires-python` 见 `pyproject.toml`）
- 核心依赖：`langchain`、`langgraph`、`langchain-openai`、`pydantic-settings`

```bash
python --version
pip install -e .
```

安装后可使用入口脚本（见 `[project.scripts]`）：

```bash
industrial-agent
```

<a id="sec-02-config"></a>

## 2. 配置通义千问（Qwen）

复制 `.env.example` 为 `.env`，至少填写：

| 变量 | 说明 |
|------|------|
| `DASHSCOPE_API_KEY` | 通义 API Key（DashScope），**必填**（否则无法调用通义，闲聊/润色/规划会走失败回退，见下） |
| `DASHSCOPE_BASE_URL` | OpenAI 兼容基址，默认 `https://dashscope.aliyuncs.com/compatible-mode/v1` |
| `QWEN_MODEL` | 模型名，默认 `qwen-plus` |
| `QWEN_PLANNER_TEMPERATURE` | Planner 温度，默认 `0.0` |
| `QWEN_ANSWER_TEMPERATURE` | 答案润色温度，默认 `0.2` |
| `QWEN_CHAT_TEMPERATURE` | 普通聊天温度，默认 `0.7` |

**`.env` 的加载位置**：`AppSettings` 使用 `env_file=".env"`，从**当前工作目录**解析。请把 `.env` 放在**项目根**（与 `app/` 同级），并从 `.env.example` 复制后填写；**只改 `.env.example` 而不建 `.env` 时，运行时读不到 API Key。切勿将含真实 Key 的 `.env` 提交到版本库。

**未配置、调用失败或模型返回空内容时**（`app/graph/nodes.py` 中 `_invoke_general_chat_reply` 等路径）：会返回**明确中文提示**（如未配置 Key、服务暂不可用、未收到有效回复），**不会**再使用早先那种「`收到：{用户原话}`」式占位，避免被误认为「在复读你的输入」。

客户端与工厂见 `app/llm/qwen.py`（含 `extract_text_from_llm_message`，将 `AIMessage` 的 `content` 统一为纯文本，兼容 string 与多段 `list` 型通义返回）；环境变量定义见 `app/core/config.py`。

说明：

- **`get_settings()`**（进程内缓存单例）：从 `.env` 与环境变量加载，供运行时默认使用。
- **`AppSettings(...)`**：通过 `settings_customise_sources` 将构造参数排在最后，**一般**可覆盖同名 env / `.env`（具体行为以当前 `pydantic-settings` 为准）。
- **`app_settings_for_testing(**kwargs)`**（`app/core/config.py`）：单测或脚本需要**完全不受本机 `.env` 影响**时使用；内部为 `model_construct`，不读取环境变量。

**交叉引用**：每轮 `99_chat_response.json` 等调试落盘路径与 `INDUSTRIAL_AGENT_DUMP_*` 见 [第 10 节](#sec-10-dump)；`answer` 像未连上通义时见 [第 12 节](#sec-12-faq)。

## 3. 运行 Demo

在仓库根目录：

```bash
python -m app.cli
```

与 `industrial-agent` 等价（需同一虚拟环境）。

- **默认**：终端只输出 `answer`（自然语言）；若失败则输出简短错误说明。
- **完整 JSON（调试）**：`python -m app.cli --json`，或设置 `INDUSTRIAL_AGENT_CLI_JSON=1`。

**输入示例**

- `1+1`、`帮我算 2*(3+4)` → `math_expression`
- `M001 今天效率如何` → `production_analysis`
- `上一批瓶盖缺陷情况怎么样`、`Camera2 今天 NG 多吗` → `defect_detection`
- `你好`、`你是谁` → `general_chat`（普通聊天分支）

输入 `q` / `quit` / `exit` 退出。

### 会话与多轮上下文（Phase 1）

- **CLI**：每次启动会生成一个 `session_id` 并打印；同一进程内多轮对话**共享**该会话记忆。也可通过环境变量 **`INDUSTRIAL_AGENT_SESSION_ID`** 固定会话 ID（便于重启后仍沿用同一 key，记忆仍为进程内，重启后清空）。
- **HTTP `POST /chat`**：请求体可选 `session_id`、`context`（`batch_id` / `line_id` / `machine_id` / `device_id`）。显式 `context` 会**覆盖**该会话已记住的同名字段。
- **响应**：`ChatResponse` 含 `session_id` 与 `resolved_session`（本轮合并后的上下文；取数成功后可能写入 `machine_id` 等）。
- **实现**：`app/core/session_store.py` 为**进程内**字典；单机 demo 足够，后续可换 Redis/SQLite。

**Agent 与扩展**：当前已是「Planner 路由 + LangGraph 状态 + Skill/Tool/后端」的 Agent 形态；新增业务时主要在 `config/skills.yaml` 注册 Skill、实现对应模块并在图中接入路由，**不是**在「非 Agent」和「Agent」之间切换，而是**在同一套编排上增加能力**。

## 4. 四条业务路径

此外支持 `general_chat`：不走 Skill/Tool 或后端，直接由 `build_general_chat_llm()` 自然语言回复（如问候、闲聊、开放问答）。**明显寒暄类输入**可经规则快路径**跳过 Planner LLM**（见 `app/graph/nodes.py` 中 `_is_conversational_turn`），仅调用通用聊天一次。

**错误恢复**（算式、取数、编排等失败）：不单独暴露技术栈错误串；在对应节点**统一**经 `build_general_chat_llm()` 生成面向用户的短答复，成功走该恢复路径时对外 `error` 为 `null`（与 `node_general_chat` 风格一致）。

### A. `math_expression`

- Planner 产出 `MathTaskPlan`（`expression`）
- Orchestrator 校验 → `node_execute_math` 调用 **Skill** → 底层 **Tool** 安全求值
- `node_finalize` 写入 `result`，并用 LLM 生成简短 `answer`

**Skill 规范文档（Cursor 标准）**：`.cursor/skills/math-expression/SKILL.md`（与 `app/skills/math_expression.py` 对齐）

### B. `production_analysis`

- Planner 一次调用产出：执行计划（`steps`）+ `DataRequest(required_fields=[...])`
- `mock_backend` 按字段返回 `BackendData`
- `node_compute_production`：**纯代码**计算指标并生成 `result`
- `node_answer_production`：第二次 LLM **仅**润色/组织中文答复（不承担数值计算）

### C. `defect_detection`（五粮液瓶盖缺陷检测）

- Planner 产出执行计划 + `DataRequest(intent=defect_detection, required_fields=[...])`
- `mock_defect_backend` 从 [`data_example/mock_batch_001.json`](data_example/mock_batch_001.json) 聚合 12 瓶盖检测 log
- `node_compute_defect`：**纯代码**计算 NG 率、缺陷类型/相机/排次分布
- `node_answer_defect`：第二次 LLM **仅**解读统计结果（不改写数值）

示例数据说明见 [`data_example/README.md`](data_example/README.md)。

### C.1 时间窗口全量分析 + LLM 故障排查（db 模式）

1. **配置 `.env`**（除 `DASHSCOPE_API_KEY` 外）：

```bash
BACKEND_MODE=db
DB_DSN=sqlite:///data/detection.db
DB_LOG_SOURCE_FILE=log_snippet.txt
```

2. **导入 log 并物化**（建议大 log 使用 `--materialize`）：

```bash
python scripts/import_detection_log.py \
  --log data_example/log_snippet.txt \
  --replace --materialize
```

3. **一键时间窗口分析**（确定性取数 + 四维度统计 + 通义故障排查）：

```bash
python scripts/run_defect_analysis.py \
  --time-start "2026-06-14 02:46:00" \
  --time-end "2026-06-14 02:47:00" \
  --question "该时段 NG 原因是什么？如何排查？" \
  --invoke-llm
```

- 统计维度：`overall` / `by_group` / `by_camera` / `by_scan` / NG cap 明细
- LLM 输入含 [`docs/BACKGROUND.md`](docs/BACKGROUND.md) 裁剪背景 + 预计算观察结论
- Agent CLI 路径同样支持：用户描述时间段时 Planner 会填充 `time_range_*` 并默认请求 `detection_stats`

### C.2 已验证的时间窗口（测试日期 2026-07-02）

设备 log 时间戳均为 **UTC+8**。`app_20260613_180017.log` 覆盖 **2026-06-14 02:45:33 ~ 08:32:17**（约 5.8 小时）。

| 场景 | log 文件 | 查询时间窗口 | 统计摘要 |
|------|----------|--------------|----------|
| snippet 全量 | `log_snippet.txt` | `02:45:50` ~ `02:46:15` | 24 cap，1 NG（4.17%），2 组 |
| 10 分钟窗口 | `app_20260613_180017.log` | `02:45:33` ~ `02:55:33` | 336 cap，10 NG（2.98%），28 组 |
| 单组 NG | `log_snippet.txt` | `02:46:00` ~ `02:47:00` | 12 cap，1 NG（8.33%），G3337 |

10 分钟窗口全链路命令示例：

```bash
python scripts/run_defect_analysis.py \
  --time-start "2026-06-14 02:45:33" \
  --time-end "2026-06-14 02:55:33" \
  --question "这10分钟检测异常有哪些？" \
  --invoke-llm
```

## 5. LLM 调用次数（当前实现）

| 路径 | 次数 | 说明 |
|------|------|------|
| math | 2 | Planner + finalize（生成 `answer`） |
| production | 2 | Planner + answer_production（计算已在代码节点完成） |
| defect | 2 | Planner + answer_defect（缺陷统计已在代码节点完成） |
| general_chat | 1 或 2 | **1**：日常寒暄**规则快路径**（不调用 Planner，仅 `build_general_chat_llm`）；**2**：经完整 Planner 判为 `general_chat` 后，再 `general_chat` 节点。 |

若见「未配置通义 API」等提示，说明本轮**未成功调用**通义（多为 Key/网络），并非模型「复读你的输入」。

节点分别使用 `build_planner_llm()` / `build_answer_llm()` / `build_general_chat_llm()`（见 `app/llm/qwen.py`）；温度可通过 `QWEN_PLANNER_TEMPERATURE` 等环境变量调整（见 `app/core/config.py`）。

## 6. 固定输出 JSON（`ChatResponse`）

每轮终端打印的固定外壳字段包括：

- `request_id`、`session_id`、`resolved_session`（Phase 1 多轮上下文）
- `execution_steps`、`task_plan`
- `data_request`、`backend_data`（production / defect 路径）
- `tool_trace`、`result`、`answer`、`error`

`result` 为 `type=object`，含 `generated_at` 与 `data.timestamp`（详见 `app/schemas/result.py`）。

## 7. 整体架构（简图）

```text
                    ┌─────────────────────────────────────┐
                    │  CLI / run_agent_turn (runner)        │
                    │  组装 ChatResponse + 可选调试落盘    │
                    └──────────────────┬──────────────────┘
                                       │
                    ┌──────────────────▼──────────────────┐
                    │  LangGraph (build_agent_graph)      │
                    │  state: AgentState                  │
                    └──────────────────┬──────────────────┘
         ┌─────────────────────────────┴─────────────────────────────┐
┌────────▼────────┐                                         ┌────────▼────────┐
│ math_expression │                                         │ production_     │
│ planner→orch→   │                                         │ analysis        │
│ execute_math→   │                                         │ planner→orch→   │
│ finalize→END    │                                         │ data_fetch→     │
│                 │                                         │ compute→        │
│                 │                                         │ answer→END      │
└────────┬────────┘                                         └────────┬────────┘
         │  tools: math_safe + calculator                         │  mock_backend
         │  skills: math_expression                             │
         └─────────────────────────┬─────────────────────────────┘
                                   ▼
                    ┌──────────────────────────────┐
                    │  schemas / llm / core        │
                    └──────────────────────────────┘
```

`general_chat`（图中未另列一列，避免过宽）：`planner`（或规则快路径，不调 Planner）→ `general_chat` 节点（仅 LLM 文本）→ END。

## 8. 项目结构与职责

**逐项说明（每个目录与 `app` 下各文件）**见 [`docs/PROJECT_LAYOUT.md`](docs/PROJECT_LAYOUT.md)；下表为便于速览的精简树。

```text
docs/
  PROJECT_LAYOUT.md          # 目录与文件全量说明（与 §8 互补）
config/
  skills.yaml               # Skill 注册表（GET /skills）
.cursor/
  skills/
    math-expression/
      SKILL.md                # Cursor Skill：math_expression 契约与说明
app/
  main.py                     # FastAPI app 入口（create_app）
  agent/
    runner.py                 # run_agent_turn：跑图、组装 ChatResponse、触发调试落盘
  adapters/
    backend.py                # mock / HTTP 统一取数
  api/
    routes/chat.py            # /chat、/skills、/healthz
  cli.py                      # 交互式 CLI（默认自然语言输出，可 --json）
  core/
    config.py                 # AppSettings、get_settings、app_settings_for_testing（单测隔离 .env）
    debug_dump.py             # 中间 JSON 写临时目录 + 按请求数清理
  graph/
    state.py                  # LangGraph 状态
    nodes.py                  # Planner / Orchestrator / DataFetch / Compute / Answer
    builder.py                # 编译图与路由
  operators/
    production.py             # production 路径确定性指标计算
    defect.py                 # defect_detection 路径缺陷统计
  llm/
    qwen.py                   # Qwen 工厂 + extract_text_from_llm_message
  schemas/                    # TaskPlan、PlannerDecision、Result、ChatResponse 等契约
  services/
    mock_backend.py
    mock_defect_backend.py
    db_backend.py             # DB stub（Phase 2）
  skills/
    registry.py               # 加载 skills.yaml
    math_expression.py
  tools/
    calculator.py
    math_safe.py
data_example/
  mock_batch_001.json         # 瓶盖检测 log 样例
  README.md
tests/
  test_planner_decision.py
  test_production_operators.py
  test_defect_operators.py
  test_defect_flow.py
```

## 9. FastAPI 入口

安装 API 依赖：

```bash
pip install -e ".[api]"
```

运行带 FastAPI 的单测（`/chat` 等）同样需要上述依赖：

```bash
pip install -e ".[api]"
python -m unittest discover -s tests -p "test_*.py"
```

启动服务：

```bash
uvicorn app.main:app --host 0.0.0.0 --port 8000 --reload
```

接口：

- `POST /chat`
  - 请求体：`{"message":"M001 今天效率如何","request_id":"optional-id"}`
  - 返回：成功时为固定 `ChatResponse`；`run_agent_turn` 在**线程池**中执行，**该路径上的异常在路由内捕获**并返回 `{"error":"internal_error",...}`（与 `app/main.py` 中全局 500 形态一致，含 `request_id`），因为线程内异常通常**不会**冒泡到 ASGI 层的全局 `exception_handler`。
- `GET /skills`：返回 `config/skills.yaml` 注册表（治理/文档）
- `GET /healthz`：健康检查

**422 / 500**：校验失败返回 `{"error":"validation_error",...}`；服务内部错误返回 `{"error":"internal_error",...}`。调试时可设 `INDUSTRIAL_AGENT_DEBUG_ERRORS=1`（或 `true` / `yes`）在 500 响应中附带 `detail`。

### 生产数据 HTTP 后端（可选）

| 变量 | 说明 |
|------|------|
| `BACKEND_MODE` | `mock`（默认）或 `http` |
| `BACKEND_BASE_URL` | `http` 模式下必填，如 `https://your-api.example.com` |
| `BACKEND_FETCH_PATH` | 默认 `/api/v1/production/batch-data` |
| `BACKEND_TIMEOUT_SECONDS` | HTTP 超时（秒） |
| `BACKEND_MAX_RETRIES` | 失败重试次数 |

约定：`POST {BASE}{PATH}`，请求体为 `DataRequest` 的 JSON，响应体为可解析为 `BackendData` 的 JSON。

### LangSmith（可选）

LangChain 会读取进程环境变量，例如：`LANGCHAIN_TRACING_V2=true`、`LANGSMITH_API_KEY=...`。详见 [LangSmith 文档](https://docs.smith.langchain.com/)。

<a id="sec-10-dump"></a>

## 10. 调试 JSON 落盘（默认开启）

**交叉参考**：[第 2 节](#sec-02-config)（`.env` 与通义 API）、[第 12 节](#sec-12-faq)（未配置/落盘找不着文件等排查）。

每轮在 `run_agent_turn` 末尾将关键中间产物写入**当前工作目录**下的文件夹（按 `request_id` 分子目录）：

- **默认根目录**：`<cwd>/industrial-agent-debug/<request_id>/`
- 即从项目根目录运行 CLI 时，一般为 `D:\ggagent\industrial-agent-debug\...`（以你本机路径为准）。
- 可通过 **`INDUSTRIAL_AGENT_DUMP_DIR`** 改为任意绝对或相对路径（例如仍想写到系统临时目录时可自行指定）。

**常见文件名**

- `00_run_summary.json`（耗时、`intent`、是否成功等摘要）
- `01_task_plan.json`
- `02_data_request.json`
- `03_backend_data.json`
- `04_tool_trace.json`
- `05_execution_steps.json`
- `06_result.json`
- `07_production_analysis_payload.json`（仅 production 路径）
- `99_chat_response.json`

**环境变量**

| 变量 | 作用 |
|------|------|
| `INDUSTRIAL_AGENT_DUMP_JSON=0` | 关闭落盘 |
| `INDUSTRIAL_AGENT_DUMP_DIR` | 自定义落盘根目录（不设则使用 `<cwd>/industrial-agent-debug`） |
| `INDUSTRIAL_AGENT_DUMP_RETAIN` | 保留最近 N 个请求目录（默认 `200`；`<=0` 不清理） |
| `INDUSTRIAL_AGENT_DEBUG_ERRORS` | 设为 `1` / `true` / `yes` 时，500 响应（含 `POST /chat` 与全局处理器）附带 `detail`（仅调试） |

## 11. 基础测试

当前内置 `unittest` 用例（不依赖 pytest 插件）。**含 FastAPI 路由**的用例需先安装 `".[api]"`（见上文第 9 节）。

```bash
python -m unittest discover -s tests -p "test_*.py"
```

覆盖点（节选）：

- `PlannerDecision` 的按 intent 结构校验
- production 算子的指标计算与 payload 组装
- **端到端（math）**：`tests/test_e2e_math_mocked.py` Mock Planner/Answer LLM，**无需** `DASHSCOPE_API_KEY` 即可跑通 `1+1` 全链路
- `POST /chat` 成功、校验 422、线程内失败转 **500 JSON**（`internal_error`）
- 后端适配器 `mock` / `http`（`http` 用例通过 `app_settings_for_testing` 避免被本机 `.env` 干扰）

### 下一步（在「真实 HTTP 后端」放到最后的前提下）

1. **扩充 Mock 端到端**：在 `test_e2e_*_mocked.py` 中为 `production_analysis` / `general_chat` 增加类似用例（仍不接网）。
2. **黄金用例表**：用 JSON/YAML 固化「输入 → 期望 intent / 关键字段」，与 `unittest` 或脚本断言对齐。
3. **CI**：在流水线中执行 `python -m unittest discover ...`（可选再加 ruff）。
4. **最后再上后端**：HTTP Adapter、联调、`BACKEND_MODE=http`（与此前约定一致）。

<a id="sec-12-faq"></a>

## 12. 常见问题

**交叉参考**：[第 2 节](#sec-02-config)（通义与 `.env`）、[第 10 节](#sec-10-dump)（`industrial-agent-debug` 根目录、文件名、关闭落盘等）。

### 回答像「没连上模型」或提示未配置通义

- 先按 [第 2 节](#sec-02-config) 检查 **`.env`** 与 `DASHSCOPE_API_KEY`；改后**重启** CLI/uvicorn。
- 按 [第 10 节](#sec-10-dump) 在 `<cwd>/industrial-agent-debug/<request_id>/` 打开 **`99_chat_response.json`**，看 `execution_steps` 与 `answer`；未落盘时检查 [第 10 节环境变量表](#sec-10-dump) 中的 `INDUSTRIAL_AGENT_DUMP_JSON`、`INDUSTRIAL_AGENT_DUMP_DIR`（根目录以**运行命令时的当前工作目录**为准）。

### `python -m app.cli` 提示找不到 Python（Windows）

若出现 `Python was not found...` 并指向 Microsoft Store，多半是 **App execution aliases** 抢占了 `python.exe`。

- 安装 Python 3.11 并勾选加入 PATH，或关闭别名中的 `python.exe` / `python3.exe`
- 重新打开终端后执行 `python --version`

### `industrial-agent` 命令找不到

- 优先使用 `python -m app.cli`
- 确认与 `pip install -e .` 使用的是**同一虚拟环境**
