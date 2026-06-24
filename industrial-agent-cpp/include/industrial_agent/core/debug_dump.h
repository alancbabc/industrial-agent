#pragma once

#include "schemas/types.h"
#include "schemas/chat.h"

namespace industrial_agent {

class DebugDump {
public:
    static DebugDump& get();

    void dump_turn_artifacts(
        const String& request_id,
        const nlohmann::json& state,
        const ChatResponse& response,
        const Optional<nlohmann::json>& summary = nullptr
    );

    void set_enabled(bool enabled);
    void set_dump_dir(const String& dir);
    void set_retain_limit(Int limit);

private:
    DebugDump();
    bool enabled_;
    String dump_dir_;
    Int retain_limit_;

    void cleanup_old_dirs();
    String safe_name(const String& name);
    void dump_json_artifact(const String& request_id, const String& name, const nlohmann::json& payload);
};

}
