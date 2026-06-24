"""Phase 1：会话合并与持久化逻辑。"""

from __future__ import annotations

import unittest

from app.core import session_store as ss
from app.schemas.session_context import SessionContext


class SessionStoreTest(unittest.TestCase):
    def setUp(self) -> None:
        ss.clear_session("t-merge")
        ss.clear_session("t-persist")

    def tearDown(self) -> None:
        ss.clear_session("t-merge")
        ss.clear_session("t-persist")

    def test_merge_incoming_overrides_store(self) -> None:
        ss.persist_context("t-merge", {"machine_id": "M001"})
        merged = ss.merge_context(
            "t-merge",
            SessionContext(machine_id="M002", line_id="L1"),
        )
        self.assertEqual(merged["machine_id"], "M002")
        self.assertEqual(merged["line_id"], "L1")

    def test_extract_updates_from_backend(self) -> None:
        final = {"backend_data": {"machine_id": "M009", "output_count": 10}}
        u = ss.extract_updates_from_final_state(final)
        self.assertEqual(u.get("machine_id"), "M009")
