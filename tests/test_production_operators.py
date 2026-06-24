from __future__ import annotations

from datetime import datetime, timedelta, timezone
from unittest import TestCase

from app.operators.production import (
    build_production_metrics,
    build_production_observations,
    build_production_payload,
)
from app.schemas.backend_data import BackendData


class ProductionOperatorsTest(TestCase):
    def test_build_production_metrics(self) -> None:
        now = datetime(2026, 4, 6, 10, 0, 0, tzinfo=timezone.utc)
        bd = BackendData(
            machine_id="M001",
            machine_start_time=now - timedelta(hours=2),
            output_count=1200,
            downtime_minutes=30,
            target_output=1500,
        )
        metrics = build_production_metrics(bd, now=now)

        self.assertEqual(metrics["runtime_minutes"], 120.0)
        self.assertEqual(metrics["output_rate"], 0.8)
        self.assertEqual(metrics["availability_rate"], 0.75)

    def test_build_production_observations(self) -> None:
        bd = BackendData(machine_id="M001")
        metrics = {
            "runtime_minutes": 90.0,
            "output_rate": 0.8533,
            "availability_rate": 0.92,
        }
        obs = build_production_observations(bd, metrics)

        self.assertTrue(any("M001" in item for item in obs))
        self.assertTrue(any("90.0" in item for item in obs))
        self.assertTrue(any("85.33%" in item for item in obs))
        self.assertTrue(any("92.00%" in item for item in obs))

    def test_build_production_payload(self) -> None:
        now = datetime(2026, 4, 6, 10, 0, 0, tzinfo=timezone.utc)
        bd = BackendData(
            machine_id="M002",
            machine_start_time=now - timedelta(minutes=30),
            output_count=300,
            target_output=400,
        )
        payload = build_production_payload(
            analysis_goal="查看当前产线效率",
            steps=[{"step": 1, "action": "fetch_data", "description": "获取数据"}],
            backend_data=bd,
            now=now,
        )

        self.assertEqual(payload["analysis_goal"], "查看当前产线效率")
        self.assertIn("metrics", payload)
        self.assertIn("backend_summary", payload)
        self.assertIn("runtime_minutes", payload["metrics"])
        self.assertIn("output_rate", payload["metrics"])

