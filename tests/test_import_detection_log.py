"""log 导入脚本单测。"""

from __future__ import annotations

import subprocess
import sys
from pathlib import Path
from unittest import TestCase

from app.services import db_backend

_REPO = Path(__file__).resolve().parents[1]
_SNIPPET = _REPO / "data_example" / "log_snippet.txt"


class ImportDetectionLogTest(TestCase):
    def test_import_script_writes_raw_lines(self) -> None:
        dsn = "sqlite:///:memory:"
        script = _REPO / "scripts" / "import_detection_log.py"
        # 脚本需写文件 DSN；用临时文件
        import tempfile

        with tempfile.NamedTemporaryFile(suffix=".db", delete=False) as tmp:
            db_path = tmp.name
        try:
            dsn_file = f"sqlite:///{db_path}"
            proc = subprocess.run(
                [
                    sys.executable,
                    str(script),
                    "--log",
                    str(_SNIPPET),
                    "--dsn",
                    dsn_file,
                    "--replace",
                ],
                cwd=_REPO,
                capture_output=True,
                text=True,
                check=False,
            )
            self.assertEqual(proc.returncode, 0, msg=proc.stderr)
            with db_backend.connect(dsn_file) as conn:
                rows = db_backend.fetch_raw_log_lines(
                    conn,
                    source_file=_SNIPPET.name,
                )
            source_lines = _SNIPPET.read_text(encoding="utf-8").splitlines()
            self.assertEqual(len(rows), len(source_lines))
            self.assertEqual(rows[0]["raw_line"], source_lines[0])
        finally:
            Path(db_path).unlink(missing_ok=True)
