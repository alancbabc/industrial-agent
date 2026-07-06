#include "schemas/result.h"

namespace industrial_agent {

static String timestamp_to_string(const Timestamp& ts) {
    std::time_t t = std::chrono::system_clock::to_time_t(ts);
    std::tm* tm = std::localtime(&t);
    char buf[64];
    strftime(buf, sizeof(buf), "%Y-%m-%dT%H:%M:%S", tm);
    return String(buf);
}

json ResultData::to_json() const {
    json j;
    j["timestamp"] = timestamp_to_string(timestamp);
    for (const auto& pair : extra) {
        j[pair.first] = pair.second;
    }
    return j;
}

ResultData ResultData::from_json(const json& j) {
    ResultData data;
    if (j.contains("timestamp") && !j["timestamp"].is_null()) {
        std::tm tm = {};
        std::stringstream ss(j["timestamp"].get<std::string>());
        ss >> std::get_time(&tm, "%Y-%m-%dT%H:%M:%S");
        data.timestamp = std::chrono::system_clock::from_time_t(std::mktime(&tm));
    }
    for (const auto& item : j.items()) {
        const std::string& key = item.key();
        const json& value = item.value();
        if (key != "timestamp") {
            data.extra[key] = value;
        }
    }
    return data;
}

json Result::to_json() const {
    json j;
    j["type"] = type;
    j["generated_at"] = timestamp_to_string(generated_at);
    j["data"] = data.to_json();
    return j;
}

Result Result::from_json(const json& j) {
    Result r;
    r.type = j.contains("type") && !j["type"].is_null() ? j["type"].get<std::string>() : TYPE;
    if (j.contains("data") && !j["data"].is_null()) {
        r.data = ResultData::from_json(j["data"]);
    }
    return r;
}

Result Result::build(Timestamp generated_at, Timestamp data_timestamp,
                     const Map<String, json>& extra) {
    Result r;
    r.type = TYPE;
    r.generated_at = generated_at;
    r.data.timestamp = data_timestamp;
    r.data.extra = extra;
    return r;
}

}
