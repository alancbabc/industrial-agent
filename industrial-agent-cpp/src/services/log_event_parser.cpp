#include "services/log_event_parser.h"

#include "util/datetime_util.h"

#include <regex>
#include <sstream>

namespace industrial_agent {

namespace {

const char* kTsPrefix =
    R"(^(\d{4}-\d{2}-\d{2} \d{2}:\d{2}:\d{2}\.\d{3}))";

const std::regex kReBridge(
    std::string(kTsPrefix) +
    R"(.*?\[WuLiangYeProcess::onBridgeDataChanged@\d+\].*?PLC信号桥收到 (\d+))");

const std::regex kReReceive(
    std::string(kTsPrefix) +
    R"(.*?\[CameraData::setReceiveImage@\d+\] 相机 ([A-Z0-9]+), 物料 (\d+), 触发->收图 (\d+)ms)");

const std::regex kReGoDetect(
    std::string(kTsPrefix) +
    R"(.*?\[CameraData::setGoToDetect@\d+\] 相机 ([A-Z0-9]+), 物料 (\d+), 收图->toDetect (\d+)ms)");

const std::regex kReBottle(
    std::string(kTsPrefix) +
    R"(.*?\[CameraData::setBottleResult@\d+\] 相机 ([A-Z0-9]+), 物料 (\d+), toDetect->getResult (\d+)ms)");

const std::regex kReYolo204(
    std::string(kTsPrefix) +
    R"(.*?\[YOLODetector::doWork@204\].*?预计可输入深度学习的图像数量 = (\d+))");

const std::regex kReYolo278(
    std::string(kTsPrefix) +
    R"(.*?\[YOLODetector::doWork@278\].*?outDefectListSize = (\d+), 耗时ms = (\d+))");

const std::regex kReYolo301(
    std::string(kTsPrefix) +
    R"(.*?\[YOLODetector::doWork@301\] 相机 ([A-Z0-9]+) 触发ID (\d+) 检测完成，isOK = ([01]), 结果 = (.+)$)");

const std::regex kReGroupPlc(
    std::string(kTsPrefix) +
    R"(.*?\[WuLiangYeProcess::doWork@394\] 业务主干向PLC发送批次处理结果)");

const std::regex kReTsOnly(kTsPrefix);

String rstrip_newline(const String& raw_line) {
    String line = raw_line;
    while (!line.empty() && (line.back() == '\n' || line.back() == '\r')) {
        line.pop_back();
    }
    return line;
}

Optional<Int64> parse_ts_group(const std::smatch& match) {
    if (match.size() < 2) {
        return std::nullopt;
    }
    return parse_timestamp_ms(match[1].str());
}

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

json codes_to_json(const List<String>& codes) {
    json arr = json::array();
    for (const auto& code : codes) {
        arr.push_back(json(code));
    }
    return arr;
}

LogEvent make_event(LogEventKind kind,
                    Optional<Int64> timestamp_ms,
                    const String& raw_line,
                    Optional<Int> line_no,
                    json payload) {
    LogEvent event;
    event.kind = kind;
    event.timestamp_ms = timestamp_ms;
    event.raw_line = raw_line;
    event.line_no = line_no;
    event.payload = std::move(payload);
    return event;
}

}  // namespace

String log_event_kind_to_string(LogEventKind kind) {
    switch (kind) {
        case LogEventKind::Bridge:
            return "bridge";
        case LogEventKind::ReceiveImage:
            return "receive_image";
        case LogEventKind::GoToDetect:
            return "go_to_detect";
        case LogEventKind::BottleResult:
            return "bottle_result";
        case LogEventKind::YoloPreflight:
            return "yolo_preflight";
        case LogEventKind::YoloInferStart:
            return "yolo_infer_start";
        case LogEventKind::YoloInferEnd:
            return "yolo_infer_end";
        case LogEventKind::YoloDetect:
            return "yolo_detect";
        case LogEventKind::GroupPlcComplete:
            return "group_plc_complete";
        case LogEventKind::Unknown:
            return "unknown";
    }
    return "unknown";
}

LogEvent parse_log_line(const String& raw_line, Optional<Int> line_no) {
    const String line = rstrip_newline(raw_line);
    std::smatch match;

    if (std::regex_search(line, match, kReBridge)) {
        const int scan_pass = std::stoi(match[2].str());
        json payload = json::object();
        payload["scan_pass"] = (scan_pass >= 1 && scan_pass <= 3) ? json(scan_pass) : json(nullptr);
        payload["bridge_signal"] = scan_pass;
        return make_event(LogEventKind::Bridge, parse_ts_group(match), line, line_no, std::move(payload));
    }

    struct CameraPattern {
        LogEventKind kind;
        const std::regex& pattern;
        const char* latency_key;
    };
    const CameraPattern camera_patterns[] = {
        {LogEventKind::ReceiveImage, kReReceive, "latency_trigger_to_receive_ms"},
        {LogEventKind::GoToDetect, kReGoDetect, "latency_receive_to_detect_ms"},
        {LogEventKind::BottleResult, kReBottle, "latency_todetect_to_result_ms"},
    };

    for (const auto& item : camera_patterns) {
        if (std::regex_search(line, match, item.pattern)) {
            json payload = json::object();
            payload["camera_uuid"] = match[2].str();
            payload["trigger_id"] = std::stoi(match[3].str());
            payload[item.latency_key] = std::stoi(match[4].str());
            return make_event(item.kind, parse_ts_group(match), line, line_no, std::move(payload));
        }
    }

    if (std::regex_search(line, match, kReYolo204)) {
        json payload = json::object();
        payload["yolo_image_count"] = std::stoi(match[2].str());
        return make_event(LogEventKind::YoloPreflight, parse_ts_group(match), line, line_no, std::move(payload));
    }

    if (line.find("YOLODetector::doWork@231") != String::npos &&
        line.find("深度学习接口开始推理") != String::npos) {
        Optional<Int64> timestamp_ms;
        if (std::regex_search(line, match, kReTsOnly)) {
            timestamp_ms = parse_ts_group(match);
        }
        return make_event(LogEventKind::YoloInferStart, timestamp_ms, line, line_no, json::object());
    }

    if (std::regex_search(line, match, kReYolo278)) {
        json payload = json::object();
        payload["out_defect_list_size"] = std::stoi(match[2].str());
        payload["yolo_infer_ms"] = std::stoi(match[3].str());
        return make_event(LogEventKind::YoloInferEnd, parse_ts_group(match), line, line_no, std::move(payload));
    }

    if (std::regex_search(line, match, kReYolo301)) {
        json payload = json::object();
        payload["camera_uuid"] = match[2].str();
        payload["trigger_id"] = std::stoi(match[3].str());
        payload["is_ok"] = match[4].str() == "1";
        payload["result_codes"] = codes_to_json(split_result_codes(match[5].str()));
        return make_event(LogEventKind::YoloDetect, parse_ts_group(match), line, line_no, std::move(payload));
    }

    if (std::regex_search(line, match, kReGroupPlc)) {
        return make_event(LogEventKind::GroupPlcComplete, parse_ts_group(match), line, line_no, json::object());
    }

    return make_event(LogEventKind::Unknown, std::nullopt, line, line_no, json::object());
}

List<LogEvent> parse_log_lines(const List<String>& raw_lines, Int line_offset) {
    List<LogEvent> events;
    events.reserve(raw_lines.size());
    for (size_t i = 0; i < raw_lines.size(); ++i) {
        events.push_back(parse_log_line(raw_lines[i], line_offset + static_cast<Int>(i)));
    }
    return events;
}

}  // namespace industrial_agent
