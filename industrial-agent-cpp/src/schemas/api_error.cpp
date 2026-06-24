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
    e.error = j.at("error").get<String>();
    e.message = j.at("message").get<String>();
    if (j.contains("request_id") && !j["request_id"].is_null()) {
        e.request_id = j["request_id"].get<String>();
    }
    if (j.contains("detail") && !j["detail"].is_null()) {
        e.detail = j["detail"].get<String>();
    }
    return e;
}

}
