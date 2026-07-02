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

    def test_defect_requires_fields(self) -> None:
        with self.assertRaises(ValidationError):
            PlannerDecision(
                intent="defect_detection",
                analysis_goal="看缺陷",
                steps=[],
                required_fields=[],
            )

    def test_valid_defect(self) -> None:
        decision = PlannerDecision(
            intent="defect_detection",
            analysis_goal="上一批瓶盖 NG 情况",
            steps=[
                {"step": 1, "action": "fetch_data", "description": "取 log"},
                {"step": 2, "action": "compute", "description": "算指标"},
            ],
            required_fields=["batch_id", "ng_count", "defect_by_type"],
        )
        self.assertEqual(decision.intent, "defect_detection")
        self.assertEqual(len(decision.steps or []), 2)

