from __future__ import annotations

from unittest import TestCase

from app.tools.math_safe import safe_eval_math


class MathSafeTest(TestCase):
    def test_basic_add(self) -> None:
        self.assertEqual(safe_eval_math("1+1"), 2)

    def test_precedence(self) -> None:
        self.assertEqual(safe_eval_math("2*(3+4)"), 14)

    def test_empty_raises(self) -> None:
        with self.assertRaises(ValueError):
            safe_eval_math("")

    def test_invalid_token_raises(self) -> None:
        with self.assertRaises(ValueError):
            safe_eval_math("1 + __import__('os')")
