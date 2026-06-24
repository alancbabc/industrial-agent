#include "agent/runner.h"
#include "graph/machine.h"
#include "llm/qwen_client.h"
#include "services/backend.h"
#include "core/config.h"

namespace industrial_agent {

struct AgentRunner::Impl {
    std::unique_ptr<QwenClient> llm_client;
    std::unique_ptr<BackendClient> backend_client;
    std::unique_ptr<AgentStateMachine> machine;

    Impl() {
        const auto& settings = get_settings();

        llm_client = std::make_unique<QwenClient>();

        backend_client.reset(create_backend_client(
            settings.backend_mode,
            settings.backend_base_url,
            settings.backend_fetch_path,
            settings.backend_timeout_seconds,
            settings.backend_max_retries
        ));

        machine = std::make_unique<AgentStateMachine>(llm_client.get(), backend_client.get());
    }
};

AgentRunner::AgentRunner() : pImpl_(new Impl()) {}
AgentRunner::~AgentRunner() = default;

ChatResponse AgentRunner::run(const String& user_message,
                              const String& session_id,
                              const Optional<SessionContext>& incoming_context,
                              const String& request_id) {
    return pImpl_->machine->run(user_message, session_id, incoming_context, request_id);
}

ChatResponse run_agent_turn(const String& user_message,
                            const String& session_id,
                            const Optional<SessionContext>& incoming_context,
                            const String& request_id) {
    AgentRunner runner;
    return runner.run(user_message, session_id, incoming_context, request_id);
}

}
