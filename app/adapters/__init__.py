"""外部系统适配层（HTTP 后端等）。"""

from app.adapters.backend import fetch_backend_data, fetch_production_backend_data

__all__ = ["fetch_backend_data", "fetch_production_backend_data"]
