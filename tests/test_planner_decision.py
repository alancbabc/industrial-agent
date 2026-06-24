from __future__ import annotations

from unittest import TestCase

from pydantic import ValidationError

from app.schemas.planner_decision import PlannerDecision


class PlannerDecisionTest(TestCase):
    def test_math_expression_requires_expression(self) -> None:
        with self.assertRaises(ValidationError):
            PlannerDecision(intent="math_expression", expression="")

    def test_production_requires_fields(self) -> None:
        with self.assertRaises(ValidationError):
            PlannerDecision(
                intent="production_analysis",
                analysis_goal="看效率",
                steps=[],
                required_fields=[],
            )

    def test_valid_production(self) -> None:
        decision = PlannerDecision(
            intent="production_analysis",
            analysis_goal="看效率",
            steps=[
                {"step": 1, "action": "fetch_data", "description": "先取数据"},
                {"step": 2, "action": "compute", "description": "再算指标"},
            ],
            required_fields=["machine_id", "output_count"],
        )
        self.assertEqual(decision.intent, "production_analysis")
        self.assertEqual(len(decision.steps or []), 2)

    def test_valid_general_chat(self) -> None:
        decision = PlannerDecision(intent="general_chat", message="你好")
        self.assertEqual(decision.intent, "general_chat")

