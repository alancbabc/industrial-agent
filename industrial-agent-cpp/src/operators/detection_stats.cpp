#include "operators/detection_stats.h"

#include "util/datetime_util.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <set>
#include <sstream>
#include <unordered_map>

namespace industrial_agent {
namespace {

const std::vector<String> kCapSummaryKeys = {
    "group_id", "batch_id", "scan_id", "trigger_id", "scan_pass", "row",
    "camera_uuid", "cap_index", "result", "is_ok", "defects", "timestamp",
    "latency_trigger_to_receive_ms", "latency_receive_to_detect_ms",
    "latency_todetect_to_result_ms",
};

bool is_number(const json& value) {
    return value.is_number_integer() || value.is_number_float();
}

bool json_truthy(const json& value) {
    if (value.is_null()) {
        return false;
    }
    if (value.is_string()) {
        return !value.get<std::string>().empty();
    }
    if (is_number(value)) {
        return value.get<Int64>() != 0;
    }
    if (value.is_boolean()) {
        return value.get<bool>();
    }
    return true;
}

String json_to_string(const json& value) {
    if (value.is_string()) {
        return value.get<std::string>();
    }
    return value.dump();
}

Int json_to_int(const json& value) {
    if (value.is_number_integer()) {
        return static_cast<Int>(value.get<Int64>());
    }
    if (value.is_number_float()) {
        return static_cast<Int>(value.get<Double>());
    }
    return value.get<Int>();
}

Optional<Double> avg_values(const std::vector<Int>& values) {
    if (values.empty()) {
        return std::nullopt;
    }
    double sum = 0.0;
    for (Int v : values) {
        sum += static_cast<double>(v);
    }
    return std::round(sum / static_cast<double>(values.size()) * 100.0) / 100.0;
}

Optional<Int64> parse_cap_timestamp_ms(const json& cap) {
    if (!cap.is_object() || !cap.contains("timestamp") || cap.at("timestamp").is_null()) {
        return std::nullopt;
    }
    const json& ts = cap.at("timestamp");
    if (ts.is_string()) {
        return parse_timestamp_ms(ts.get<std::string>());
    }
    return std::nullopt;
}

json as_array(const json& value) {
    if (value.is_array()) {
        return value;
    }
    return json::array();
}

void set_avg_field(json& bucket, const char* key, const std::vector<Int>& values) {
    if (auto avg = avg_values(values)) {
        bucket[key] = *avg;
    } else {
        bucket[key] = nullptr;
    }
}

bool result_is_ng(const json& cap) {
    return cap.is_object() && cap.contains("result")
        && cap.at("result").is_string() && cap.at("result").get<std::string>() == "NG";
}

json cap_bucket(const json& caps) {
    const json& cap_list = as_array(caps);
    const Int total = static_cast<Int>(cap_list.size());
    json ng_caps = json::array();
    for (const auto& cap : cap_list) {
        if (result_is_ng(cap)) {
            ng_caps.push_back(cap);
        }
    }
    const Int ng_count = static_cast<Int>(ng_caps.size());
    const Int ok_count = total - ng_count;

    std::map<String, Int> by_type;
    std::map<String, Int> by_scan;
    std::vector<Int> lat_trigger;
    std::vector<Int> lat_receive;
    std::vector<Int> lat_result;

    for (const auto& cap : cap_list) {
        if (cap.contains("latency_trigger_to_receive_ms")
            && !cap.at("latency_trigger_to_receive_ms").is_null()) {
            lat_trigger.push_back(json_to_int(cap.at("latency_trigger_to_receive_ms")));
        }
        if (cap.contains("latency_receive_to_detect_ms")
            && !cap.at("latency_receive_to_detect_ms").is_null()) {
            lat_receive.push_back(json_to_int(cap.at("latency_receive_to_detect_ms")));
        }
        if (cap.contains("latency_todetect_to_result_ms")
            && !cap.at("latency_todetect_to_result_ms").is_null()) {
            lat_result.push_back(json_to_int(cap.at("latency_todetect_to_result_ms")));
        }
    }

    for (const auto& cap : ng_caps) {
        String scan;
        if (cap.contains("scan_pass") && !cap.at("scan_pass").is_null()) {
            scan = json_to_string(cap.at("scan_pass"));
        }
        by_scan[scan] += 1;

        const json& defects = cap.contains("defects") && !cap.at("defects").is_null()
            ? cap.at("defects")
            : json::array();
        if (defects.is_array()) {
            for (const auto& defect : defects) {
                String dtype = "unknown";
                if (defect.is_object() && defect.contains("type") && !defect.at("type").is_null()) {
                    dtype = json_to_string(defect.at("type"));
                }
                by_type[dtype] += 1;
            }
        }
    }

    std::vector<Int64> timestamps;
    for (const auto& cap : cap_list) {
        if (auto ts = parse_cap_timestamp_ms(cap)) {
            timestamps.push_back(*ts);
        }
    }

    json bucket = json::object();
    bucket["total_caps"] = total;
    bucket["ok_count"] = ok_count;
    bucket["ng_count"] = ng_count;
    bucket["ng_rate"] = total
        ? std::round(static_cast<double>(ng_count) / static_cast<double>(total) * 10000.0) / 10000.0
        : 0.0;
    bucket["defect_by_type"] = json::object();
    bucket["defect_by_scan_pass"] = json::object();

    for (const auto& [k, v] : by_type) {
        bucket["defect_by_type"][k] = v;
    }
    for (const auto& [k, v] : by_scan) {
        bucket["defect_by_scan_pass"]["pass_" + k] = v;
    }

    set_avg_field(bucket, "avg_latency_trigger_to_receive_ms", lat_trigger);
    set_avg_field(bucket, "avg_latency_receive_to_detect_ms", lat_receive);
    set_avg_field(bucket, "avg_latency_todetect_to_result_ms", lat_result);

    if (!timestamps.empty()) {
        const Int64 min_ts = *std::min_element(timestamps.begin(), timestamps.end());
        const Int64 max_ts = *std::max_element(timestamps.begin(), timestamps.end());
        bucket["time_range_start"] = format_iso8601_cn(min_ts);
        bucket["time_range_end"] = format_iso8601_cn(max_ts);
    }

    return bucket;
}

json cap_summary(const json& cap) {
    json summary = json::object();
    for (const auto& key : kCapSummaryKeys) {
        if (cap.is_object() && cap.contains(key)) {
            summary[key] = cap.at(key);
        }
    }
    return summary;
}

}  // namespace

std::pair<json, json> filter_scans_and_groups(
    const json& caps,
    const json& scans,
    const json& groups) {
    const json& cap_list = as_array(caps);
    if (cap_list.size() == 0) {
        return {json::array(), json::array()};
    }

    std::set<Int> trigger_ids;
    std::set<String> group_ids;
    for (const auto& cap : cap_list) {
        if (cap.contains("trigger_id") && !cap.at("trigger_id").is_null()) {
            trigger_ids.insert(json_to_int(cap.at("trigger_id")));
        }
        if (cap.contains("group_id") && json_truthy(cap.at("group_id"))) {
            group_ids.insert(json_to_string(cap.at("group_id")));
        }
    }

    json filtered_scans = json::array();
    for (const auto& scan : as_array(scans)) {
        if (scan.contains("trigger_id") && !scan.at("trigger_id").is_null()) {
            if (trigger_ids.count(json_to_int(scan.at("trigger_id"))) > 0) {
                filtered_scans.push_back(scan);
            }
        }
    }

    json filtered_groups = json::array();
    for (const auto& group : as_array(groups)) {
        if (group.contains("group_id") && json_truthy(group.at("group_id"))) {
            if (group_ids.count(json_to_string(group.at("group_id"))) > 0) {
                filtered_groups.push_back(group);
            }
        }
    }

    return {filtered_scans, filtered_groups};
}

json build_detection_stats(
    const json& caps,
    const json& scans_in,
    const json& groups_in,
    const json& meta) {
    const json& cap_list = as_array(caps);
    auto [scans, groups] = filter_scans_and_groups(cap_list, scans_in, groups_in);

    json overall = cap_bucket(cap_list);

    std::vector<Int> yolo_times;
    for (const auto& scan : scans) {
        if (scan.contains("yolo_infer_ms") && !scan.at("yolo_infer_ms").is_null()) {
            yolo_times.push_back(json_to_int(scan.at("yolo_infer_ms")));
        }
    }
    set_avg_field(overall, "avg_yolo_infer_ms", yolo_times);
    overall["scan_count"] = static_cast<int>(scans.size());
    overall["group_count"] = static_cast<int>(groups.size());
    if (meta.is_object() && meta.contains("line_id") && json_truthy(meta.at("line_id"))) {
        overall["line_id"] = meta.at("line_id");
    }
    if (meta.is_object() && meta.contains("device_id") && json_truthy(meta.at("device_id"))) {
        overall["device_id"] = meta.at("device_id");
    }

    std::unordered_map<String, json> group_meta;
    for (const auto& group : groups) {
        if (group.contains("group_id") && json_truthy(group.at("group_id"))) {
            group_meta[json_to_string(group.at("group_id"))] = group;
        }
    }

    std::map<String, json> caps_by_group;
    for (const auto& cap : cap_list) {
        if (cap.contains("group_id") && json_truthy(cap.at("group_id"))) {
            String gid = json_to_string(cap.at("group_id"));
            if (!caps_by_group.count(gid)) {
                caps_by_group[gid] = json::array();
            }
            caps_by_group[gid].push_back(cap);
        }
    }

    json by_group = json::object();
    for (const auto& [group_id, group_caps] : caps_by_group) {
        json entry = cap_bucket(group_caps);
        entry["group_id"] = group_id;
        if (group_caps.size() > 0 && group_caps[0].contains("batch_id")) {
            entry["batch_id"] = group_caps[0].at("batch_id");
        } else {
            entry["batch_id"] = nullptr;
        }

        const json& gmeta = group_meta.count(group_id) ? group_meta[group_id] : json::object();
        if (gmeta.is_object() && gmeta.contains("trigger_ids")) {
            entry["trigger_ids"] = gmeta.at("trigger_ids");
        }
        std::set<Int> group_trigger_set;
        for (const auto& cap : group_caps) {
            if (cap.contains("trigger_id") && !cap.at("trigger_id").is_null()) {
                group_trigger_set.insert(json_to_int(cap.at("trigger_id")));
            }
        }
        entry["scan_count"] = static_cast<int>(group_trigger_set.size());
        if (gmeta.is_object() && gmeta.contains("plc_group_complete")) {
            entry["plc_group_complete"] = gmeta.at("plc_group_complete");
        }
        if (gmeta.is_object() && gmeta.contains("timestamp_start") && json_truthy(gmeta.at("timestamp_start"))) {
            entry["timestamp_start"] = gmeta.at("timestamp_start");
        }
        if (gmeta.is_object() && gmeta.contains("timestamp_end") && json_truthy(gmeta.at("timestamp_end"))) {
            entry["timestamp_end"] = gmeta.at("timestamp_end");
        }

        std::vector<Int> group_yolo;
        for (const auto& scan : scans) {
            if (!scan.contains("trigger_id") || scan.at("trigger_id").is_null()) {
                continue;
            }
            if (group_trigger_set.count(json_to_int(scan.at("trigger_id"))) == 0) {
                continue;
            }
            if (scan.contains("yolo_infer_ms") && !scan.at("yolo_infer_ms").is_null()) {
                group_yolo.push_back(json_to_int(scan.at("yolo_infer_ms")));
            }
        }
        set_avg_field(entry, "avg_yolo_infer_ms", group_yolo);
        by_group[group_id] = entry;
    }

    std::map<String, json> caps_by_camera;
    for (const auto& cap : cap_list) {
        if (cap.contains("camera_uuid") && json_truthy(cap.at("camera_uuid"))) {
            caps_by_camera[json_to_string(cap.at("camera_uuid"))].push_back(cap);
        }
    }

    json by_camera = json::object();
    for (const auto& [camera_uuid, camera_caps] : caps_by_camera) {
        json entry = cap_bucket(camera_caps);
        entry["camera_uuid"] = camera_uuid;
        by_camera[camera_uuid] = entry;
    }

    json cap_summaries = json::array();
    for (const auto& cap : cap_list) {
        cap_summaries.push_back(cap_summary(cap));
    }

    std::unordered_map<Int, json> caps_by_trigger;
    for (const auto& cap : cap_list) {
        if (cap.contains("trigger_id") && !cap.at("trigger_id").is_null()) {
            caps_by_trigger[json_to_int(cap.at("trigger_id"))].push_back(cap);
        }
    }

    json by_scan = json::object();
    for (const auto& scan : scans) {
        String scan_id;
        if (scan.contains("scan_id") && json_truthy(scan.at("scan_id"))) {
            scan_id = json_to_string(scan.at("scan_id"));
        } else if (scan.contains("trigger_id") && !scan.at("trigger_id").is_null()) {
            scan_id = "S" + std::to_string(json_to_int(scan.at("trigger_id")));
        } else {
            scan_id = "S";
        }

        json scan_caps = json::array();
        if (scan.contains("trigger_id") && !scan.at("trigger_id").is_null()) {
            Int trigger_id = json_to_int(scan.at("trigger_id"));
            if (caps_by_trigger.count(trigger_id)) {
                scan_caps = caps_by_trigger[trigger_id];
            }
        }

        json entry = cap_bucket(scan_caps);
        entry["scan_id"] = scan_id;
        if (scan.contains("trigger_id")) {
            entry["trigger_id"] = scan.at("trigger_id");
        }
        if (scan.contains("scan_pass")) {
            entry["scan_pass"] = scan.at("scan_pass");
        }
        if (scan.contains("group_id")) {
            entry["group_id"] = scan.at("group_id");
        }
        if (scan.contains("yolo_image_count")) {
            entry["yolo_image_count"] = scan.at("yolo_image_count");
        }
        if (scan.contains("yolo_infer_ms")) {
            entry["yolo_infer_ms"] = scan.at("yolo_infer_ms");
        }
        if (scan.contains("timestamp_start") && json_truthy(scan.at("timestamp_start"))) {
            entry["timestamp_start"] = scan.at("timestamp_start");
        }
        if (scan.contains("timestamp_end") && json_truthy(scan.at("timestamp_end"))) {
            entry["timestamp_end"] = scan.at("timestamp_end");
        }
        by_scan[scan_id] = entry;
    }

    json result = json::object();
    result["overall"] = overall;
    result["by_group"] = by_group;
    result["by_camera"] = by_camera;
    result["by_scan"] = by_scan;
    result["caps"] = cap_summaries;
    return result;
}

}  // namespace industrial_agent
