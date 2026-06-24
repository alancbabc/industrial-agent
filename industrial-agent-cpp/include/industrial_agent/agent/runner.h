#pragma once

#include "schemas/types.h"
#include "schemas/chat.h"
#include "schemas/session_context.h"

namespace industrial_agent {

class AgentRunner {
public:
    AgentRunner();
    ~AgentRunner();

    ChatResponse run(const String& user_message,
                     const String& session_id,
                     const Optional<SessionContext>& incoming_context,
                     const String& request_id);

private:
    struct Impl;
    Impl* pImpl_;
};

ChatResponse run_agent_turn(const String& user_message,
                            const String& session_id,
                            const Optional<SessionContext>& incoming_context,
                            const String& request_id);

}
