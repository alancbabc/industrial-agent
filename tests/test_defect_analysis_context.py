"""缺陷 LLM 上下文组装单测。"""

from __future__ import annotations

from pathlib import Path
from unittest import TestCase

from app.operators.detection_stats import build_detection_stats
from app.prompts.defect_analysis_context import (
    build_fault_analysis_prompt,
    build_llm_stats_view,
    load_project_background,
)
from app.services.detection_log_parser import build_detection_records

_SNIPPET = Path(__file__).resolve().parents[1] / "data_example" / "log_snippet.txt"


class DefectAnalysisContextTest(TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        lines = _SNIPPET.read_text(encoding="utf-8").splitlines()
        cls.records = build_detection_records(lines)
        cls.stats = build_detection_stats(
            cls.records.caps,
            scans=cls.records.scans,
            groups=cls.records.groups,
        )

    def test_load_project_background(self) -> None:
        bg = load_project_background()
        self.assertIn("五粮液", bg)
        self.assertIn("HD", bg)
        self.assertIn("4 台相机", bg)

    def test_llm_stats_view_ng_only_caps(self) -> None:
        view = build_llm_stats_view(self.stats)
        self.assertEqual(len(view["ng_caps"]), 1)
        self.assertEqual(view["ok_caps_summary"]["ok_count"], 23)
        self.assertIn("by_scan", view)
        self.assertIn("caps_truncation_note", view)

    def test_fault_analysis_prompt_sections(self) -> None:
        payload = {
            "analysis_goal": "分析 NG 原因",
            "steps": [{"step": 1, "action": "fetch_data", "description": "取数"}],
            "metrics": {"detection_stats": self.stats, "ng_rate": 0.0417},
            "observations": ["共检测 24 个瓶盖，NG 1 个。"],
        }
        prompt = build_fault_analysis_prompt(payload, "该时段 NG 原因？")
        self.assertIn("## 项目背景与领域知识", prompt)
        self.assertIn("## 四维度统计数据", prompt)
        self.assertIn("## 系统预计算观察结论", prompt)
        self.assertIn("ng_caps", prompt)
        self.assertIn("DA8352862", prompt)
