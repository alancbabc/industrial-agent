#include "prompts/defect_analysis_context.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace industrial_agent {
namespace {

constexpr const char* kDefectCodeHint = R"(缺陷结果码（设备 log 原生）：
- OK：合格
- HD：划痕类缺陷（Hua Hen / 划痕）
- ZW：脏污类缺陷
- QL：缺料/缺盖类缺陷
)";

constexpr const char* kLayoutHint = R"(设备布局：4 台相机自上而下俯视；1 分析组 = 连续 3 次 trigger × 4 相机 = 12 瓶盖。
scan_pass / row：第几次扫描（1–3），与排号一一对应。
group_id / batch_id：分析派生 ID（如 G3334 / B3334），设备本身无批次编号。
)";

String read_file_if_exists(const std::filesystem::path& path) {
    if (!std::filesystem::is_regular_file(path)) {
        return "";
    }
    std::ifstream in(path, std::ios::binary);
    if (!in.is_open()) {
        return "";
    }
    std::ostringstream oss;
    oss << in.rdbuf();
    return oss.str();
}

String extract_markdown_section(const String& text, const String& heading) {
    const size_t start = text.find(heading);
    if (start == String::npos) {
        return "";
    }
    const size_t end = text.find("\n## ", start + heading.size());
    if (end != String::npos && end > start) {
        return text.substr(start, end - start);
    }
    return text.substr(start);
}

List<std::filesystem::path> repo_root_candidates() {
    List<std::filesystem::path> roots;
    roots.push_back(std::filesystem::current_path());
    roots.push_back(std::filesystem::current_path().parent_path());
    roots.push_back(std::filesystem::current_path().parent_path().parent_path());

    std::error_code ec;
    const std::filesystem::path here = std::filesystem::path(__FILE__);
    const std::filesystem::path canonical = std::filesystem::weakly_canonical(here, ec);
    if (!ec) {
        if (canonical.has_parent_path()) {
            roots.push_back(canonical.parent_path().parent_path().parent_path());
        }
    }

    List<std::filesystem::path> unique_roots;
    for (const auto& root : roots) {
        if (std::find(unique_roots.begin(), unique_roots.end(), root) == unique_roots.end()) {
            unique_roots.push_back(root);
        }
    }
    return unique_roots;
}

std::filesystem::path find_repo_file(const char* relative_path) {
    for (const auto& root : repo_root_candidates()) {
        const std::filesystem::path direct = root / relative_path;
        if (std::filesystem::is_regular_file(direct)) {
            return direct;
        }
        const std::filesystem::path sibling = root / ".." / relative_path;
        std::error_code ec;
        const std::filesystem::path canonical = std::filesystem::weakly_canonical(sibling, ec);
        if (!ec && std::filesystem::is_regular_file(canonical)) {
            return canonical;
        }
    }
    return {};
}

String truncate_background(const String& combined, Int max_chars) {
    if (max_chars <= 0 || static_cast<Int>(combined.size()) <= max_chars) {
        return combined;
    }
    const Int keep = std::max(0, max_chars - 20);
    return combined.substr(0, static_cast<size_t>(keep)) + "\n\n...(背景已截断)";
}

}  // namespace

String load_project_background(Int max_chars) {
    List<String> parts;
    parts.push_back("## 业务场景\n");
    parts.push_back(
        "五粮液瓶盖产线单台检测设备：基于检测 log 做查询、统计与故障分析；"
        "Agent 不替代 YOLO 模型，只解读已计算的统计结果。\n");
    parts.push_back(kLayoutHint);
    parts.push_back(kDefectCodeHint);

    const std::filesystem::path bg_path = find_repo_file("docs/BACKGROUND.md");
    if (!bg_path.empty()) {
        const String text = read_file_if_exists(bg_path);
        for (const char* section :
             {"## 2. 检测设备与成像", "## 3. 检测流程", "## 7. 术语表"}) {
            const String chunk = extract_markdown_section(text, section);
            if (!chunk.empty()) {
                String trimmed = chunk;
                while (!trimmed.empty() && (trimmed.back() == '\n' || trimmed.back() == '\r')) {
                    trimmed.pop_back();
                }
                parts.push_back(trimmed);
                parts.push_back("");
            }
        }
    }

    const std::filesystem::path field_map_path = find_repo_file("data_example/LOG_FIELD_MAP.md");
    if (!field_map_path.empty()) {
        String field_map = read_file_if_exists(field_map_path);
        if (field_map.size() > 2000) {
            field_map = field_map.substr(0, 2000);
        }
        parts.push_back("## Log 字段与统计粒度\n");
        parts.push_back(field_map);
    }

    std::ostringstream combined;
    for (size_t i = 0; i < parts.size(); ++i) {
        if (i > 0) {
            combined << '\n';
        }
        combined << parts[i];
    }
    String out = combined.str();
    while (!out.empty() && (out.back() == '\n' || out.back() == '\r' || out.back() == ' ')) {
        out.pop_back();
    }
    return truncate_background(out, max_chars);
}

json build_llm_stats_view(const json& detection_stats, Int max_ok_cap_samples) {
    if (detection_stats.is_null() || (detection_stats.is_object() && detection_stats.empty())) {
        return json::object();
    }

    json caps = json::array();
    if (detection_stats.contains("caps") && detection_stats["caps"].is_array()) {
        caps = detection_stats["caps"];
    }

    json ng_caps = json::array();
    json ok_caps = json::array();
    for (const auto& cap : caps) {
        const String result = cap.value("result", "");
        if (result == "NG") {
            ng_caps.push_back(cap);
        } else {
            ok_caps.push_back(cap);
        }
    }

    json ok_summary = json::object();
    ok_summary["ok_count"] = ok_caps.size();
    ok_summary["note"] = "OK 瓶盖明细已省略，见 by_group / by_camera 汇总。";
    if (max_ok_cap_samples > 0 && !ok_caps.empty()) {
        json samples = json::array();
        const size_t limit = std::min(ok_caps.size(), static_cast<size_t>(max_ok_cap_samples));
        for (size_t i = 0; i < limit; ++i) {
            samples.push_back(ok_caps[i]);
        }
        ok_summary["samples"] = std::move(samples);
    }

    json view = json::object();
    if (detection_stats.contains("overall")) {
        view["overall"] = detection_stats["overall"];
    }
    if (detection_stats.contains("by_group")) {
        view["by_group"] = detection_stats["by_group"];
    }
    if (detection_stats.contains("by_camera")) {
        view["by_camera"] = detection_stats["by_camera"];
    }
    if (detection_stats.contains("by_scan")) {
        view["by_scan"] = detection_stats["by_scan"];
    }
    view["ng_caps"] = std::move(ng_caps);
    view["ok_caps_summary"] = std::move(ok_summary);

    if (ng_caps.size() < caps.size()) {
        std::ostringstream note;
        note << "共 " << caps.size() << " 条 cap；LLM 视图含 " << ng_caps.size()
             << " 条 NG 全明细，OK " << ok_caps.size() << " 条已汇总。";
        view["caps_truncation_note"] = note.str();
    }
    return view;
}

String build_fault_analysis_prompt(
    const json& payload,
    const String& user_message,
    Int max_ok_cap_samples) {
    const String background = load_project_background();
    const json metrics = payload.value("metrics", json::object());

    json stats_source = json::object();
    if (metrics.contains("detection_stats")) {
        stats_source = metrics["detection_stats"];
    } else if (payload.contains("detection_stats")) {
        stats_source = payload["detection_stats"];
    }

    const json stats_view = build_llm_stats_view(stats_source, max_ok_cap_samples);
    const json steps = payload.value("steps", json::array());
    const json observations = payload.value("observations", json::array());

    String obs_text = "- 无明显结论";
    if (observations.is_array() && !observations.empty()) {
        std::ostringstream oss;
        for (size_t i = 0; i < observations.size(); ++i) {
            if (i > 0) {
                oss << '\n';
            }
            oss << "- " << observations[i].get<std::string>();
        }
        obs_text = oss.str();
    }

    json flat_metrics = json::object();
    if (metrics.is_object()) {
        for (auto it = metrics.begin(); it != metrics.end(); ++it) {
            if (it.key() != "detection_stats") {
                flat_metrics[it.key()] = it.value();
            }
        }
    }

    std::ostringstream out;
    out << "用户原话：" << user_message << "\n\n";
    out << "分析目标：" << payload.value("analysis_goal", "") << "\n\n";
    out << "## 项目背景与领域知识\n" << background << "\n\n";
    out << "## 执行计划\n" << steps.dump(2) << "\n\n";
    out << "## 四维度统计数据（不得改写其中数值）\n" << stats_view.dump(2) << "\n\n";
    out << "## 系统预计算观察结论\n" << obs_text << "\n\n";
    out << "## 扁平指标摘要\n" << flat_metrics.dump(2) << "\n\n";
    out << "请按系统要求的结构输出故障排查与原因分析。";
    return out.str();
}

}  // namespace industrial_agent
