#pragma once

#include "schemas/types.h"
#include "schemas/session_context.h"

namespace industrial_agent {

Map<String, String> merge_context(const String& session_id, const Optional<SessionContext>& incoming);

void persist_context(const String& session_id, const Map<String, String>& snapshot);

Map<String, String> extract_updates_from_final_state(const nlohmann::json& final_state);

void clear_session(const String& session_id);

}
