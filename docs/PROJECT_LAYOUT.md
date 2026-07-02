# 项目目录与文件说明

本文件按**仓库内随源码维护的目录**说明用途；`industrial-agent-debug/` 等为运行产物，见 [第 10 节](../README.md#sec-10-dump)（`README`）。**返回总览**：[`README.md`](../README.md)。

---

## 仓库根目录

| 文件 / 目录 | 作用 |
|-------------|------|
| `README.md` | 主文档：安装、配置、运行、API、调试落盘、测试与常见问题。 |
| `pyproject.toml` | 包元数据、依赖（`[project]` / `[project.optional-dependencies]`）、入口 `industrial-agent`、`hatch` 打包、Ruff / Pyright 等工具配置。 |
| `HANDOFF.md` | 接手指南：已具备能力、运行步骤、与外部协作约定（偏内部备忘）。与 `README` 有重叠，更偏**交接/协作**速记。 |
| `.gitignore` | 当前忽略**调试落盘**目录等（如 `industrial-agent-debug/`），避免将本地 JSON 提交入库。 |
| `.env.example` | 环境变量**模板**（通义、后端、可选会话 ID 等）；复制为根目录 **`.env`** 后填写，应用通过 `app/core/config.py` 的 `AppSettings` 加载。 |
| **`.env`** | 本机**私有**配置（含 API Key），**勿提交**；若不存在则通义相关配置为空，会走文档所述的失败回退。 |
| `docs/` | 补充型文档：[`BACKGROUND.md`](BACKGROUND.md)（业务与设备背景）、本文件（全量目录说明）。 |
| `config/` | 运行时可加载的配置（如 Skill 注册表），与 `app` 内代码解耦。 |
| `.cursor/` | Cursor 编辑器侧 Skill 等（给 IDE / Agent 阅读），不随 Python 包安装。 |
| `app/` | **主包**：Agent 图、LLM、API、领域 Schema、Adapter、Skill/Tool 实现。 |
| `tests/` | `unittest` 用例，与 `app` 模块对应。 |
| **`industrial-agent-debug/`** | **非源码**：`run_agent_turn` 在默认开启时写入的**调试 JSON**（按 `request_id` 分目录），路径随进程 `cwd` 变化；已被 `.gitignore` 排除。 |

---

## `config/`

| 文件 | 作用 |
|------|------|
| `skills.yaml` | Skill 注册表：名称、描述、委托链等；供 `GET /skills` 与 `app/skills/registry.py` 加载，便于治理与展示。 |

---

## `.cursor/skills/`

| 路径 | 作用 |
|------|------|
| `math-expression/SKILL.md` | Cursor 标准 Skill 说明：与 `math_expression` 意图、安全表达式契约、与 `app/skills/math_expression.py` 对齐。 |

---

## `app/`（主包）

### 包入口与可执行

| 文件 | 作用 |
|------|------|
| `__init__.py` | 包说明 docstring。 |
| `main.py` | FastAPI `create_app`、CORS/异常处理等；`uvicorn app.main:app` 的入口。 |
| `cli.py` | 交互式 CLI：读用户输入、调用 `run_agent_turn`、默认只打 `answer`，可选 `--json`。 |

### `app/agent/`

| 文件 | 作用 |
|------|------|
| `runner.py` | 组装 LangGraph 调用、合并状态为 `ChatResponse`、调用 `debug_dump` 落盘。 |
| `__init__.py` | 包标记。 |

### `app/api/`

| 文件 | 作用 |
|------|------|
| `routes/chat.py` | `POST /chat` 等：校验请求体、线程池里跑 `run_agent_turn`、统一错误体。 |
| `routes/__init__.py` | 路由子包。 |
| `__init__.py` | 包标记。 |

### `app/core/`

| 文件 | 作用 |
|------|------|
| `config.py` | `AppSettings` / `get_settings` / `app_settings_for_testing`：`.env`、通义、后端、温度等。 |
| `session_store.py` | Phase 1 **进程内**会话与 `context`（`batch_id` / `line_id` / `machine_id` 等）存储。 |
| `debug_dump.py` | 将每轮 `task_plan`、`tool_trace`、`99_chat_response` 等写入 `industrial-agent-debug/<request_id>/`。 |
| `__init__.py` | 包标记。 |

### `app/graph/`

| 文件 | 作用 |
|------|------|
| `state.py` | `AgentState`：贯穿 LangGraph 的 user_message、task_plan、tool_trace、result、error 等。 |
| `nodes.py` | 各**节点**实现：Planner、Orchestrator、math、取数、计算、产线/算术 Answer、`general_chat` 及失败恢复用 `_invoke_general_chat_reply` 等。 |
| `builder.py` | 编译 `StateGraph`、边与条件路由（`route_after_planner` 等）。 |
| `__init__.py` | 包标记。 |

### `app/llm/`

| 文件 | 作用 |
|------|------|
| `qwen.py` | 通义（DashScope OpenAI 兼容）`ChatOpenAI` 工厂；`build_planner_llm` / `build_answer_llm` / `build_general_chat_llm`；`extract_text_from_llm_message` 从 `AIMessage` 取纯文本。 |
| `__init__.py` | 包标记。 |

### `app/adapters/`

| 文件 | 作用 |
|------|------|
| `backend.py` | 统一**取数**入口：`BACKEND_MODE=mock` 走 `mock_backend`；`http` 则 HTTP 客户端按 `DataRequest` 拉取并解析为 `BackendData`。 |
| `__init__.py` | 包标记。 |

### `app/operators/`

| 文件 | 作用 |
|------|------|
| `production.py` | 产线路径的**纯代码**指标与观察结论、组装给 LLM 的 `production_analysis_payload`。 |
| `__init__.py` | 包标记。 |

### `app/services/`

| 文件 | 作用 |
|------|------|
| `mock_backend.py` | 本地 mock 的批次/产线样例数据，供 `mock` 模式与测试使用。 |
| `__init__.py` | 包标记。 |

### `app/schemas/`

Pydantic 模型：**前后端与图状态**的契约，避免散落 `dict` 猜测字段。

| 文件 | 作用 |
|------|------|
| `chat.py` | `ChatResponse`、`ExecutionStep`、`ToolTraceEntry` 等对外/落盘主结构。 |
| `chat_request.py` | HTTP 请求体：`message`、`request_id`、`session_id`、`context` 等。 |
| `planner_decision.py` | Planner 结构化输出（intent + 各 intent 子字段）。 |
| `task_plan.py` | `MathTaskPlan` / `ProductionTaskPlan` / `GeneralChatTaskPlan` 等。 |
| `data_request.py` | 取数请求：`required_fields`、意图等。 |
| `backend_data.py` | 后端/ mock 返回的数据形状。 |
| `result.py` | 统一定时型 `Result`（如算术数值、产线结果摘要）。 |
| `planning_output.py` | Planner 子结构（如 `PlanStep`）。 |
| `session_context.py` | 会话上下文字段定义。 |
| `api_error.py` | 统一 API 错误体字段（若与路由共用）。 |
| `__init__.py` | 包标记。 |

### `app/skills/`

| 文件 | 作用 |
|------|------|
| `math_expression.py` | **Skill**：解析/委托安全算术，调用 Tool 层；与 `config/skills.yaml`、`.cursor/.../SKILL.md` 一致。 |
| `registry.py` | 从 `skills.yaml` 加载注册表。 |
| `__init__.py` | 包标记。 |

### `app/tools/`

| 文件 | 作用 |
|------|------|
| `math_safe.py` | 对表达式做安全相关校验或预处理（与 Skill 链配合）。 |
| `calculator.py` | 实际求值/调用底层安全计算器。 |
| `__init__.py` | 包标记。 |

---

## `tests/`

| 文件 | 大致覆盖 |
|------|----------|
| `test_config.py` | `AppSettings` 与 `app_settings_for_testing`。 |
| `test_session_store.py` | 进程内 session / context。 |
| `test_planner_decision.py` | `PlannerDecision` 结构。 |
| `test_flow_intents.py` | Mock LLM 下的 math / production / general_chat 与失败恢复。 |
| `test_e2e_math_mocked.py` | 端到端 math 链（不连通义）。 |
| `test_math_safe.py` | 算式安全与工具。 |
| `test_production_operators.py` | 产线算子。 |
| `test_backend_adapter.py` | mock / http 适配器。 |
| `test_skill_registry.py` | `skills.yaml` 与 registry。 |
| `test_api_chat.py` | FastAPI `/chat`（需 `".[api]"`）。 |

---

## 阅读顺序建议

1. 先通读 [README.md](../README.md) 的「核心目标」与「三条业务路径」。  
2. 跑通 `python -m app.cli` 后，用 [§10 调试落盘](../README.md#sec-10-dump) 对照 `99_chat_response.json` 与 `app/graph/nodes.py`。  
3. 加新能力：从 `config/skills.yaml` + `app/skills/*` + `app/graph/*` 路由入手。

如本表与代码不一致，**以代码为准**；欢迎在本文件中提交修正。
