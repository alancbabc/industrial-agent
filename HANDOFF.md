# HANDOFF

## 项目概览

- 项目名：`industrial-agent`
- 目标：工业场景 Agent 最小 demo，固定 JSON 输出，支持 `math_expression` 与 `production_analysis`
- 技术栈：Python 3.11 / LangChain 1.2 / LangGraph 1.1 / langchain-openai 1.1 / Qwen(DashScope OpenAI 兼容)

## 当前已完成能力

- 固定输出协议：`ChatResponse`
  - `request_id` / `execution_steps` / `task_plan` / `data_request` / `backend_data` / `tool_trace` / `result` / `answer` / `error`
- 双路径能力：
  - `math_expression`：安全算术求值（Skill + Tool）
  - `production_analysis`：Planner 生成执行计划 + `DataRequest(required_fields)`，通过 mock 后端返回数据，再由 Analyzer 输出自然语言
- LangGraph 编排已完成，CLI 可交互运行
- README 已补充整体架构与目录职责

## 运行方式（新设备）

1. 安装 Python 3.11
2. 安装依赖
   - `pip install -e .`
3. 环境变量
   - 复制 `.env.example` 为 `.env`
   - 填写 `DASHSCOPE_API_KEY`
   - 可选：`QWEN_MODEL`（默认 `qwen-plus`）
4. 启动
   - `python -m app.cli`
   - 或 `industrial-agent`

## 关键文件

- `app/cli.py`：CLI 入口
- `app/agent/runner.py`：单轮执行入口，组装 `ChatResponse`
- `app/graph/builder.py`：图结构与路由
- `app/graph/nodes.py`：Planner / Orchestrator / Execute / DataFetch / Analyzer / Finalize
- `app/graph/state.py`：`AgentState`
- `app/llm/qwen.py`：Qwen 客户端构造
- `app/services/mock_backend.py`：mock 后端取数
- `app/schemas/*`：所有固定 JSON schema
- `app/tools/*`、`app/skills/*`：math 工具链

## 当前架构（简）

- 入口：`CLI -> run_agent_turn -> LangGraph`
- `math_expression` 路径：
  - `planner -> orchestrator -> execute_math -> finalize`
- `production_analysis` 路径：
  - `planner -> orchestrator -> data_fetch(mock) -> analyzer`
- 两次 LLM：
  - 第一次：Planner（意图识别 + 结构化计划）
  - 第二次：自然语言回答生成（math 在 finalize，production 在 analyzer）

## 已知约束

- 生产分析后端当前是 mock；未接真实 API
- 目前两次 LLM 默认同模型（可后续拆成不同模型或温度）
- README 里的流程说明是最新事实来源

## 推荐下一步（优先级）

1. 将 `production_analysis` 的“计算逻辑”从 `analyzer` 拆到纯代码节点（`compute`）
2. 让第二次 LLM只做语言生成，不做数值计算（降低幻觉）
3. 给 `DataRequest.required_fields` 增加字段级校验与测试样例
4. 将 `mock_backend` 抽象成接口，后续平滑接入真实后端
5. 增加基础测试：
   - schema 校验测试
   - math 路径冒烟测试
   - production 路径（mock）冒烟测试

## 给接手 Cursor 的建议首条指令

```text
请先阅读 README.md 与 HANDOFF.md，确认当前双路径能力和固定 ChatResponse 协议。
先运行 python -m app.cli 做最小验证，再给出“compute 节点拆分”改造方案；
方案确认后再修改代码，并在提交前提供验证结果与风险点。
```

## 安全提醒

- 不要提交 `.env`
- 不要在日志中暴露 `DASHSCOPE_API_KEY`
