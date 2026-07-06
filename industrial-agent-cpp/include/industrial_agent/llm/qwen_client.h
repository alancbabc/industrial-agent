#pragma once

#include "schemas/types.h"
#include "schemas/planner_decision.h"
#include "schemas/planning_output.h"
#include "schemas/task_plan.h"
#include "schemas/chat.h"
#include "schemas/session_context.h"

namespace industrial_agent {

class QwenClient {
public:
    QwenClient();
    QwenClient(const String& api_key, const String& base_url, const String& model);

    json do_chat(const json& body, Double temperature) const;
    
    ChatResponse chat(const String& user_message, const List<Message>& history, Double temperature) const;
    PlannerDecision plan(const String& user_message, const SessionContext& ctx) const;
    ChatResponse answer(const String& question, const json& context, const SessionContext& ctx) const;
    String answer_defect(const String& system_prompt, const String& human_prompt) const;

private:
    String api_key_;
    String base_url_;
    String model_;
};

}
