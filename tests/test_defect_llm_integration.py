"""通义 LLM 缺陷分析集成测试（需 DASHSCOPE_API_KEY）。"""

from __future__ import annotations

import os
import unittest
from datetime import datetime, timedelta, timezone
from pathlib import Path
from unittest import TestCase

from app.adapters.backend import fetch_defect_backend_data
from app.core.config import app_settings_for_testing
from app.operators.defect import build_defect_payload
from app.prompts.defect_analysis_context import build_fault_analysis_prompt
from app.schemas.data_request import DataRequest
from app.services import db_backend

TZ_CN = timezone(timedelta(hours=8))
_SNIPPET = Path(__file__).resolve().parents[1] / "data_example" / "log_snippet.txt"

_HAS_KEY = bool(os.getenv("DASHSCOPE_API_KEY", "").strip())

try:
    import langchain_core  # noqa: F401

    _HAS_LANGCHAIN = True
except ImportError:
    _HAS_LANGCHAIN = False


@unittest.skipUnless(_HAS_KEY and _HAS_LANGCHAIN, "需要 DASHSCOPE_API_KEY 与 langchain")
class DefectLlmIntegrationTest(TestCase):
    def test_time_window_llm_fault_analysis(self) -> None:
        from langchain_core.messages import HumanMessage, SystemMessage

        from app.llm.qwen import build_answer_llm, extract_text_from_llm_message

        lines = _SNIPPET.read_text(encoding="utf-8").splitlines(keepends=True)
        dsn = "sqlite:///:memory:"
        with db_backend.connect(dsn) as conn:
            db_backend.insert_raw_log_lines(conn, "log_snippet.txt", lines)

        time_start = datetime(2026, 6, 14, 2, 46, 0, tzinfo=TZ_CN)
        time_end = datetime(2026, 6, 14, 2, 47, 0, tzinfo=TZ_CN)
        req = DataRequest(
            request_id="llm-int",
            intent="defect_detection",
            required_fields=["detection_stats", "total_caps", "ng_count"],
            time_range_start=time_start,
            time_range_end=time_end,
        )
        settings = app_settings_for_testing(
            dashscope_api_key=os.environ["DASHSCOPE_API_KEY"],
            backend_mode="db",
            db_dsn=dsn,
            db_log_source_file="log_snippet.txt",
        )
        bd = fetch_defect_backend_data(req, settings=settings)
        self.assertEqual(bd.total_caps, 12)
        self.assertEqual(bd.ng_count, 1)

        payload = build_defect_payload(
            analysis_goal="G3337 时段故障分析",
            steps=[{"step": 1, "action": "compute", "description": "统计"}],
            backend_data=bd,
            user_message="该时段 NG 原因是什么？",
        )
        llm = build_answer_llm(settings=settings)
        ans = llm.invoke([
            SystemMessage(content="你是缺陷检测故障排查专家，用中文回答，不改写数值。"),
            HumanMessage(content=build_fault_analysis_prompt(payload, "该时段 NG 原因是什么？")),
        ])
        text = extract_text_from_llm_message(ans)
        self.assertTrue(len(text) > 50)
