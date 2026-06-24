#pragma once

#include "schemas/types.h"

namespace industrial_agent {

struct SessionContext {
    Optional<String> batch_id;
    Optional<String> line_id;
    Optional<String> machine_id;

    Map<String, String> non_empty_items() const;
    json to_json() const;
    static SessionContext from_json(const json& j);
};

}
