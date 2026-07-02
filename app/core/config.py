"""应用级配置：从环境变量与 .env 读取，供各模块注入使用。"""

from __future__ import annotations

from functools import lru_cache
from typing import Any, Literal

from pydantic import Field
from pydantic_settings import BaseSettings, SettingsConfigDict


class AppSettings(BaseSettings):
    """集中管理运行时配置；避免业务代码散落 os.getenv。"""

    model_config = SettingsConfigDict(
        env_prefix="",
        env_file=".env",
        env_file_encoding="utf-8",
        extra="ignore",
    )

    @classmethod
    def settings_customise_sources(
        cls,
        settings_cls: type[BaseSettings],
        init_settings: Any,
        env_settings: Any,
        dotenv_settings: Any,
        file_secret_settings: Any,
    ) -> tuple[Any, ...]:
        """后应用的 source 覆盖先应用的；把 init 放最后，便于测试与代码显式传参覆盖 .env。"""
        return (
            env_settings,
            dotenv_settings,
            file_secret_settings,
            init_settings,
        )

    # --- Qwen / DashScope ---
    dashscope_api_key: str = Field(default="", validation_alias="DASHSCOPE_API_KEY")
    dashscope_base_url: str = Field(
        default="https://dashscope.aliyuncs.com/compatible-mode/v1",
        validation_alias="DASHSCOPE_BASE_URL",
    )
    qwen_model: str = Field(default="qwen-plus", validation_alias="QWEN_MODEL")

    # 各节点可区分温度；未设置时与 planner 一致
    qwen_planner_temperature: float = Field(
        default=0.0,
        validation_alias="QWEN_PLANNER_TEMPERATURE",
    )
    qwen_answer_temperature: float = Field(
        default=0.2,
        validation_alias="QWEN_ANSWER_TEMPERATURE",
    )
    qwen_chat_temperature: float = Field(
        default=0.7,
        validation_alias="QWEN_CHAT_TEMPERATURE",
    )

    # --- 数据后端（production / defect → data_fetch）---
    backend_mode: Literal["mock", "http", "db"] = Field(
        default="mock",
        validation_alias="BACKEND_MODE",
    )
    backend_base_url: str = Field(default="", validation_alias="BACKEND_BASE_URL")
    backend_fetch_path: str = Field(
        default="/api/v1/production/batch-data",
        validation_alias="BACKEND_FETCH_PATH",
    )
    backend_defect_fetch_path: str = Field(
        default="/api/v1/defect/batch-data",
        validation_alias="BACKEND_DEFECT_FETCH_PATH",
    )
    db_dsn: str = Field(default="", validation_alias="DB_DSN")
    db_log_source_file: str = Field(
        default="app_20260613_180017.log",
        validation_alias="DB_LOG_SOURCE_FILE",
    )
    backend_timeout_seconds: float = Field(
        default=10.0,
        validation_alias="BACKEND_TIMEOUT_SECONDS",
    )
    backend_max_retries: int = Field(default=2, validation_alias="BACKEND_MAX_RETRIES")

    # --- Skill 注册表文件 ---
    skills_registry_path: str = Field(
        default="",
        validation_alias="SKILLS_REGISTRY_PATH",
    )


def app_settings_for_testing(**overrides: Any) -> AppSettings:
    """构造不读环境变量与 .env 的设置，供单测覆盖默认与业务字段。

    使用 ``model_construct``，避免 ``AppSettings(...)`` 在存在 ``.env`` 时被 env 覆盖。
    """
    base: dict[str, Any] = {
        "dashscope_api_key": "",
        "dashscope_base_url": "https://dashscope.aliyuncs.com/compatible-mode/v1",
        "qwen_model": "qwen-plus",
        "qwen_planner_temperature": 0.0,
        "qwen_answer_temperature": 0.2,
        "qwen_chat_temperature": 0.7,
        "backend_mode": "mock",
        "backend_base_url": "",
        "backend_fetch_path": "/api/v1/production/batch-data",
        "backend_defect_fetch_path": "/api/v1/defect/batch-data",
        "db_dsn": "",
        "db_log_source_file": "app_20260613_180017.log",
        "backend_timeout_seconds": 10.0,
        "backend_max_retries": 2,
        "skills_registry_path": "",
    }
    base.update(overrides)
    return AppSettings.model_construct(**base)


@lru_cache
def get_settings() -> AppSettings:
    """进程内单例设置（测试可通过 get_settings.cache_clear() 刷新）。"""
    return AppSettings()
