#include "schemas/data_request.h"

namespace industrial_agent {

json DataRequest::to_json() const {
    json j;
    j["request_id"] = request_id;
    j["intent"] = intent;
    j["required_fields"] = json::array();
    for (const auto& field : required_fields) {
        j["required_fields"].push_back(field);
    }
    return j;
}

DataRequest DataRequest::from_json(const json& j) {
    DataRequest req;
    req.request_id = j.at("request_id").get<std::string>();
    req.intent = j.contains("intent") && !j["intent"].is_null() ? j["intent"].get<std::string>() : "production_analysis";
    if (j.contains("required_fields") && j["required_fields"].is_array()) {
        const json& fields_array = j["required_fields"];
        for (size_t i = 0; i < fields_array.size(); ++i) {
            req.required_fields.push_back(fields_array[i].get<std::string>());
        }
    }
    return req;
}

}
