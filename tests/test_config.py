from __future__ import annotations

from unittest import TestCase

from app.core.config import app_settings_for_testing, get_settings


class ConfigTest(TestCase):
    def tearDown(self) -> None:
        get_settings.cache_clear()

    def test_defaults(self) -> None:
        s = app_settings_for_testing(
            dashscope_api_key="x",
            dashscope_base_url="https://example.com/v1",
            qwen_model="qwen-test",
        )
        self.assertEqual(s.qwen_planner_temperature, 0.0)
        self.assertEqual(s.qwen_answer_temperature, 0.2)
        self.assertEqual(s.qwen_chat_temperature, 0.7)
