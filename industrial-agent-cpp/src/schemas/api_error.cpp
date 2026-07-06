#include "schemas/api_error.h"

namespace industrial_agent {

json ErrorResponse::to_json() const {
    json j;
    j["error"] = error;
    j["message"] = message;
    if (request_id) j["request_id"] = *request_id;
    if (detail) j["detail"] = *detail;
    return j;
}

ErrorResponse ErrorResponse::from_json(const json& j) {
    ErrorResponse e;
    e.error = j.at("error").get<std::string>();
    e.message = j.at("message").get<std::string>();
    if (j.contains("request_id") && !j["request_id"].is_null()) {
        e.request_id = j["request_id"].get<std::string>();
    }
    if (j.contains("detail") && !j["detail"].is_null()) {
        e.detail = j["detail"].get<std::string>();
    }
    return e;
}

}
