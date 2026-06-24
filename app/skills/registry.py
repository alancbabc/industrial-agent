"""加载 ``config/skills.yaml`` Skill 注册表（文档与治理用）。"""

from __future__ import annotations

from pathlib import Path
from typing import Any

import yaml

from app.core.config import get_settings


def default_registry_file() -> Path:
    """默认：仓库根目录下 ``config/skills.yaml``。"""
    custom = (get_settings().skills_registry_path or "").strip()
    if custom:
        return Path(custom)
    return Path(__file__).resolve().parents[2] / "config" / "skills.yaml"


def load_skill_registry(path: Path | None = None) -> dict[str, Any]:
    """返回 YAML 解析结果；文件不存在则返回空注册表。"""
    p = path or default_registry_file()
    if not p.is_file():
        return {"version": "0", "skills": []}
    with p.open(encoding="utf-8") as f:
        raw = yaml.safe_load(f)
    if not isinstance(raw, dict):
        return {"version": "0", "skills": []}
    return raw
