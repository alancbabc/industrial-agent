#include "core/session_store.h"
#include <mutex>
#include <shared_mutex>

namespace industrial_agent {

static std::shared_mutex g_mutex;
static Map<String, Map<String, String>> g_store;

Map<String, String> merge_context(const String& session_id, const Optional<SessionContext>& incoming) {
    std::shared_lock lock(g_mutex);
    Map<String, String> base = g_store.count(session_id) ? g_store.at(session_id) : Map<String, String>{};
    lock.unlock();

    Map<String, String> merged = base;
    if (incoming.has_value()) {
        auto items = incoming->non_empty_items();
        merged.insert(items.begin(), items.end());
    }
    return merged;
}

void persist_context(const String& session_id, const Map<String, String>& snapshot) {
    if (snapshot.empty()) return;
    std::unique_lock lock(g_mutex);
    Map<String, String>& cur = g_store[session_id];
    for (const auto& [k, v] : snapshot) {
        cur[k] = v;
    }
}

Map<String, String> extract_updates_from_final_state(const nlohmann::json& final_state) {
    Map<String, String> updates;
    if (final_state.contains("backend_data") && !final_state["backend_data"].is_null()) {
        const auto& bd = final_state["backend_data"];
        if (bd.contains("machine_id") && !bd["machine_id"].is_null()) {
            updates["machine_id"] = bd["machine_id"].get<std::string>();
        }
    }
    return updates;
}

void clear_session(const String& session_id) {
    std::unique_lock lock(g_mutex);
    g_store.erase(session_id);
}

}
