"""SQLite 缺陷 log 后端单测。"""

from __future__ import annotations

from pathlib import Path
from unittest import TestCase

from app.schemas.data_request import DataRequest
from app.services import db_backend

_SNIPPET = Path(__file__).resolve().parents[1] / "data_example" / "log_snippet.txt"
_SOURCE = "log_snippet.txt"


class DbBackendTest(TestCase):
    def setUp(self) -> None:
        self.dsn = "sqlite:///:memory:"
        self.lines = _SNIPPET.read_text(encoding="utf-8").splitlines(keepends=True)

    def test_raw_import_matches_source(self) -> None:
        with db_backend.connect(self.dsn) as conn:
            db_backend.insert_raw_log_lines(conn, _SOURCE, self.lines)
            rows = db_backend.fetch_raw_log_lines(conn, source_file=_SOURCE, limit=3)
        self.assertEqual(len(rows), 3)
        self.assertEqual(rows[0]["line_no"], 1)
        self.assertEqual(rows[0]["raw_line"], self.lines[0].rstrip("\n"))

    def test_fetch_defect_logs_batch_filter(self) -> None:
        with db_backend.connect(self.dsn) as conn:
            db_backend.insert_raw_log_lines(conn, _SOURCE, self.lines)

        req = DataRequest(
            request_id="r",
            intent="defect_detection",
            required_fields=["batch_id", "total_caps", "ng_count"],
            batch_id="B3337",
        )
        records = db_backend.fetch_defect_logs(
            req,
            dsn=self.dsn,
            source_file=_SOURCE,
        )
        self.assertEqual(len(records), 12)
        self.assertTrue(all(r["batch_id"] == "B3337" for r in records))
        self.assertEqual(sum(1 for r in records if r["result"] == "NG"), 1)

    def test_fetch_defect_logs_requires_dsn(self) -> None:
        req = DataRequest(
            request_id="r",
            intent="defect_detection",
            required_fields=["batch_id"],
        )
        with self.assertRaises(ValueError):
            db_backend.fetch_defect_logs(req, dsn="", source_file=_SOURCE)

    def test_materialize_and_reload(self) -> None:
        from app.services.detection_log_parser import build_detection_records

        with db_backend.connect(self.dsn) as conn:
            db_backend.insert_raw_log_lines(conn, _SOURCE, self.lines)
            records = build_detection_records(self.lines)
            db_backend.materialize_detection_records(conn, _SOURCE, records)

        req = DataRequest(
            request_id="r",
            intent="defect_detection",
            required_fields=["total_caps"],
        )
        detection = db_backend.fetch_detection_records(
            req,
            dsn=self.dsn,
            source_file=_SOURCE,
        )
        self.assertEqual(len(detection.caps), 24)
        self.assertEqual(len(detection.scans), 6)

    def test_group_id_filter(self) -> None:
        with db_backend.connect(self.dsn) as conn:
            db_backend.insert_raw_log_lines(conn, _SOURCE, self.lines)

        req = DataRequest(
            request_id="r",
            intent="defect_detection",
            required_fields=["ng_count", "detection_stats"],
            group_id="G3337",
        )
        records = db_backend.fetch_detection_records(req, dsn=self.dsn, source_file=_SOURCE)
        self.assertEqual(len(records.caps), 12)
        self.assertTrue(all(r["group_id"] == "G3337" for r in records.caps))
        self.assertEqual(len(records.scans), 3)
        self.assertEqual(len(records.groups), 1)

    def test_detection_stats_via_aggregate(self) -> None:
        from app.services import mock_defect_backend

        with db_backend.connect(self.dsn) as conn:
            db_backend.insert_raw_log_lines(conn, _SOURCE, self.lines)

        req = DataRequest(
            request_id="r",
            intent="defect_detection",
            required_fields=["detection_stats"],
        )
        detection = db_backend.fetch_detection_records(req, dsn=self.dsn, source_file=_SOURCE)
        aggregated = mock_defect_backend.aggregate_defect_records(
            detection.caps,
            scans=detection.scans,
            groups=detection.groups,
        )
        stats = aggregated["detection_stats"]
        self.assertEqual(stats["overall"]["total_caps"], 24)
        self.assertEqual(len(stats["by_group"]), 2)
        self.assertEqual(len(stats["by_camera"]), 4)
        self.assertEqual(len(stats["caps"]), 24)
