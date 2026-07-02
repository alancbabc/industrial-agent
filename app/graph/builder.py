"""编译 LangGraph：math / production / defect / general_chat。"""

from __future__ import annotations

from langgraph.graph import END, START, StateGraph

from app.graph.nodes import (
    node_answer_defect,
    node_answer_production,
    node_compute_defect,
    node_compute_production,
    node_data_fetch,
    node_execute_math,
    node_finalize,
    node_general_chat,
    node_orchestrator,
    node_planner,
    route_after_data_fetch,
    route_after_orchestrator,
    route_after_planner,
)
from app.graph.state import AgentState


def build_agent_graph():
    """构建并 ``compile`` 可调用图。

    ::

        START → planner → orchestrator ──┬── execute_math → finalize → END
                                        ├── data_fetch ──┬→ compute_production → answer_production → END
                                        │                └→ compute_defect → answer_defect → END
                                        ├── general_chat → END
                                         └── finalize    → END
    """
    g = StateGraph(AgentState)

    g.add_node("planner", node_planner)
    g.add_node("orchestrator", node_orchestrator)
    g.add_node("execute_math", node_execute_math)
    g.add_node("data_fetch", node_data_fetch)
    g.add_node("general_chat", node_general_chat)
    g.add_node("compute_production", node_compute_production)
    g.add_node("answer_production", node_answer_production)
    g.add_node("compute_defect", node_compute_defect)
    g.add_node("answer_defect", node_answer_defect)
    g.add_node("finalize", node_finalize)

    g.add_edge(START, "planner")
    g.add_conditional_edges(
        "planner",
        route_after_planner,
        {"orchestrator": "orchestrator", "finalize": "finalize"},
    )
    g.add_conditional_edges(
        "orchestrator",
        route_after_orchestrator,
        {
            "execute_math": "execute_math",
            "data_fetch": "data_fetch",
            "general_chat": "general_chat",
            "finalize": "finalize",
        },
    )
    g.add_edge("execute_math", "finalize")
    g.add_conditional_edges(
        "data_fetch",
        route_after_data_fetch,
        {
            "compute_production": "compute_production",
            "compute_defect": "compute_defect",
            "finalize": "finalize",
        },
    )
    g.add_edge("compute_production", "answer_production")
    g.add_edge("compute_defect", "answer_defect")
    g.add_edge("answer_production", END)
    g.add_edge("answer_defect", END)
    g.add_edge("general_chat", END)
    g.add_edge("finalize", END)

    return g.compile()
