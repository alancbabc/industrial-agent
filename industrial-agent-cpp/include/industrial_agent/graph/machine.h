#pragma once

#include "graph/state.h"
#include "llm/qwen_client.h"
#include "services/backend.h"

namespace industrial_agent {

class AgentStateMachine {
public:
    AgentStateMachine(QwenClient* llm_client, BackendClient* backend_client);

    ChatResponse run(const String& user_message,
                     const String& session_id,
                     const Optional<SessionContext>& incoming_context,
                     const String& request_id);

    static String node_name_to_string(NodeName node);

    static NodeName route_orchestrator(const AgentState& state);

private:
    QwenClient* llm_client_;
    BackendClient* backend_client_;

    Map<NodeName, NodeDef> nodes_;

    void build_graph();

    NodeName execute_node(NodeName node, AgentState& state);
};

ChatResponse build_chat_response(const AgentState& state, const String& session_id);

json build_error_response(const AgentState& state,
                          const String& session_id,
                          const String& error_msg);

}
