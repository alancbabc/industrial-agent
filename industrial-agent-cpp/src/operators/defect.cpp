#include "operators/defect.h"

#include "operators/detection_stats.h"
#include "util/datetime_util.h"

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <map>
#include <sstream>

namespace industrial_agent {
namespace {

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

Double json_to_double(const json& value) {
    return value.get<Double>();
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

json as_array(const json& value) {
    if (value.is_array()) {
        return value;
    }
    return json::array();
}

Optional<Int> json_optional_int(const json& obj, const char* key) {
    if (!obj.is_object() || !obj.contains(key) || obj.at(key).is_null()) {
        return std::nullopt;
    }
    return json_to_int(obj.at(key));
}

Optional<Double> json_optional_double(const json& obj, const char* key) {
    if (!obj.is_object() || !obj.contains(key) || obj.at(key).is_null()) {
        return std::nullopt;
    }
    return json_to_double(obj.at(key));
}

String backend_data_to_prompt_text(const json& backend_data) {
    std::ostringstream lines;
    bool has_data = false;
    if (backend_data.is_object()) {
        for (auto it = backend_data.begin(); it != backend_data.end(); ++it) {
            if (it.value().is_null()) {
                continue;
            }
            has_data = true;
            if (it.value().is_object() || it.value().is_array()) {
                lines << "- " << it.key() << ": " << it.value().dump() << "\n";
            } else {
                lines << "- " << it.key() << ": " << json_to_string(it.value()) << "\n";
            }
        }
    }
    if (!has_data) {
        return "(无数据)";
    }
    String result = lines.str();
    if (!result.empty() && result.back() == '\n') {
        result.pop_back();
    }
    return result;
}

const char* kDefectCodeHint =
    "缺陷结果码（设备 log 原生）：\n"
    "- OK：合格\n"
    "- HD：划痕类缺陷（Hua Hen / 划痕）\n"
    "- ZW：脏污类缺陷\n"
    "- QL：缺料/缺盖类缺陷\n";

const char* kLayoutHint =
    "设备布局：4 台相机自上而下俯视；1 分析组 = 连续 3 次 trigger × 4 相机 = 12 瓶盖。\n"
    "scan_pass / row：第几次扫描（1–3），与排号一一对应。\n"
    "group_id / batch_id：分析派生 ID（如 G3334 / B3334），设备本身无批次编号。\n";

String load_project_background(int max_chars = 6000) {
    std::ostringstream parts;
    parts << "## 业务场景\n";
    parts << "五粮液瓶盖产线单台检测设备：基于检测 log 做查询、统计与故障分析；"
             "Agent 不替代 YOLO 模型，只解读已计算的统计结果。\n";
    parts << kLayoutHint;
    parts << kDefectCodeHint;
    String combined = parts.str();
    if (static_cast<Int>(combined.size()) > max_chars) {
        return combined.substr(0, max_chars - 20) + "\n\n...(背景已截断)";
    }
    return combined;
}

bool result_is_ng(const json& item) {
    return item.is_object() && item.contains("result")
        && item.at("result").is_string() && item.at("result").get<std::string>() == "NG";
}

json build_llm_stats_view(const json& detection_stats, int max_ok_cap_samples = 0) {
    if (!detection_stats.is_object()) {
        return json::object();
    }

    json caps = as_array(detection_stats.contains("caps") ? detection_stats.at("caps") : json::array());
    json ng_caps = json::array();
    json ok_caps = json::array();
    for (const auto& cap : caps) {
        if (result_is_ng(cap)) {
            ng_caps.push_back(cap);
        } else {
            ok_caps.push_back(cap);
        }
    }

    json ok_summary = json::object();
    ok_summary["ok_count"] = static_cast<int>(ok_caps.size());
    ok_summary["note"] = "OK 瓶盖明细已省略，见 by_group / by_camera 汇总。";
    if (max_ok_cap_samples > 0 && ok_caps.size() > 0) {
        json samples = json::array();
        for (size_t i = 0; i < ok_caps.size() && static_cast<Int>(i) < max_ok_cap_samples; ++i) {
            samples.push_back(ok_caps[i]);
        }
        ok_summary["samples"] = samples;
    }

    json view = json::object();
    if (detection_stats.contains("overall")) {
        view["overall"] = detection_stats.at("overall");
    } else {
        view["overall"] = nullptr;
    }
    if (detection_stats.contains("by_group")) {
        view["by_group"] = detection_stats.at("by_group");
    } else {
        view["by_group"] = nullptr;
    }
    if (detection_stats.contains("by_camera")) {
        view["by_camera"] = detection_stats.at("by_camera");
    } else {
        view["by_camera"] = nullptr;
    }
    if (detection_stats.contains("by_scan")) {
        view["by_scan"] = detection_stats.at("by_scan");
    } else {
        view["by_scan"] = nullptr;
    }
    view["ng_caps"] = ng_caps;
    view["ok_caps_summary"] = ok_summary;

    if (ng_caps.size() < caps.size()) {
        std::ostringstream note;
        note << "共 " << caps.size() << " 条 cap；LLM 视图含 " << ng_caps.size()
             << " 条 NG 全明细，OK " << ok_caps.size() << " 条已汇总。";
        view["caps_truncation_note"] = note.str();
    }
    return view;
}

String build_fault_analysis_prompt(const json& payload, const String& user_message, int max_ok_cap_samples = 0) {
    const String background = load_project_background();
    const json& metrics = payload.is_object() && payload.contains("metrics") ? payload.at("metrics") : json::object();

    json stats_source = json(nullptr);
    if (metrics.is_object() && metrics.contains("detection_stats") && !metrics.at("detection_stats").is_null()) {
        stats_source = metrics.at("detection_stats");
    } else if (payload.contains("detection_stats")) {
        stats_source = payload.at("detection_stats");
    }
    const json stats_view = build_llm_stats_view(stats_source, max_ok_cap_samples);

    const json& steps = payload.contains("steps") ? payload.at("steps") : json::array();
    const json& observations = payload.contains("observations") ? payload.at("observations") : json::array();

    std::ostringstream obs_text;
    if (!observations.is_array() || observations.size() == 0) {
        obs_text << "- 无明显结论";
    } else {
        for (const auto& obs : observations) {
            obs_text << "- " << json_to_string(obs) << "\n";
        }
        String obs_str = obs_text.str();
        if (!obs_str.empty() && obs_str.back() == '\n') {
            obs_str.pop_back();
        }
        obs_text.str("");
        obs_text << obs_str;
    }

    json flat_metrics = json::object();
    if (metrics.is_object()) {
        for (auto it = metrics.begin(); it != metrics.end(); ++it) {
            if (it.key() != "detection_stats") {
                flat_metrics[it.key()] = it.value();
            }
        }
    }

    String analysis_goal;
    if (payload.contains("analysis_goal") && payload.at("analysis_goal").is_string()) {
        analysis_goal = payload.at("analysis_goal").get<std::string>();
    }

    std::ostringstream prompt;
    prompt << "用户原话：" << user_message << "\n\n";
    prompt << "分析目标：" << analysis_goal << "\n\n";
    prompt << "## 项目背景与领域知识\n" << background << "\n\n";
    prompt << "## 执行计划\n" << steps.dump(2) << "\n\n";
    prompt << "## 四维度统计数据（不得改写其中数值）\n" << stats_view.dump(2) << "\n\n";
    prompt << "## 系统预计算观察结论\n" << obs_text.str() << "\n\n";
    prompt << "## 扁平指标摘要\n" << flat_metrics.dump(2) << "\n\n";
    prompt << "请按系统要求的结构输出故障排查与原因分析。";
    return prompt.str();
}

std::pair<String, Int> max_map_entry(const json& obj) {
    String key;
    Int value = 0;
    bool first = true;
    for (auto it = obj.begin(); it != obj.end(); ++it) {
        Int v = json_to_int(it.value());
        if (first || v > value) {
            key = it.key();
            value = v;
            first = false;
        }
    }
    return {key, value};
}

json max_by_ng_rate(const json& obj) {
    json best;
    Double best_rate = -1.0;
    bool first = true;
    for (auto it = obj.begin(); it != obj.end(); ++it) {
        if (!it.value().is_object()) {
            continue;
        }
        Double rate = 0.0;
        if (it.value().contains("ng_rate") && !it.value().at("ng_rate").is_null()) {
            rate = json_to_double(it.value().at("ng_rate"));
        }
        if (first || rate > best_rate) {
            best_rate = rate;
            best = it.value();
            first = false;
        }
    }
    return best;
}

String format_fixed(Double value, int precision) {
    std::ostringstream oss;
    oss << std::fixed << std::setprecision(precision) << value;
    return oss.str();
}

}  // namespace

json aggregate_defect_records(
    const json& records,
    const json& meta_in,
    const std::optional<json>& scans_opt,
    const std::optional<json>& groups_opt) {
    json meta = meta_in.is_object() ? meta_in : json::object();
    const json recs = as_array(records);
    const Int total = static_cast<Int>(recs.size());

    json ng_records = json::array();
    for (const auto& rec : recs) {
        if (result_is_ng(rec)) {
            ng_records.push_back(rec);
        }
    }
    const Int ng_count = static_cast<Int>(ng_records.size());
    const Int ok_count = total - ng_count;
    const Double defect_rate = total
        ? std::round(static_cast<double>(ng_count) / static_cast<double>(total) * 10000.0) / 10000.0
        : 0.0;

    std::map<String, Int> by_type;
    std::map<String, Int> by_camera;
    std::map<String, Int> by_row;
    std::map<String, Int> by_scan;

    std::vector<Int> lat_trigger;
    std::vector<Int> lat_receive;
    std::vector<Int> lat_result;

    for (const auto& rec : recs) {
        if (rec.contains("latency_trigger_to_receive_ms")
            && !rec.at("latency_trigger_to_receive_ms").is_null()) {
            lat_trigger.push_back(json_to_int(rec.at("latency_trigger_to_receive_ms")));
        }
        if (rec.contains("latency_receive_to_detect_ms")
            && !rec.at("latency_receive_to_detect_ms").is_null()) {
            lat_receive.push_back(json_to_int(rec.at("latency_receive_to_detect_ms")));
        }
        if (rec.contains("latency_todetect_to_result_ms")
            && !rec.at("latency_todetect_to_result_ms").is_null()) {
            lat_result.push_back(json_to_int(rec.at("latency_todetect_to_result_ms")));
        }
    }

    for (const auto& rec : ng_records) {
        String cam;
        if (rec.contains("camera_uuid") && json_truthy(rec.at("camera_uuid"))) {
            cam = json_to_string(rec.at("camera_uuid"));
        } else if (rec.contains("camera_id") && json_truthy(rec.at("camera_id"))) {
            cam = json_to_string(rec.at("camera_id"));
        }

        String row;
        if (rec.contains("row") && !rec.at("row").is_null()) {
            row = json_to_string(rec.at("row"));
        }

        String scan;
        if (rec.contains("scan_pass") && !rec.at("scan_pass").is_null()) {
            scan = json_to_string(rec.at("scan_pass"));
        }

        by_camera[cam] += 1;
        by_row[row] += 1;
        by_scan[scan] += 1;

        const json& defects = rec.contains("defects") && !rec.at("defects").is_null()
            ? rec.at("defects")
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
    for (const auto& rec : recs) {
        if (rec.contains("timestamp") && !rec.at("timestamp").is_null() && rec.at("timestamp").is_string()) {
            if (auto ts = parse_timestamp_ms(rec.at("timestamp").get<std::string>())) {
                timestamps.push_back(*ts);
            }
        }
    }

    auto [scans, groups] = filter_scans_and_groups(
        recs,
        scans_opt.has_value() ? as_array(*scans_opt) : json::array(),
        groups_opt.has_value() ? as_array(*groups_opt) : json::array());

    std::vector<Int> yolo_times;
    if (scans.size() > 0) {
        for (const auto& scan : scans) {
            if (scan.contains("yolo_infer_ms") && !scan.at("yolo_infer_ms").is_null()) {
                yolo_times.push_back(json_to_int(scan.at("yolo_infer_ms")));
            }
        }
    }

    if (recs.size() > 0) {
        const json& first = recs[0];
        if (!meta.contains("group_id") || !json_truthy(meta.at("group_id"))) {
            if (first.contains("group_id") && json_truthy(first.at("group_id"))) {
                meta["group_id"] = first.at("group_id");
            }
        }
        if (!meta.contains("batch_id") || !json_truthy(meta.at("batch_id"))) {
            if (first.contains("batch_id") && json_truthy(first.at("batch_id"))) {
                meta["batch_id"] = first.at("batch_id");
            }
        }
    }

    json payload = meta;
    payload["total_caps"] = total;
    payload["ok_count"] = ok_count;
    payload["ng_count"] = ng_count;
    payload["defect_rate"] = defect_rate;
    payload["defect_by_type"] = json::object();
    for (const auto& [k, v] : by_type) {
        payload["defect_by_type"][k] = v;
    }
    payload["defect_by_camera"] = json::object();
    for (const auto& [k, v] : by_camera) {
        payload["defect_by_camera"]["camera_" + k] = v;
    }
    payload["defect_by_row"] = json::object();
    for (const auto& [k, v] : by_row) {
        payload["defect_by_row"]["row_" + k] = v;
    }
    payload["defect_by_scan_pass"] = json::object();
    for (const auto& [k, v] : by_scan) {
        payload["defect_by_scan_pass"]["pass_" + k] = v;
    }
    payload["ng_records"] = ng_records;

    if (auto avg = avg_values(lat_trigger)) {
        payload["avg_latency_trigger_to_receive_ms"] = *avg;
    } else {
        payload["avg_latency_trigger_to_receive_ms"] = nullptr;
    }
    if (auto avg = avg_values(lat_receive)) {
        payload["avg_latency_receive_to_detect_ms"] = *avg;
    } else {
        payload["avg_latency_receive_to_detect_ms"] = nullptr;
    }
    if (auto avg = avg_values(lat_result)) {
        payload["avg_latency_todetect_to_result_ms"] = *avg;
    } else {
        payload["avg_latency_todetect_to_result_ms"] = nullptr;
    }
    if (auto avg = avg_values(yolo_times)) {
        payload["avg_yolo_infer_ms"] = *avg;
    } else {
        payload["avg_yolo_infer_ms"] = nullptr;
    }

    if (scans_opt.has_value()) {
        payload["scan_count"] = static_cast<int>(scans.size());
    } else {
        payload["scan_count"] = nullptr;
    }
    if (groups_opt.has_value()) {
        payload["group_count"] = static_cast<int>(groups.size());
    } else {
        payload["group_count"] = nullptr;
    }

    if (!timestamps.empty()) {
        const Int64 min_ts = *std::min_element(timestamps.begin(), timestamps.end());
        const Int64 max_ts = *std::max_element(timestamps.begin(), timestamps.end());
        payload["time_range_start"] = format_iso8601_cn(min_ts);
        payload["time_range_end"] = format_iso8601_cn(max_ts);
    }

    payload["detection_stats"] = build_detection_stats(recs, scans, groups, meta);
    return payload;
}

json build_defect_metrics(const json& backend_data) {
    json metrics = json::object();

    const auto total = json_optional_int(backend_data, "total_caps");
    const auto ng = json_optional_int(backend_data, "ng_count");
    const auto ok = json_optional_int(backend_data, "ok_count");

    if (total.has_value() && ng.has_value()) {
        if (backend_data.contains("defect_rate") && !backend_data.at("defect_rate").is_null()) {
            metrics["ng_rate"] = backend_data.at("defect_rate");
        } else {
            metrics["ng_rate"] = *total
                ? std::round(static_cast<double>(*ng) / static_cast<double>(*total) * 10000.0) / 10000.0
                : 0.0;
        }
    }
    if (ok.has_value() && total.has_value()) {
        metrics["ok_rate"] = *total
            ? std::round(static_cast<double>(*ok) / static_cast<double>(*total) * 10000.0) / 10000.0
            : 0.0;
    }

    if (backend_data.contains("defect_by_type")
        && backend_data.at("defect_by_type").is_object()
        && backend_data.at("defect_by_type").size() > 0) {
        const json& by_type = backend_data.at("defect_by_type");
        Int total_defects = 0;
        for (auto it = by_type.begin(); it != by_type.end(); ++it) {
            total_defects += json_to_int(it.value());
        }
        metrics["defect_by_type"] = by_type;
        metrics["total_defect_events"] = total_defects;
        if (total_defects > 0) {
            auto [top_type, top_count] = max_map_entry(by_type);
            metrics["top_defect_type"] = top_type;
            metrics["top_defect_type_count"] = top_count;
            metrics["top_defect_type_share"] = std::round(static_cast<double>(top_count) / static_cast<double>(total_defects) * 10000.0) / 10000.0;
        }
    }

    if (backend_data.contains("defect_by_camera")
        && backend_data.at("defect_by_camera").is_object()
        && backend_data.at("defect_by_camera").size() > 0) {
        const json& by_cam = backend_data.at("defect_by_camera");
        metrics["defect_by_camera"] = by_cam;
        auto [worst_cam, worst_count] = max_map_entry(by_cam);
        metrics["worst_camera"] = worst_cam;
        metrics["worst_camera_ng_count"] = worst_count;
    }

    if (backend_data.contains("defect_by_row")
        && backend_data.at("defect_by_row").is_object()
        && backend_data.at("defect_by_row").size() > 0) {
        const json& by_row = backend_data.at("defect_by_row");
        metrics["defect_by_row"] = by_row;
        auto [worst_row, worst_count] = max_map_entry(by_row);
        metrics["worst_row"] = worst_row;
        metrics["worst_row_ng_count"] = worst_count;
    }

    if (backend_data.contains("defect_by_scan_pass") && !backend_data.at("defect_by_scan_pass").is_null()) {
        metrics["defect_by_scan_pass"] = backend_data.at("defect_by_scan_pass");
    }

    if (backend_data.contains("avg_latency_trigger_to_receive_ms")
        && !backend_data.at("avg_latency_trigger_to_receive_ms").is_null()) {
        metrics["avg_latency_trigger_to_receive_ms"] = backend_data.at("avg_latency_trigger_to_receive_ms");
    }
    if (backend_data.contains("avg_latency_receive_to_detect_ms")
        && !backend_data.at("avg_latency_receive_to_detect_ms").is_null()) {
        metrics["avg_latency_receive_to_detect_ms"] = backend_data.at("avg_latency_receive_to_detect_ms");
    }
    if (backend_data.contains("avg_latency_todetect_to_result_ms")
        && !backend_data.at("avg_latency_todetect_to_result_ms").is_null()) {
        metrics["avg_latency_todetect_to_result_ms"] = backend_data.at("avg_latency_todetect_to_result_ms");
    }
    if (backend_data.contains("avg_yolo_infer_ms") && !backend_data.at("avg_yolo_infer_ms").is_null()) {
        metrics["avg_yolo_infer_ms"] = backend_data.at("avg_yolo_infer_ms");
    }
    if (backend_data.contains("scan_count") && !backend_data.at("scan_count").is_null()) {
        metrics["scan_count"] = backend_data.at("scan_count");
    }
    if (backend_data.contains("group_count") && !backend_data.at("group_count").is_null()) {
        metrics["group_count"] = backend_data.at("group_count");
    }

    if (backend_data.contains("detection_stats") && backend_data.at("detection_stats").is_object()) {
        const json& stats = backend_data.at("detection_stats");
        metrics["detection_stats"] = stats;
        const json& overall = stats.contains("overall") ? stats.at("overall") : json::object();
        if (overall.is_object()
            && overall.contains("total_caps") && !overall.at("total_caps").is_null()
            && overall.contains("ng_count") && !overall.at("ng_count").is_null()) {
            if (!metrics.contains("ng_rate")) {
                if (overall.contains("ng_rate")) {
                    metrics["ng_rate"] = overall.at("ng_rate");
                } else {
                    metrics["ng_rate"] = nullptr;
                }
            }
        }
        if (stats.contains("by_group") && stats.at("by_group").is_object()) {
            metrics["group_stats_count"] = static_cast<int>(stats.at("by_group").size());
        }
        if (stats.contains("by_camera") && stats.at("by_camera").is_object()) {
            metrics["camera_stats_count"] = static_cast<int>(stats.at("by_camera").size());
        }
        if (stats.contains("caps") && stats.at("caps").is_array()) {
            metrics["cap_record_count"] = static_cast<int>(stats.at("caps").size());
        }
    }

    return metrics;
}

json build_defect_observations(const json& backend_data, const json& metrics) {
    json obs = json::array();

    auto append = [&](const String& line) {
        obs.push_back(line);
    };

    if (backend_data.contains("batch_id") && json_truthy(backend_data.at("batch_id"))) {
        append("当前分析批次为 " + json_to_string(backend_data.at("batch_id")) + "。");
    }
    if (backend_data.contains("group_id") && json_truthy(backend_data.at("group_id"))) {
        append("分析组 " + json_to_string(backend_data.at("group_id")) + "。");
    }
    if (backend_data.contains("line_id") && json_truthy(backend_data.at("line_id"))) {
        append("产线 " + json_to_string(backend_data.at("line_id")) + "。");
    }
    if (backend_data.contains("device_id") && json_truthy(backend_data.at("device_id"))) {
        append("检测设备 " + json_to_string(backend_data.at("device_id")) + "。");
    }

    const auto total = json_optional_int(backend_data, "total_caps");
    const auto ng = json_optional_int(backend_data, "ng_count");
    if (total.has_value() && ng.has_value()) {
        Double rate_pct = 0.0;
        if (metrics.contains("ng_rate") && !metrics.at("ng_rate").is_null()) {
            rate_pct = json_to_double(metrics.at("ng_rate")) * 100.0;
        }
        std::ostringstream line;
        line << "共检测 " << *total << " 个瓶盖，NG " << *ng << " 个，不良率 "
             << format_fixed(rate_pct, 2) << "%。";
        append(line.str());
    }

    if (metrics.contains("top_defect_type")) {
        Double share_pct = 0.0;
        if (metrics.contains("top_defect_type_share") && !metrics.at("top_defect_type_share").is_null()) {
            share_pct = json_to_double(metrics.at("top_defect_type_share")) * 100.0;
        }
        std::ostringstream line;
        line << "主要缺陷类型为 " << json_to_string(metrics.at("top_defect_type")) << "，"
             << "占缺陷事件 " << format_fixed(share_pct, 1) << "%。";
        append(line.str());
    }

    if (metrics.contains("worst_camera")) {
        std::ostringstream line;
        line << "NG 最多的相机为 " << json_to_string(metrics.at("worst_camera")) << "，"
             << "共 " << json_to_int(metrics.at("worst_camera_ng_count")) << " 个 NG。";
        append(line.str());
    }

    if (metrics.contains("worst_row")) {
        std::ostringstream line;
        line << "NG 最多的排为 " << json_to_string(metrics.at("worst_row")) << "，"
             << "共 " << json_to_int(metrics.at("worst_row_ng_count")) << " 个 NG。";
        append(line.str());
    }

    if (backend_data.contains("avg_yolo_infer_ms") && !backend_data.at("avg_yolo_infer_ms").is_null()) {
        std::ostringstream line;
        line << "平均 YOLO 推理耗时 "
             << format_fixed(json_to_double(backend_data.at("avg_yolo_infer_ms")), 0) << " ms。";
        append(line.str());
    }

    if (backend_data.contains("avg_latency_todetect_to_result_ms")
        && !backend_data.at("avg_latency_todetect_to_result_ms").is_null()) {
        std::ostringstream line;
        line << "平均送检到结果耗时 "
             << format_fixed(json_to_double(backend_data.at("avg_latency_todetect_to_result_ms")), 0) << " ms。";
        append(line.str());
    }

    if (backend_data.contains("detection_stats") && backend_data.at("detection_stats").is_object()) {
        const json& stats = backend_data.at("detection_stats");
        const json& by_group = stats.contains("by_group") ? stats.at("by_group") : json::object();
        const json& by_camera = stats.contains("by_camera") ? stats.at("by_camera") : json::object();

        if (by_group.is_object() && by_group.size() > 0) {
            json worst_group = max_by_ng_rate(by_group);
            if (worst_group.is_object()
                && worst_group.contains("ng_count")
                && json_to_int(worst_group.at("ng_count")) > 0) {
                Double ng_rate_pct = 0.0;
                if (worst_group.contains("ng_rate") && !worst_group.at("ng_rate").is_null()) {
                    ng_rate_pct = json_to_double(worst_group.at("ng_rate")) * 100.0;
                }
                std::ostringstream line;
                String group_id;
                if (worst_group.contains("group_id")) {
                    group_id = json_to_string(worst_group.at("group_id"));
                }
                Int ng_count = worst_group.contains("ng_count") ? json_to_int(worst_group.at("ng_count")) : 0;
                Int total_caps = worst_group.contains("total_caps") ? json_to_int(worst_group.at("total_caps")) : 0;
                line << "NG 率最高的分析组为 " << group_id
                     << "，NG " << ng_count << "/" << total_caps << " （"
                     << format_fixed(ng_rate_pct, 2) << "%）。";
                append(line.str());
            }
        }

        if (by_camera.is_object() && by_camera.size() > 0) {
            json worst_cam = max_by_ng_rate(by_camera);
            if (worst_cam.is_object()
                && worst_cam.contains("ng_count")
                && json_to_int(worst_cam.at("ng_count")) > 0) {
                Double ng_rate_pct = 0.0;
                if (worst_cam.contains("ng_rate") && !worst_cam.at("ng_rate").is_null()) {
                    ng_rate_pct = json_to_double(worst_cam.at("ng_rate")) * 100.0;
                }
                std::ostringstream line;
                String camera_uuid;
                if (worst_cam.contains("camera_uuid")) {
                    camera_uuid = json_to_string(worst_cam.at("camera_uuid"));
                }
                Int ng_count = worst_cam.contains("ng_count") ? json_to_int(worst_cam.at("ng_count")) : 0;
                Int total_caps = worst_cam.contains("total_caps") ? json_to_int(worst_cam.at("total_caps")) : 0;
                line << "NG 率最高的相机为 " << camera_uuid
                     << "，NG " << ng_count << "/" << total_caps << " （"
                     << format_fixed(ng_rate_pct, 2) << "%）。";
                append(line.str());
            }
        }

        const json& by_scan = stats.contains("by_scan") ? stats.at("by_scan") : json::object();
        json slow_scans = json::array();
        if (by_scan.is_object()) {
            for (auto it = by_scan.begin(); it != by_scan.end(); ++it) {
                if (it.value().contains("yolo_infer_ms") && !it.value().at("yolo_infer_ms").is_null()) {
                    if (json_to_int(it.value().at("yolo_infer_ms")) > 600) {
                        slow_scans.push_back(it.value());
                    }
                }
            }
        }
        if (slow_scans.size() > 0) {
            json worst = slow_scans[0];
            Int worst_ms = json_to_int(worst.at("yolo_infer_ms"));
            for (size_t i = 1; i < slow_scans.size(); ++i) {
                Int ms = json_to_int(slow_scans[i].at("yolo_infer_ms"));
                if (ms > worst_ms) {
                    worst_ms = ms;
                    worst = slow_scans[i];
                }
            }
            std::ostringstream line;
            String scan_id;
            if (worst.contains("scan_id")) {
                scan_id = json_to_string(worst.at("scan_id"));
            }
            line << "YOLO 推理偏慢的扫描 " << scan_id
                 << "，耗时 " << json_to_int(worst.at("yolo_infer_ms")) << " ms。";
            append(line.str());
        }

        Int incomplete_plc = 0;
        if (by_group.is_object()) {
            for (auto it = by_group.begin(); it != by_group.end(); ++it) {
                if (it.value().contains("plc_group_complete")
                    && it.value().at("plc_group_complete").is_boolean()
                    && it.value().at("plc_group_complete").get<bool>() == false) {
                    incomplete_plc += 1;
                }
            }
        }
        if (incomplete_plc > 0) {
            std::ostringstream line;
            line << incomplete_plc << " 个分析组未检测到 PLC 批次回写完成信号（plc_group_complete=false）。";
            append(line.str());
        }
    }

    return obs;
}

json build_defect_payload(
    const String& analysis_goal,
    const json& steps,
    const json& backend_data,
    const String& user_message) {
    const json metrics = build_defect_metrics(backend_data);
    const json observations = build_defect_observations(backend_data, metrics);

    json payload = json::object();
    payload["analysis_goal"] = analysis_goal;
    payload["steps"] = steps;
    payload["metrics"] = metrics;
    payload["observations"] = observations;
    payload["backend_summary"] = backend_data_to_prompt_text(backend_data);
    if (backend_data.contains("detection_stats")) {
        payload["detection_stats"] = backend_data.at("detection_stats");
    } else {
        payload["detection_stats"] = nullptr;
    }

    payload["llm_stats_view"] = build_llm_stats_view(
        backend_data.contains("detection_stats") ? backend_data.at("detection_stats") : json(nullptr));

    const String effective_message = user_message.empty() ? analysis_goal : user_message;
    payload["llm_context"] = build_fault_analysis_prompt(payload, effective_message);

    return payload;
}

}  // namespace industrial_agent
