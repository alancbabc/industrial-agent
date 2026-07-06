#include "services/detection_log_parser.h"

#include "services/log_event_parser.h"
#include "util/datetime_util.h"

#include <algorithm>
#include <iostream>
#include <map>
#include <regex>
#include <sstream>
#include <utility>

namespace industrial_agent {

namespace {

const std::regex kYoloDetectRe(
    R"(^(\d{4}-\d{2}-\d{2} \d{2}:\d{2}:\d{2}\.\d{3}).*?)"
    R"(相机 ([A-Z0-9]+) 触发ID (\d+) 检测完成，)"
    R"(isOK = ([01]), 结果 = (.+)$)");

struct YoloDetectionLine {
    Int64 timestamp_ms = 0;
    String camera_uuid;
    int trigger_id = 0;
    bool is_ok = false;
    List<String> result_codes;
    String raw_line;
};

struct YoloTriggerInfo {
    Optional<Int64> timestamp_start;
    Optional<Int64> timestamp_end;
    Optional<int> yolo_image_count;
    Optional<int> yolo_infer_ms;
};

String trim_copy(const String& value) {
    const auto start = value.find_first_not_of(" \t\r\n");
    if (start == String::npos) {
        return "";
    }
    const auto end = value.find_last_not_of(" \t\r\n");
    return value.substr(start, end - start + 1);
}

List<String> split_result_codes(const String& result) {
    List<String> codes;
    std::istringstream stream(result);
    String part;
    while (std::getline(stream, part, ',')) {
        const String trimmed = trim_copy(part);
        if (!trimmed.empty()) {
            codes.push_back(trimmed);
        }
    }
    return codes;
}

String rstrip_newline(const String& raw_line) {
    String line = raw_line;
    while (!line.empty() && (line.back() == '\n' || line.back() == '\r')) {
        line.pop_back();
    }
    return line;
}

Optional<YoloDetectionLine> parse_yolo_line(const String& raw_line) {
    const String line = rstrip_newline(raw_line);
    if (line.find("YOLODetector::doWork@301") == String::npos ||
        line.find("检测完成") == String::npos) {
        return std::nullopt;
    }

    std::smatch match;
    if (!std::regex_match(line, match, kYoloDetectRe)) {
        return std::nullopt;
    }

    const Optional<Int64> timestamp_ms = parse_timestamp_ms(match[1].str());
    if (!timestamp_ms.has_value()) {
        return std::nullopt;
    }

    YoloDetectionLine parsed;
    parsed.timestamp_ms = *timestamp_ms;
    parsed.camera_uuid = match[2].str();
    parsed.trigger_id = std::stoi(match[3].str());
    parsed.is_ok = match[4].str() == "1";
    parsed.result_codes = split_result_codes(match[5].str());
    parsed.raw_line = line;
    return parsed;
}

std::pair<String, json> result_and_defects(const List<String>& codes) {
    if (codes.size() == 1 && codes[0] == "OK") {
        return {"OK", json::array()};
    }
    json defects = json::array();
    for (const auto& code : codes) {
        if (code != "OK") {
            json defect = json::object();
            defect["type"] = code;
            defects.push_back(defect);
        }
    }
    return {"NG", defects};
}

std::pair<String, String> normalize_group_filter(const String& group_or_batch) {
    if (!group_or_batch.empty() && group_or_batch[0] == 'G') {
        const String n = group_or_batch.substr(1);
        return {group_or_batch, "B" + n};
    }
    if (!group_or_batch.empty() && group_or_batch[0] == 'B') {
        const String n = group_or_batch.substr(1);
        return {"G" + n, group_or_batch};
    }
    return {"G" + group_or_batch, "B" + group_or_batch};
}

json json_or_null(const Optional<int>& value) {
    if (value.has_value()) {
        return json(*value);
    }
    return json(nullptr);
}

json timestamp_json_or_null(const Optional<Int64>& value) {
    if (value.has_value()) {
        return json(format_iso8601_cn(*value));
    }
    return json(nullptr);
}

void merge_latencies(json& cap, const Map<String, int>& latencies) {
    for (const auto& [key, value] : latencies) {
        cap[key] = value;
    }
}

json trigger_ids_json(const List<int>& trigger_ids) {
    json arr = json::array();
    for (const int trigger_id : trigger_ids) {
        arr.push_back(json(trigger_id));
    }
    return arr;
}

using LatencyKey = std::pair<int, String>;
using CapLatencies = std::map<LatencyKey, Map<String, int>>;
using Detections = std::map<int, std::map<String, YoloDetectionLine>>;
using TriggerScanPass = std::map<int, int>;
using YoloByTrigger = std::map<int, YoloTriggerInfo>;

}  // namespace

DetectionRecords build_detection_records(
    const List<String>& raw_lines,
    const String& line_id,
    const String& device_id,
    Bool complete_groups_only) {
    const List<LogEvent> events = parse_log_lines(raw_lines);

    TriggerScanPass trigger_scan_pass;
    Optional<int> last_scan_pass;
    Optional<int> last_receive_trigger;

    CapLatencies cap_latencies;
    YoloByTrigger yolo_by_trigger;
    Detections detections;
    List<Int64> plc_complete_times_ms;

    for (const auto& ev : events) {
        if (ev.kind == LogEventKind::Bridge) {
            if (ev.payload.contains("scan_pass") && !ev.payload["scan_pass"].is_null()) {
                last_scan_pass = ev.payload["scan_pass"].get<int>();
            }
            continue;
        }

        if (ev.kind == LogEventKind::ReceiveImage) {
            const int trigger_id = ev.payload["trigger_id"].get<int>();
            const String camera_uuid = ev.payload["camera_uuid"].get<std::string>();
            last_receive_trigger = trigger_id;
            if (trigger_scan_pass.find(trigger_id) == trigger_scan_pass.end() &&
                last_scan_pass.has_value()) {
                trigger_scan_pass[trigger_id] = *last_scan_pass;
            }
            cap_latencies[{trigger_id, camera_uuid}]["latency_trigger_to_receive_ms"] =
                ev.payload["latency_trigger_to_receive_ms"].get<int>();
            continue;
        }

        if (ev.kind == LogEventKind::GoToDetect) {
            const int trigger_id = ev.payload["trigger_id"].get<int>();
            const String camera_uuid = ev.payload["camera_uuid"].get<std::string>();
            cap_latencies[{trigger_id, camera_uuid}]["latency_receive_to_detect_ms"] =
                ev.payload["latency_receive_to_detect_ms"].get<int>();
            continue;
        }

        if (ev.kind == LogEventKind::BottleResult) {
            const int trigger_id = ev.payload["trigger_id"].get<int>();
            const String camera_uuid = ev.payload["camera_uuid"].get<std::string>();
            cap_latencies[{trigger_id, camera_uuid}]["latency_todetect_to_result_ms"] =
                ev.payload["latency_todetect_to_result_ms"].get<int>();
            continue;
        }

        if (ev.kind == LogEventKind::YoloPreflight && last_receive_trigger.has_value()) {
            auto& yolo = yolo_by_trigger[*last_receive_trigger];
            yolo.yolo_image_count = ev.payload["yolo_image_count"].get<int>();
            if (ev.timestamp_ms.has_value() && !yolo.timestamp_start.has_value()) {
                yolo.timestamp_start = ev.timestamp_ms;
            }
            continue;
        }

        if (ev.kind == LogEventKind::YoloInferStart && last_receive_trigger.has_value()) {
            auto& yolo = yolo_by_trigger[*last_receive_trigger];
            if (ev.timestamp_ms.has_value()) {
                yolo.timestamp_start = ev.timestamp_ms;
            }
            continue;
        }

        if (ev.kind == LogEventKind::YoloInferEnd && last_receive_trigger.has_value()) {
            auto& yolo = yolo_by_trigger[*last_receive_trigger];
            yolo.yolo_infer_ms = ev.payload["yolo_infer_ms"].get<int>();
            if (ev.timestamp_ms.has_value()) {
                yolo.timestamp_end = ev.timestamp_ms;
            }
            continue;
        }

        if (ev.kind == LogEventKind::YoloDetect) {
            const Optional<YoloDetectionLine> parsed = parse_yolo_line(ev.raw_line);
            if (parsed.has_value()) {
                detections[parsed->trigger_id][parsed->camera_uuid] = *parsed;
            }
            continue;
        }

        if (ev.kind == LogEventKind::GroupPlcComplete && ev.timestamp_ms.has_value()) {
            plc_complete_times_ms.push_back(*ev.timestamp_ms);
        }
    }

    List<int> trigger_ids;
    trigger_ids.reserve(detections.size());
    for (const auto& [trigger_id, _] : detections) {
        trigger_ids.push_back(trigger_id);
    }
    std::sort(trigger_ids.begin(), trigger_ids.end());

    json caps = json::array();
    json scans = json::array();
    json groups = json::array();

    size_t idx = 0;
    while (idx < trigger_ids.size()) {
        if (idx + 2 >= trigger_ids.size()) {
            break;
        }

        const int t0 = trigger_ids[idx];
        const int t1 = trigger_ids[idx + 1];
        const int t2 = trigger_ids[idx + 2];
        if (t1 != t0 + 1 || t2 != t0 + 2) {
            ++idx;
            continue;
        }

        const List<int> group_triggers = {t0, t1, t2};
        const String group_id = "G" + std::to_string(t0);
        const String batch_id = "B" + std::to_string(t0);

        json group_caps = json::array();
        json group_scans = json::array();
        bool complete = true;
        int cap_index = 0;

        for (const int trigger_id : group_triggers) {
            const auto detection_it = detections.find(trigger_id);
            const std::map<String, YoloDetectionLine> cameras =
                detection_it == detections.end() ? std::map<String, YoloDetectionLine>{} : detection_it->second;

            if (cameras.size() != 4) {
                complete = false;
                break;
            }

            const int scan_pass = [&]() {
                const auto it = trigger_scan_pass.find(trigger_id);
                return it == trigger_scan_pass.end() ? 0 : it->second;
            }();

            const YoloTriggerInfo yolo = [&]() {
                const auto it = yolo_by_trigger.find(trigger_id);
                return it == yolo_by_trigger.end() ? YoloTriggerInfo{} : it->second;
            }();

            const String scan_id = "S" + std::to_string(trigger_id);
            int scan_caps = 0;

            List<String> camera_uuids;
            camera_uuids.reserve(cameras.size());
            for (const auto& [camera_uuid, _] : cameras) {
                camera_uuids.push_back(camera_uuid);
            }
            std::sort(camera_uuids.begin(), camera_uuids.end());

            for (const String& camera_uuid : camera_uuids) {
                const YoloDetectionLine& detection = cameras.at(camera_uuid);
                ++cap_index;
                ++scan_caps;

                const auto [result, defects] = result_and_defects(detection.result_codes);

                Map<String, int> lat;
                const auto lat_it = cap_latencies.find({trigger_id, camera_uuid});
                if (lat_it != cap_latencies.end()) {
                    lat = lat_it->second;
                }

                json cap = json::object();
                cap["group_id"] = group_id;
                cap["batch_id"] = batch_id;
                cap["scan_id"] = scan_id;
                cap["line_id"] = line_id;
                cap["device_id"] = device_id;
                cap["scan_pass"] = scan_pass;
                cap["row"] = scan_pass;
                cap["camera_uuid"] = camera_uuid;
                cap["cap_index"] = cap_index;
                cap["trigger_id"] = trigger_id;
                cap["result"] = result;
                cap["defects"] = defects;
                cap["is_ok"] = detection.is_ok;
                cap["timestamp"] = format_iso8601_cn(detection.timestamp_ms);
                merge_latencies(cap, lat);
                group_caps.push_back(std::move(cap));
            }

            json scan = json::object();
            scan["scan_id"] = scan_id;
            scan["trigger_id"] = trigger_id;
            scan["scan_pass"] = scan_pass;
            scan["group_id"] = group_id;
            scan["yolo_image_count"] = json_or_null(yolo.yolo_image_count);
            scan["yolo_infer_ms"] = json_or_null(yolo.yolo_infer_ms);
            scan["timestamp_start"] = timestamp_json_or_null(yolo.timestamp_start);
            scan["timestamp_end"] = timestamp_json_or_null(yolo.timestamp_end);
            scan["cap_count"] = scan_caps;
            group_scans.push_back(std::move(scan));
        }

        if (complete && group_caps.size() == 12) {
            List<Int64> cap_ts_ms;
            cap_ts_ms.reserve(group_caps.size());
            for (const auto& cap : group_caps) {
                const Optional<Int64> ts = parse_timestamp_ms(cap.at("timestamp").get<std::string>());
                if (ts.has_value()) {
                    cap_ts_ms.push_back(*ts);
                }
            }

            for (auto& cap : group_caps) {
                caps.push_back(std::move(cap));
            }
            for (auto& scan : group_scans) {
                scans.push_back(std::move(scan));
            }

            const Int64 min_ts = *std::min_element(cap_ts_ms.begin(), cap_ts_ms.end());
            const Int64 max_ts = *std::max_element(cap_ts_ms.begin(), cap_ts_ms.end());
            bool plc_group_complete = false;
            for (const Int64 plc_ts : plc_complete_times_ms) {
                if (min_ts <= plc_ts && plc_ts <= max_ts) {
                    plc_group_complete = true;
                    break;
                }
            }

            json group = json::object();
            group["group_id"] = group_id;
            group["batch_id"] = batch_id;
            group["trigger_ids"] = trigger_ids_json(group_triggers);
            group["timestamp_start"] = format_iso8601_cn(min_ts);
            group["timestamp_end"] = format_iso8601_cn(max_ts);
            group["scan_count"] = 3;
            group["cap_count"] = 12;
            group["plc_group_complete"] = plc_group_complete;
            groups.push_back(std::move(group));
        } else if (group_caps.size() > 0 && !complete_groups_only) {
            List<Int64> cap_ts_ms;
            cap_ts_ms.reserve(group_caps.size());
            for (const auto& cap : group_caps) {
                const Optional<Int64> ts = parse_timestamp_ms(cap.at("timestamp").get<std::string>());
                if (ts.has_value()) {
                    cap_ts_ms.push_back(*ts);
                }
            }

            for (auto& cap : group_caps) {
                caps.push_back(std::move(cap));
            }
            for (auto& scan : group_scans) {
                scans.push_back(std::move(scan));
            }

            const Int64 min_ts = *std::min_element(cap_ts_ms.begin(), cap_ts_ms.end());
            const Int64 max_ts = *std::max_element(cap_ts_ms.begin(), cap_ts_ms.end());

            json group = json::object();
            group["group_id"] = group_id;
            group["batch_id"] = batch_id;
            group["trigger_ids"] = trigger_ids_json(group_triggers);
            group["timestamp_start"] = format_iso8601_cn(min_ts);
            group["timestamp_end"] = format_iso8601_cn(max_ts);
            group["scan_count"] = static_cast<int>(group_scans.size());
            group["cap_count"] = static_cast<int>(group_caps.size());
            group["plc_group_complete"] = false;
            groups.push_back(std::move(group));
        } else if (group_caps.size() > 0) {
            std::cerr << "跳过残缺分析组 " << group_id << "：trigger=["
                      << t0 << "," << t1 << "," << t2 << "]，cap 数="
                      << group_caps.size() << std::endl;
        }

        idx += 3;
    }

    DetectionRecords records;
    records.caps = std::move(caps);
    records.scans = std::move(scans);
    records.groups = std::move(groups);
    return records;
}

json filter_caps(
    const json& caps,
    Optional<Int64> time_range_start_ms,
    Optional<Int64> time_range_end_ms,
    Optional<String> group_id,
    Optional<String> batch_id,
    Optional<String> camera_uuid) {
    json out = caps;

    if (group_id.has_value()) {
        const auto [gid, bid] = normalize_group_filter(*group_id);
        json filtered = json::array();
        for (const auto& cap : out) {
            if (cap.value("group_id", String("")) == gid || cap.value("batch_id", String("")) == bid) {
                filtered.push_back(cap);
            }
        }
        out = std::move(filtered);
    } else if (batch_id.has_value()) {
        const auto [gid, bid] = normalize_group_filter(*batch_id);
        json filtered = json::array();
        for (const auto& cap : out) {
            if (cap.value("batch_id", String("")) == bid || cap.value("group_id", String("")) == gid) {
                filtered.push_back(cap);
            }
        }
        out = std::move(filtered);
    }

    if (camera_uuid.has_value()) {
        json filtered = json::array();
        for (const auto& cap : out) {
            if (cap.value("camera_uuid", String("")) == *camera_uuid) {
                filtered.push_back(cap);
            }
        }
        out = std::move(filtered);
    }

    if (time_range_start_ms.has_value() || time_range_end_ms.has_value()) {
        json filtered = json::array();
        for (const auto& cap : out) {
            const Optional<Int64> ts = parse_timestamp_ms(cap.at("timestamp").get<std::string>());
            if (!ts.has_value()) {
                continue;
            }
            if (time_range_start_ms.has_value() && *ts < *time_range_start_ms) {
                continue;
            }
            if (time_range_end_ms.has_value() && *ts > *time_range_end_ms) {
                continue;
            }
            filtered.push_back(cap);
        }
        out = std::move(filtered);
    }

    return out;
}

}  // namespace industrial_agent
