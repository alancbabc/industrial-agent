"""后端适配层单测。"""

from __future__ import annotations

from unittest import TestCase
from unittest.mock import MagicMock, patch

from app.adapters.backend import fetch_production_backend_data
from app.core.config import app_settings_for_testing
from app.schemas.data_request import DataRequest


class BackendAdapterTest(TestCase):
    def test_mock_mode_uses_service(self) -> None:
        req = DataRequest(request_id="r", required_fields=["machine_id"])
        s = app_settings_for_testing(
            dashscope_api_key="k",
            backend_mode="mock",
        )
        bd = fetch_production_backend_data(req, settings=s)
        self.assertEqual(bd.machine_id, "M001")

    def test_http_mode_requires_base_url(self) -> None:
        req = DataRequest(request_id="r", required_fields=["machine_id"])
        s = app_settings_for_testing(
            dashscope_api_key="k",
            backend_mode="http",
            backend_base_url="",
        )
        with self.assertRaises(ValueError):
            fetch_production_backend_data(req, settings=s)

    @patch("app.adapters.backend.httpx.Client")
    def test_http_mode_posts(self, mock_client_cls: MagicMock) -> None:
        mock_resp = MagicMock()
        mock_resp.json.return_value = {"machine_id": "HTTP-1", "output_count": 42}
        mock_resp.raise_for_status = MagicMock()
        inst = MagicMock()
        inst.post.return_value = mock_resp
        mock_client_cls.return_value.__enter__.return_value = inst

        req = DataRequest(request_id="r1", required_fields=["machine_id", "output_count"])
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
