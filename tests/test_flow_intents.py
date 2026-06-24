"""端到端意图路径测试：mock LLM，不访问网络。"""

from __future__ import annotations

import os
from unittest import TestCase
from unittest.mock import MagicMock, patch

from langchain_core.messages import AIMessage

from app.agent.runner import run_agent_turn
from app.schemas.planner_decision import PlannerDecision
from app.schemas.planning_output import PlanStep


def _planner_llm_math() -> MagicMock:
    llm = MagicMock()
    structured = MagicMock()
    structured.invoke.return_value = PlannerDecision(
        intent="math_expression",
        expression="1+1",
    )
    llm.with_structured_output.return_value = structured
    return llm


def _planner_llm_production() -> MagicMock:
    llm = MagicMock()
    structured = MagicMock()
    structured.invoke.return_value = PlannerDecision(
        intent="production_analysis",
        analysis_goal="查看 M001 效率",
        steps=[
            PlanStep(step=1, action="fetch_data", description="获取生产数据"),
            PlanStep(step=2, action="compute", description="计算指标"),
        ],
        required_fields=["machine_id", "output_count", "target_output"],
    )
    llm.with_structured_output.return_value = structured
    return llm


def _planner_llm_chat() -> MagicMock:
    llm = MagicMock()
    structured = MagicMock()
    structured.invoke.return_value = PlannerDecision(
        intent="general_chat",
        message="你好",
    )
    llm.with_structured_output.return_value = structured
    return llm


def _answer_llm(text: str) -> MagicMock:
    llm = MagicMock()
    llm.invoke.return_value = AIMessage(content=text)
    return llm


class FlowIntentsTest(TestCase):
    def setUp(self) -> None:
        os.environ["INDUSTRIAL_AGENT_DUMP_JSON"] = "0"

    def tearDown(self) -> None:
        os.environ.pop("INDUSTRIAL_AGENT_DUMP_JSON", None)

    @patch("app.agent.runner.dump_turn_artifacts")
    @patch("app.graph.nodes.build_answer_llm")
    @patch("app.graph.nodes.build_planner_llm")
    def test_math_expression_path(
        self,
        mock_planner: MagicMock,
        mock_answer: MagicMock,
        _dump: MagicMock,
    ) -> None:
        mock_planner.return_value = _planner_llm_math()
        mock_answer.return_value = _answer_llm("1+1 等于 2。")
        resp = run_agent_turn("1+1", request_id="ut-math")
        self.assertIsNotNone(resp.task_plan)
        self.assertEqual(resp.task_plan.intent, "math_expression")  # type: ignore[union-attr]
        self.assertIn("2", resp.answer)
        self.assertIsNone(resp.error)

    @patch("app.agent.runner.dump_turn_artifacts")
    @patch("app.graph.nodes.build_answer_llm")
    @patch("app.graph.nodes.build_planner_llm")
    def test_production_analysis_path(
        self,
        mock_planner: MagicMock,
        mock_answer: MagicMock,
        _dump: MagicMock,
    ) -> None:
        mock_planner.return_value = _planner_llm_production()
        mock_answer.return_value = _answer_llm("根据数据，产出达成率约 83.33%。")
        resp = run_agent_turn("M001 今天效率如何", request_id="ut-prod")
        self.assertIsNotNone(resp.task_plan)
        self.assertEqual(resp.task_plan.intent, "production_analysis")  # type: ignore[union-attr]
        self.assertIsNotNone(resp.data_request)
        self.assertIsNotNone(resp.backend_data)
        self.assertIsNotNone(resp.result)
        self.assertTrue(resp.answer)
        self.assertIsNone(resp.error)

    @patch("app.agent.runner.dump_turn_artifacts")
    @patch("app.graph.nodes.build_general_chat_llm")
    @patch("app.graph.nodes.build_planner_llm")
    def test_general_chat_path(
        self,
        mock_planner: MagicMock,
        mock_chat: MagicMock,
        _dump: MagicMock,
    ) -> None:
        mock_planner.return_value = _planner_llm_chat()
        mock_chat.return_value = _answer_llm("你好，我是工业助手，有什么可以帮你？")
        resp = run_agent_turn("你好", request_id="ut-chat")
        self.assertIsNotNone(resp.task_plan)
        self.assertEqual(resp.task_plan.intent, "general_chat")  # type: ignore[union-attr]
        self.assertTrue(resp.answer)
        self.assertIsNone(resp.error)

    @patch("app.agent.runner.dump_turn_artifacts")
    @patch("app.graph.nodes.build_general_chat_llm")
    @patch("app.graph.nodes.build_planner_llm")
    def test_general_chat_greeting_skips_planner_llm(
        self,
        mock_planner_factory: MagicMock,
        mock_chat: MagicMock,
        _dump: MagicMock,
    ) -> None:
        """日常寒暄走规则快路径，不调用规划 LLM，仍调用对话 LLM。"""
        mock_chat.return_value = _answer_llm("你好呀，我是工业助手，需要算什么或查哪台设备？")
        resp = run_agent_turn("你好呀", request_id="ut-chat-fast")
        mock_planner_factory.assert_not_called()
        self.assertEqual(resp.task_plan.intent, "general_chat")  # type: ignore[union-attr]
        self.assertTrue(resp.answer)
        self.assertIsNone(resp.error)

    @patch("app.agent.runner.dump_turn_artifacts")
    @patch("app.graph.nodes.build_general_chat_llm")
    @patch("app.graph.nodes.run_math_expression_skill")
    @patch("app.graph.nodes.build_planner_llm")
    def test_math_skill_failure_falls_back_to_llm(
        self,
        mock_planner: MagicMock,
        mock_skill: MagicMock,
        mock_fallback_llm: MagicMock,
        _dump: MagicMock,
    ) -> None:
        """算式路径 Skill 失败时，用通用对话 LLM 生成答复并清除 error。"""
        mock_planner.return_value = _planner_llm_math()
        mock_skill.side_effect = ValueError("unsafe expr")
        fb = MagicMock()
        fb.invoke.return_value = AIMessage(content="这次没法自动算出来，请换个写法试试。")
        mock_fallback_llm.return_value = fb
        resp = run_agent_turn("1+1", request_id="ut-math-fail")
        self.assertIn("没法", resp.answer)
        self.assertIsNone(resp.error)

    @patch("app.agent.runner.dump_turn_artifacts")
    @patch("app.graph.nodes.build_general_chat_llm")
    @patch("app.graph.nodes.fetch_production_backend_data")
    @patch("app.graph.nodes.build_planner_llm")
    def test_production_fetch_failure_falls_back_to_llm(
        self,
        mock_planner: MagicMock,
        mock_fetch: MagicMock,
        mock_fallback_llm: MagicMock,
        _dump: MagicMock,
    ) -> None:
        """取数失败时，answer 节点用通用对话 LLM 兜底。"""
        mock_planner.return_value = _planner_llm_production()
        mock_fetch.side_effect = RuntimeError("network down")
        fb = MagicMock()
        fb.invoke.return_value = AIMessage(content="暂时拿不到产线数据，请稍后再问。")
        mock_fallback_llm.return_value = fb
        resp = run_agent_turn("M001 今天效率如何", request_id="ut-prod-fail")
        self.assertIn("数据", resp.answer)
        self.assertIsNone(resp.error)
