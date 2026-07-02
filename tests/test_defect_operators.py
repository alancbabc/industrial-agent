from __future__ import annotations

from unittest import TestCase

from app.operators.defect import (
    build_defect_metrics,
    build_defect_observations,
    build_defect_payload,
)
from app.schemas.backend_data import BackendData


class DefectOperatorsTest(TestCase):
    def _sample_backend(self) -> BackendData:
        return BackendData(
            batch_id="B202506301030",
            line_id="CAP-LINE-01",
            device_id="DETECTOR-01",
            total_caps=12,
            ok_count=8,
            ng_count=4,
            defect_rate=0.3333,
            defect_by_type={"scratch": 2, "dent": 1, "stain": 1},
            defect_by_camera={"camera_1": 0, "camera_2": 3, "camera_3": 1, "camera_4": 0},
            defect_by_row={"row_1": 1, "row_2": 2, "row_3": 1},
            defect_by_scan_pass={"pass_1": 1, "pass_2": 2, "pass_3": 1},
        )

    def test_build_defect_metrics(self) -> None:
        bd = self._sample_backend()
        metrics = build_defect_metrics(bd)
        self.assertEqual(metrics["ng_rate"], 0.3333)
        self.assertEqual(metrics["top_defect_type"], "scratch")
        self.assertEqual(metrics["worst_camera"], "camera_2")
        self.assertEqual(metrics["worst_camera_ng_count"], 3)

    def test_build_defect_observations(self) -> None:
        bd = self._sample_backend()
        metrics = build_defect_metrics(bd)
        obs = build_defect_observations(bd, metrics)
        self.assertTrue(any("B202506301030" in x for x in obs))
        self.assertTrue(any("33.33%" in x for x in obs))
        self.assertTrue(any("camera_2" in x for x in obs))

    def test_build_defect_payload(self) -> None:
        bd = self._sample_backend()
        payload = build_defect_payload(
            analysis_goal="上一批瓶盖缺陷情况",
            steps=[{"step": 1, "action": "fetch_data", "description": "获取检测 log"}],
            backend_data=bd,
            user_message="上一批 NG 怎么样",
        )
        self.assertEqual(payload["analysis_goal"], "上一批瓶盖缺陷情况")
        self.assertIn("metrics", payload)
        self.assertIn("llm_context", payload)
        self.assertIn("backend_summary", payload)
