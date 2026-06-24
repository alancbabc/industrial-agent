#pragma once

#include "schemas/types.h"

namespace industrial_agent {

struct ErrorResponse {
    String error;
    String message;
    Optional<String> request_id;
    Optional<String> detail;

    json to_json() const;
    static ErrorResponse from_json(const json& j);
};

}
