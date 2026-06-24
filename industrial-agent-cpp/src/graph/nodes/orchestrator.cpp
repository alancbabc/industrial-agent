#include "graph/nodes/orchestrator.h"
#include "graph/machine.h"

namespace industrial_agent {

NodeName ORCHESTRATOR_node(AgentState& state) {
    if (state.planner_decision.intent.empty()) {
        state.error = "Orchestrator requires Planner to be executed first";
        return NodeName::END;
    }

    ExecutionStep step;
    step.step = 3;
    step.phase = "orchestrator";
    step.description = "Routing to: " + state.planner_decision.intent;
    state.execution_steps.push_back(step);

    return AgentStateMachine::route_orchestrator(state);
}

}
