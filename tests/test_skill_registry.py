"""Skill 注册表加载。"""

from __future__ import annotations

from pathlib import Path
from tempfile import NamedTemporaryFile
from unittest import TestCase

import yaml

from app.skills.registry import load_skill_registry


class SkillRegistryTest(TestCase):
    def test_load_from_temp_file(self) -> None:
        payload = {"version": "9", "skills": [{"name": "x", "enabled": True}]}
        with NamedTemporaryFile(mode="w", suffix=".yaml", delete=False, encoding="utf-8") as f:
            yaml.safe_dump(payload, f, allow_unicode=True)
            p = Path(f.name)
        try:
            data = load_skill_registry(p)
            self.assertEqual(data["version"], "9")
            self.assertEqual(len(data["skills"]), 1)
        finally:
            p.unlink(missing_ok=True)
