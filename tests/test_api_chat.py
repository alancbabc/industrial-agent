"""FastAPI /chat 等路由测试（需安装 api 依赖）。"""

from __future__ import annotations

import unittest
from unittest.mock import MagicMock, patch

try:
    from fastapi.testclient import TestClient

    from app.main import create_app
    from app.schemas.chat import ChatResponse
except ImportError:
    TestClient = None  # type: ignore[assignment,misc]
    create_app = None  # type: ignore[assignment,misc]
    ChatResponse = None  # type: ignore[assignment,misc]


@unittest.skipUnless(TestClient is not None, "需要 pip install -e '.[api]'")
class ApiChatTest(unittest.TestCase):
    def test_chat_200(self) -> None:
        app = create_app()
        client = TestClient(app)
        stub = ChatResponse(request_id="ut-1", answer="好的。")
        with patch("app.api.routes.chat.run_agent_turn", return_value=stub):
            r = client.post("/chat", json={"message": "你好", "request_id": "ut-1"})
        self.assertEqual(r.status_code, 200)
        body = r.json()
        self.assertEqual(body["request_id"], "ut-1")
        self.assertEqual(body["answer"], "好的。")

    def test_chat_422_empty_message(self) -> None:
        app = create_app()
        client = TestClient(app)
        r = client.post("/chat", json={"message": ""})
        self.assertEqual(r.status_code, 422)
        body = r.json()
        self.assertEqual(body.get("error"), "validation_error")

    def test_chat_500(self) -> None:
        app = create_app()
        client = TestClient(app)
        with patch(
            "app.api.routes.chat.run_agent_turn",
            side_effect=RuntimeError("boom"),
        ), patch("app.api.routes.chat.logger"):
            r = client.post("/chat", json={"message": "hi"})
        self.assertEqual(r.status_code, 500)
        body = r.json()
        self.assertEqual(body.get("error"), "internal_error")

    def test_skills_200(self) -> None:
        app = create_app()
        client = TestClient(app)
        r = client.get("/skills")
        self.assertEqual(r.status_code, 200)
        data = r.json()
        self.assertIn("skills", data)

    def test_healthz(self) -> None:
        app = create_app()
        client = TestClient(app)
        r = client.get("/healthz")
        self.assertEqual(r.status_code, 200)
        self.assertEqual(r.json().get("status"), "ok")
