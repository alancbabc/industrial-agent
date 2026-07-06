#include "schemas/backend_data.h"
#include <sstream>

namespace industrial_agent {

static std::chrono::system_clock::time_point parse_iso_time(const String& s) {
    std::tm tm = {};
    std::stringstream ss(s);
    ss >> std::get_time(&tm, "%Y-%m-%dT%H:%M:%S");
    if (ss.fail()) {
        ss.clear();
        ss.str(s);
        ss >> std::get_time(&tm, "%Y-%m-%d %H:%M:%S");
    }
    return std::chrono::system_clock::from_time_t(std::mktime(&tm));
}

static String timestamp_to_string(const Timestamp& ts) {
    std::time_t t = std::chrono::system_clock::to_time_t(ts);
    std::tm* tm = std::localtime(&t);
    char buf[64];
    strftime(buf, sizeof(buf), "%Y-%m-%dT%H:%M:%S", tm);
    return String(buf);
}

String BackendData::to_prompt_text() const {
    std::ostringstream oss;
    if (machine_id) oss << "- machine_id: " << *machine_id << "\n";
    if (machine_start_time) {
        oss << "- machine_start_time: " << timestamp_to_string(*machine_start_time) << "\n";
    }
    if (output_count) oss << "- output_count: " << *output_count << "\n";
    if (downtime_minutes) oss << "- downtime_minutes: " << *downtime_minutes << "\n";
    if (target_output) oss << "- target_output: " << *target_output << "\n";
    String result = oss.str();
    return result.empty() ? "(无数据)" : result;
}

json BackendData::to_json() const {
    json j;
    if (machine_id) j["machine_id"] = *machine_id;
    if (machine_start_time) j["machine_start_time"] = timestamp_to_string(*machine_start_time);
    if (output_count) j["output_count"] = *output_count;
    if (downtime_minutes) j["downtime_minutes"] = *downtime_minutes;
    if (target_output) j["target_output"] = *target_output;
    return j;
}

BackendData BackendData::from_json(const json& j) {
    BackendData data;
    if (j.contains("machine_id") && !j["machine_id"].is_null()) {
        data.machine_id = j["machine_id"].get<std::string>();
    }
    if (j.contains("machine_start_time") && !j["machine_start_time"].is_null()) {
        data.machine_start_time = parse_iso_time(j["machine_start_time"].get<std::string>());
    }
    if (j.contains("output_count") && !j["output_count"].is_null()) {
        data.output_count = j["output_count"].get<Int>();
    }
    if (j.contains("downtime_minutes") && !j["downtime_minutes"].is_null()) {
        data.downtime_minutes = j["downtime_minutes"].get<Int>();
    }
    if (j.contains("target_output") && !j["target_output"].is_null()) {
        data.target_output = j["target_output"].get<Int>();
    }
    return data;
}

}
