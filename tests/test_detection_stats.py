"""四维度检测统计单测。"""

from __future__ import annotations

from datetime import datetime
from pathlib import Path
from unittest import TestCase

from app.operators.detection_stats import build_detection_stats
from app.services.detection_log_parser import build_detection_records, filter_caps
from app.services.log_event_parser import TZ_CN

_SNIPPET = Path(__file__).resolve().parents[1] / "data_example" / "log_snippet.txt"


class DetectionStatsTest(TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        lines = _SNIPPET.read_text(encoding="utf-8").splitlines()
        cls.records = build_detection_records(lines)

    def test_overall_stats_full_snippet(self) -> None:
        stats = build_detection_stats(
            self.records.caps,
            scans=self.records.scans,
            groups=self.records.groups,
        )
        overall = stats["overall"]
        self.assertEqual(overall["total_caps"], 24)
        self.assertEqual(overall["ok_count"], 23)
        self.assertEqual(overall["ng_count"], 1)
        self.assertEqual(overall["ng_rate"], 0.0417)
        self.assertEqual(overall["defect_by_type"], {"HD": 1})
        self.assertEqual(overall["scan_count"], 6)
        self.assertEqual(overall["group_count"], 2)
        self.assertEqual(len(stats["by_scan"]), 6)

    def test_by_group_stats(self) -> None:
        stats = build_detection_stats(
            self.records.caps,
            scans=self.records.scans,
            groups=self.records.groups,
        )
        g3334 = stats["by_group"]["G3334"]
        g3337 = stats["by_group"]["G3337"]
        self.assertEqual(g3334["total_caps"], 12)
        self.assertEqual(g3334["ng_count"], 0)
        self.assertEqual(g3334["ng_rate"], 0.0)
        self.assertEqual(g3334["trigger_ids"], [3334, 3335, 3336])
        self.assertEqual(g3337["ng_count"], 1)
        self.assertEqual(g3337["defect_by_type"], {"HD": 1})

    def test_by_camera_stats(self) -> None:
        stats = build_detection_stats(
            self.records.caps,
            scans=self.records.scans,
            groups=self.records.groups,
        )
        cam = stats["by_camera"]["DA8352862"]
        self.assertEqual(cam["total_caps"], 6)
        self.assertEqual(cam["ng_count"], 1)
        self.assertAlmostEqual(cam["ng_rate"], 1 / 6, places=4)
        self.assertEqual(cam["defect_by_type"], {"HD": 1})

    def test_cap_summaries(self) -> None:
        stats = build_detection_stats(
            self.records.caps,
            scans=self.records.scans,
            groups=self.records.groups,
        )
        self.assertEqual(len(stats["caps"]), 24)
        ng_caps = [c for c in stats["caps"] if c["result"] == "NG"]
        self.assertEqual(len(ng_caps), 1)
        self.assertEqual(ng_caps[0]["camera_uuid"], "DA8352862")
        self.assertEqual(ng_caps[0]["trigger_id"], 3339)
        self.assertIn("latency_trigger_to_receive_ms", ng_caps[0])

    def test_time_range_filter(self) -> None:
        start = datetime(2026, 6, 14, 2, 46, 0, tzinfo=TZ_CN)
        end = datetime(2026, 6, 14, 2, 47, 0, tzinfo=TZ_CN)
        filtered = filter_caps(
            self.records.caps,
            time_range_start=start,
            time_range_end=end,
        )
        stats = build_detection_stats(
            filtered,
            scans=self.records.scans,
            groups=self.records.groups,
        )
        overall = stats["overall"]
        self.assertLess(overall["total_caps"], 24)
        self.assertEqual(overall["ng_count"], 1)
        self.assertEqual(len(stats["by_group"]), 1)
        self.assertEqual(list(stats["by_group"].keys()), ["G3337"])
