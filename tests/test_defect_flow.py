"""端到端 defect_detection 路径测试：mock LLM，不访问网络。"""

from __future__ import annotations

import os
from datetime import datetime, timedelta, timezone
from unittest import TestCase
from unittest.mock import MagicMock, patch

from langchain_core.messages import AIMessage

from app.agent.runner import run_agent_turn
from app.schemas.planner_decision import PlannerDecision
from app.schemas.planning_output import PlanStep

TZ_CN = timezone(timedelta(hours=8))


def _planner_llm_defect() -> MagicMock:
    llm = MagicMock()
    structured = MagicMock()
    structured.invoke.return_value = PlannerDecision(
        intent="defect_detection",
        analysis_goal="查看上一批瓶盖缺陷情况",
        steps=[
            PlanStep(step=1, action="fetch_data", description="获取检测 log"),
            PlanStep(step=2, action="compute", description="统计 NG 与缺陷类型"),
        ],
        required_fields=[
            "batch_id",
            "total_caps",
            "ng_count",
            "defect_rate",
            "defect_by_type",
            "defect_by_camera",
        ],
    )
    llm.with_structured_output.return_value = structured
    return llm


def _answer_llm(text: str) -> MagicMock:
    llm = MagicMock()
    llm.invoke.return_value = AIMessage(content=text)
    return llm


class DefectFlowTest(TestCase):
    def setUp(self) -> None:
        os.environ["INDUSTRIAL_AGENT_DUMP_JSON"] = "0"

    def tearDown(self) -> None:
        os.environ.pop("INDUSTRIAL_AGENT_DUMP_JSON", None)

    @patch("app.agent.runner.dump_turn_artifacts")
    @patch("app.graph.nodes.build_answer_llm")
    @patch("app.graph.nodes.build_planner_llm")
    def test_defect_detection_path(
        self,
        mock_planner: MagicMock,
        mock_answer: MagicMock,
        _dump: MagicMock,
    ) -> None:
        mock_planner.return_value = _planner_llm_defect()
        mock_answer.return_value = _answer_llm(
            "上一批共 12 个瓶盖，NG 4 个，不良率约 33.33%，主要缺陷为 scratch。",
        )
        resp = run_agent_turn("上一批瓶盖缺陷情况怎么样", request_id="ut-defect")
        self.assertIsNotNone(resp.task_plan)
        self.assertEqual(resp.task_plan.intent, "defect_detection")  # type: ignore[union-attr]
        self.assertIsNotNone(resp.data_request)
        self.assertEqual(resp.data_request.intent, "defect_detection")  # type: ignore[union-attr]
        self.assertIsNotNone(resp.backend_data)
        self.assertEqual(resp.backend_data.total_caps, 12)  # type: ignore[union-attr]
        self.assertIsNotNone(resp.result)
        self.assertTrue(resp.answer)
        self.assertIsNone(resp.error)

    @patch("app.agent.runner.dump_turn_artifacts")
    @patch("app.graph.nodes.build_general_chat_llm")
    @patch("app.graph.nodes.fetch_backend_data")
    @patch("app.graph.nodes.build_planner_llm")
    def test_defect_fetch_failure_falls_back_to_llm(
        self,
        mock_planner: MagicMock,
        mock_fetch: MagicMock,
        mock_fallback_llm: MagicMock,
        _dump: MagicMock,
    ) -> None:
        mock_planner.return_value = _planner_llm_defect()
        mock_fetch.side_effect = RuntimeError("db unavailable")
        fb = MagicMock()
        fb.invoke.return_value = AIMessage(content="暂时拿不到检测数据，请稍后再问。")
        mock_fallback_llm.return_value = fb
        resp = run_agent_turn("Camera2 今天 NG 多吗", request_id="ut-defect-fail")
        self.assertIn("数据", resp.answer)
        self.assertIsNone(resp.error)

    @patch("app.agent.runner.dump_turn_artifacts")
    @patch("app.graph.nodes.build_answer_llm")
    @patch("app.graph.nodes.build_planner_llm")
    def test_defect_with_time_range_and_detection_stats(
        self,
        mock_planner: MagicMock,
        mock_answer: MagicMock,
        _dump: MagicMock,
    ) -> None:
        llm = MagicMock()
        structured = MagicMock()
        structured.invoke.return_value = PlannerDecision(
            intent="defect_detection",
            analysis_goal="分析指定时段 NG",
            steps=[PlanStep(step=1, action="fetch_data", description="按时间取数")],
            required_fields=["detection_stats", "ng_count"],
            time_range_start=datetime(2026, 6, 14, 2, 46, 0, tzinfo=TZ_CN),
            time_range_end=datetime(2026, 6, 14, 2, 47, 0, tzinfo=TZ_CN),
        )
        llm.with_structured_output.return_value = structured
        mock_planner.return_value = llm
        mock_answer.return_value = _answer_llm("时段内 1 个 NG。")

        resp = run_agent_turn("2点46分到47分 NG 情况", request_id="ut-defect-tr")
        self.assertIsNotNone(resp.data_request)
        assert resp.data_request is not None
        self.assertIsNotNone(resp.data_request.time_range_start)
        self.assertIn("detection_stats", resp.data_request.required_fields)
