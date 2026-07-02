"""检测 log 解析器单测。"""

from __future__ import annotations

from datetime import datetime
from pathlib import Path
from unittest import TestCase

from app.services.detection_log_parser import (
    build_detection_records,
    filter_caps,
    normalize_to_cap_records,
    parse_yolo_line,
)
from app.services.log_event_parser import TZ_CN

_SNIPPET = Path(__file__).resolve().parents[1] / "data_example" / "log_snippet.txt"


class DetectionLogParserTest(TestCase):
    def test_parse_yolo_ok_line(self) -> None:
        raw = (
            "2026-06-14 02:45:51.516 INFO  [9400] [YOLODetector::doWork@301] "
            "相机 DA8352810 触发ID 3334 检测完成，isOK = 1, 结果 = OK"
        )
        parsed = parse_yolo_line(raw)
        assert parsed is not None
        self.assertEqual(parsed.trigger_id, 3334)
        self.assertEqual(parsed.camera_uuid, "DA8352810")
        self.assertTrue(parsed.is_ok)

    def test_parse_yolo_ng_line(self) -> None:
        raw = (
            "2026-06-14 02:46:14.805 INFO  [9400] [YOLODetector::doWork@301] "
            "相机 DA8352862 触发ID 3339 检测完成，isOK = 0, 结果 = HD"
        )
        parsed = parse_yolo_line(raw)
        assert parsed is not None
        self.assertFalse(parsed.is_ok)
        self.assertEqual(parsed.result_codes, ("HD",))

    def test_parse_yolo_multi_defect(self) -> None:
        raw = (
            "2026-06-14 03:07:52.122 INFO  [9400] [YOLODetector::doWork@301] "
            "相机 DA8352821 触发ID 3523 检测完成，isOK = 0, 结果 = HD, HD, HD, HD"
        )
        parsed = parse_yolo_line(raw)
        assert parsed is not None
        self.assertEqual(parsed.result_codes, ("HD", "HD", "HD", "HD"))

    def test_normalize_snippet_batches(self) -> None:
        lines = _SNIPPET.read_text(encoding="utf-8").splitlines()
        records = normalize_to_cap_records(lines)
        batch_ids = sorted({r["batch_id"] for r in records})
        group_ids = sorted({r["group_id"] for r in records})
        self.assertEqual(batch_ids, ["B3334", "B3337"])
        self.assertEqual(group_ids, ["G3334", "G3337"])
        self.assertEqual(len([r for r in records if r["batch_id"] == "B3334"]), 12)
        ng = [r for r in records if r["batch_id"] == "B3337" and r["result"] == "NG"]
        self.assertEqual(len(ng), 1)
        self.assertEqual(ng[0]["defects"], [{"type": "HD"}])
        self.assertEqual(ng[0]["camera_uuid"], "DA8352862")
        self.assertEqual(ng[0]["scan_pass"], 3)
        self.assertNotIn("camera_id", ng[0])

    def test_build_detection_records_golden(self) -> None:
        lines = _SNIPPET.read_text(encoding="utf-8").splitlines()
        result = build_detection_records(lines)
        self.assertEqual(len(result.caps), 24)
        self.assertEqual(len(result.scans), 6)
        self.assertEqual(len(result.groups), 2)

        cap = next(
            c for c in result.caps if c["trigger_id"] == 3334 and c["camera_uuid"] == "DA8352810"
        )
        self.assertEqual(cap["latency_trigger_to_receive_ms"], 151)
        self.assertEqual(cap["latency_receive_to_detect_ms"], 1)
        self.assertEqual(cap["latency_todetect_to_result_ms"], 747)
        self.assertEqual(cap["group_id"], "G3334")
        self.assertEqual(cap["scan_id"], "S3334")
        self.assertEqual(cap["scan_pass"], 1)

        scan = next(s for s in result.scans if s["trigger_id"] == 3334)
        self.assertEqual(scan["yolo_infer_ms"], 741)
        self.assertEqual(scan["yolo_image_count"], 4)

        group = next(g for g in result.groups if g["group_id"] == "G3334")
        self.assertEqual(group["cap_count"], 12)
        self.assertEqual(group["trigger_ids"], [3334, 3335, 3336])

    def test_filter_caps_by_time_range(self) -> None:
        lines = _SNIPPET.read_text(encoding="utf-8").splitlines()
        caps = build_detection_records(lines).caps
        start = datetime(2026, 6, 14, 2, 46, 0, tzinfo=TZ_CN)
        end = datetime(2026, 6, 14, 2, 47, 0, tzinfo=TZ_CN)
        filtered = filter_caps(caps, time_range_start=start, time_range_end=end)
        self.assertTrue(all(start <= datetime.fromisoformat(c["timestamp"]) <= end for c in filtered))
        self.assertLess(len(filtered), len(caps))
