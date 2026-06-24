"""端到端回归：Mock Planner / Answer LLM，无需 DASHSCOPE_API_KEY。"""

from __future__ import annotations

import os
import unittest
from unittest.mock import MagicMock, patch

from app.agent.runner import run_agent_turn
from app.core.session_store import clear_session
from app.schemas.planner_decision import PlannerDecision


def _fake_planner_llm() -> MagicMock:
    decision = PlannerDecision(intent="math_expression", expression="1+1")
    structured = MagicMock()
    structured.invoke.return_value = decision
    llm = MagicMock()
    llm.with_structured_output.return_value = structured
    return llm


def _fake_answer_llm() -> MagicMock:
    out = MagicMock()
    out.content = "1+1 等于 2。"
    llm = MagicMock()
    llm.invoke.return_value = out
    return llm


class E2EMathMockedTest(unittest.TestCase):
    """数学路径：Planner → Skill → finalize，LLM 全部 Mock。"""

    def setUp(self) -> None:
        clear_session("ut-e2e-math")

    def tearDown(self) -> None:
        clear_session("ut-e2e-math")

    def test_math_1_plus_1_end_to_end(self) -> None:
        with (
            patch.dict(os.environ, {"INDUSTRIAL_AGENT_DUMP_JSON": "0"}, clear=False),
            patch("app.agent.runner.dump_turn_artifacts", return_value=[]),
            patch("app.graph.nodes.build_planner_llm", _fake_planner_llm),
            patch("app.graph.nodes.build_answer_llm", _fake_answer_llm),
        ):
            resp = run_agent_turn("1+1", session_id="ut-e2e-math")

        self.assertIsNone(resp.error)
        self.assertIsNotNone(resp.result)
        assert resp.result is not None
        dumped = resp.result.data.model_dump()
        self.assertEqual(dumped.get("value"), 2)
        self.assertIn("2", resp.answer)
