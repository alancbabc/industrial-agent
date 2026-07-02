"""交互式 CLI：默认输出自然语言答复；可选打印完整 ``ChatResponse`` JSON（调试）。"""

from __future__ import annotations

import json
import os
import sys
from uuid import uuid4

from app.agent.runner import run_agent_turn
from app.schemas.chat import ChatResponse


def _cli_wants_json() -> bool:
    if "--json" in sys.argv:
        return True
    return os.getenv("INDUSTRIAL_AGENT_CLI_JSON", "").strip().lower() in {"1", "true", "yes", "on"}


def _user_facing_text(resp: ChatResponse) -> str:
    """终端默认展示：自然语言答案；失败时给出可读说明。"""
    ans = (resp.answer or "").strip()
    if ans:
        return ans
    if resp.error:
        return f"本次未能完成处理：{resp.error}"
    return "未能生成回答，请换种说法再试。"


def main() -> None:
    session_id = os.getenv("INDUSTRIAL_AGENT_SESSION_ID", "").strip() or str(uuid4())
    print(
        "Industrial Agent — 可以像日常聊天一样提问（如「你好」），也支持算术（1+1）"
        "、产线问题（如 M001 今天效率如何）与瓶盖缺陷分析（如「上一批 NG 情况」）。"
        "输入 q 退出。\n"
        f"本会话 session_id={session_id}（也可用环境变量 INDUSTRIAL_AGENT_SESSION_ID 固定）\n"
        "（调试：--json 或 INDUSTRIAL_AGENT_CLI_JSON=1 可查看完整 JSON）\n"
    )
    want_json = _cli_wants_json()
    while True:
        try:
            line = input("> ").strip()
        except (EOFError, KeyboardInterrupt):
            print()
            break
        if not line:
            continue
        if line.lower() in ("q", "quit", "exit"):
            break
        resp = run_agent_turn(line, session_id=session_id)
        if want_json:
            payload = resp.model_dump(mode="json")
            print(json.dumps(payload, ensure_ascii=False, indent=2))
        else:
            print(_user_facing_text(resp))
        print()


if __name__ == "__main__":
    main()
    sys.exit(0)
