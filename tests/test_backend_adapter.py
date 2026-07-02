"""后端适配层单测。"""

from __future__ import annotations

from unittest import TestCase
from unittest.mock import MagicMock, patch

from app.adapters.backend import fetch_backend_data, fetch_production_backend_data
from app.core.config import app_settings_for_testing
from app.schemas.data_request import DataRequest


class BackendAdapterTest(TestCase):
    def test_mock_mode_production(self) -> None:
        req = DataRequest(
            request_id="r",
            intent="production_analysis",
            required_fields=["machine_id"],
        )
        s = app_settings_for_testing(
            dashscope_api_key="k",
            backend_mode="mock",
        )
        bd = fetch_production_backend_data(req, settings=s)
        self.assertEqual(bd.machine_id, "M001")

    def test_mock_mode_defect(self) -> None:
        req = DataRequest(
            request_id="r",
            intent="defect_detection",
            required_fields=["batch_id", "total_caps", "ng_count", "defect_rate"],
        )
        s = app_settings_for_testing(
            dashscope_api_key="k",
            backend_mode="mock",
        )
        bd = fetch_backend_data(req, settings=s)
        self.assertEqual(bd.batch_id, "B202506301030")
        self.assertEqual(bd.total_caps, 12)
        self.assertEqual(bd.ng_count, 4)

    def test_http_mode_requires_base_url(self) -> None:
        req = DataRequest(
            request_id="r",
            intent="production_analysis",
            required_fields=["machine_id"],
        )
        s = app_settings_for_testing(
            dashscope_api_key="k",
            backend_mode="http",
            backend_base_url="",
        )
        with self.assertRaises(ValueError):
            fetch_production_backend_data(req, settings=s)

    def test_db_mode_fetches_detection_stats(self) -> None:
        from pathlib import Path

        from app.services import db_backend

        snippet = (
            Path(__file__).resolve().parents[1] / "data_example" / "log_snippet.txt"
        )
        lines = snippet.read_text(encoding="utf-8").splitlines(keepends=True)
        dsn = "sqlite:///:memory:"
        with db_backend.connect(dsn) as conn:
            db_backend.insert_raw_log_lines(conn, "log_snippet.txt", lines)

        req = DataRequest(
            request_id="r",
            intent="defect_detection",
            required_fields=["detection_stats", "total_caps", "ng_count"],
        )
        s = app_settings_for_testing(
            dashscope_api_key="k",
            backend_mode="db",
            db_dsn=dsn,
            db_log_source_file="log_snippet.txt",
        )
        bd = fetch_backend_data(req, settings=s)
        self.assertIsNotNone(bd.detection_stats)
        assert bd.detection_stats is not None
        self.assertEqual(bd.detection_stats["overall"]["total_caps"], 24)
        self.assertEqual(bd.detection_stats["overall"]["ng_count"], 1)
        self.assertEqual(len(bd.detection_stats["by_group"]), 2)
        self.assertEqual(len(bd.detection_stats["by_camera"]), 4)

    def test_db_mode_fetches_from_sqlite(self) -> None:
        from pathlib import Path

        from app.services import db_backend

        snippet = (
            Path(__file__).resolve().parents[1] / "data_example" / "log_snippet.txt"
        )
        lines = snippet.read_text(encoding="utf-8").splitlines(keepends=True)
        dsn = "sqlite:///:memory:"
        with db_backend.connect(dsn) as conn:
            db_backend.insert_raw_log_lines(conn, "log_snippet.txt", lines)

        req = DataRequest(
            request_id="r",
            intent="defect_detection",
            required_fields=["batch_id", "total_caps", "ng_count"],
            batch_id="B3334",
        )
        s = app_settings_for_testing(
            dashscope_api_key="k",
            backend_mode="db",
            db_dsn=dsn,
            db_log_source_file="log_snippet.txt",
        )
        bd = fetch_backend_data(req, settings=s)
        self.assertEqual(bd.batch_id, "B3334")
        self.assertEqual(bd.total_caps, 12)
        self.assertEqual(bd.ng_count, 0)

    @patch("app.adapters.backend.httpx.Client")
    def test_http_mode_posts(self, mock_client_cls: MagicMock) -> None:
        mock_resp = MagicMock()
        mock_resp.json.return_value = {"machine_id": "HTTP-1", "output_count": 42}
        mock_resp.raise_for_status = MagicMock()
        inst = MagicMock()
        inst.post.return_value = mock_resp
        mock_client_cls.return_value.__enter__.return_value = inst

        req = DataRequest(
            request_id="r1",
            intent="production_analysis",
            required_fields=["machine_id", "output_count"],
        )
        s = app_settings_for_testing(
            dashscope_api_key="k",
            backend_mode="http",
            backend_base_url="https://api.example.com",
            backend_fetch_path="/batch",
        )
        bd = fetch_production_backend_data(req, settings=s)
        self.assertEqual(bd.machine_id, "HTTP-1")
        self.assertEqual(bd.output_count, 42)
        inst.post.assert_called_once()
        args, _kwargs = inst.post.call_args
        self.assertEqual(args[0], "https://api.example.com/batch")
