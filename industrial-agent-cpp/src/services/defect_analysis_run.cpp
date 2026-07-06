#include "services/defect_analysis_run.h"

#include "core/config.h"
#include "net/http_client.h"
#include "operators/defect.h"
#include "prompts/defect_analysis_context.h"
#include "services/db_backend.h"
#include "util/datetime_util.h"

#include <stdexcept>

namespace industrial_agent {
namespace {

constexpr const char* kDefectAnswerSystem = R"(你是五粮液瓶盖缺陷检测场景的故障排查分析专家。你会收到：
1. 用户原话与项目背景知识
2. 四维度统计数据（整体 / 组 / 相机 / 扫描 / NG 瓶盖明细）
3. 系统预计算的观察结论与扁平指标（数值已由代码确定）

你的职责是基于给定数据做故障排查与原因分析，输出中文自然语言（不要 JSON）。

输出必须包含以下结构（使用清晰小标题）：
1. **现象摘要** — 引用 overall 指标，不得改写 NG 数、不良率、计数
2. **异常定位** — 具体到 group_id、scan_pass/排、camera_uuid、NG cap（引用 ng_caps）
3. **原因假设** — 分三类列出，每条必须有数据证据：
   - 质量（来料/瓶盖物理缺陷）
   - 设备（相机取图延迟、PLC 闭环 plc_group_complete、工位）
   - 算法（YOLO 推理耗时 yolo_infer_ms、漏检/误检）
4. **排查建议** — 按优先级给出可执行步骤
5. **待确认信息** — 数据不足时明确说明，禁止无证据臆测

硬性约束：禁止改写任何给定数值；禁止自行重新统计；无证据不下结论。)";

String invoke_defect_llm(const String& system_prompt, const String& human_prompt) {
    const AppSettings& settings = get_settings();
    if (settings.dashscope_api_key.empty()) {
        throw std::runtime_error("DASHSCOPE_API_KEY 未配置");
    }

    json body = json::object();
    body["model"] = settings.qwen_model;
    body["temperature"] = settings.qwen_answer_temperature;
    body["messages"] = json::array({
        json{{"role", "system"}, {"content", system_prompt}},
        json{{"role", "user"}, {"content", human_prompt}},
    });

    const String url = settings.dashscope_base_url + "/chat/completions";
    const String response = http_post_json(url, body.dump(), settings.dashscope_api_key, 120000);

    json parsed = json::parse(response);
    if (parsed.contains("choices") && parsed["choices"].is_array() && !parsed["choices"].empty()) {
        const auto& choice = parsed["choices"][0];
        if (choice.contains("message") && choice["message"].contains("content")) {
            return choice["message"]["content"].get<std::string>();
        }
    }
    throw std::runtime_error("LLM 返回空内容");
}

}  // namespace

json run_defect_analysis(const DefectAnalysisRunRequest& req) {
    const TimeRange range = parse_time_range_iso(req.time_start_iso, req.time_end_iso);
    if (!range.start_ms.has_value() || !range.end_ms.has_value()) {
        throw std::runtime_error("无法解析时间窗口");
    }

    DefectDataRequest data_req;
    data_req.time_range_start_ms = range.start_ms;
    data_req.time_range_end_ms = range.end_ms;
    data_req.group_id = req.group_id;
    data_req.batch_id = req.batch_id;
    data_req.camera_uuid = req.camera_uuid;
    data_req.line_id = req.line_id;
    data_req.device_id = req.device_id;

    const DetectionRecords detection = fetch_detection_records(
        data_req,
        req.db_dsn,
        req.log_source_file,
        req.default_line_id,
        req.default_device_id);

    json meta = json::object();
    if (req.group_id.has_value()) meta["group_id"] = *req.group_id;
    if (req.batch_id.has_value()) meta["batch_id"] = *req.batch_id;
    if (req.line_id.has_value()) meta["line_id"] = *req.line_id;
    else if (detection.caps.is_array() && !detection.caps.empty()) {
        meta["line_id"] = detection.caps[0].value("line_id", req.default_line_id);
    }
    if (req.device_id.has_value()) meta["device_id"] = *req.device_id;
    else if (detection.caps.is_array() && !detection.caps.empty()) {
        meta["device_id"] = detection.caps[0].value("device_id", req.default_device_id);
    }

    const json aggregated = aggregate_defect_records(
        detection.caps, meta, detection.scans, detection.groups);

    const String time_start_out = format_iso8601_cn(*range.start_ms);
    const String time_end_out = format_iso8601_cn(*range.end_ms);
    const String analysis_goal =
        "分析 " + time_start_out + " ~ " + time_end_out + " 时段缺陷与故障";

    const json steps = json::array({
        json{{"step", 1}, {"action", "fetch_data"}, {"description", "从 DB 按时间窗口读取并解析 log"}},
        json{{"step", 2}, {"action", "compute"}, {"description", "四维度统计与观察结论"}},
        json{{"step", 3}, {"action", "summarize"}, {"description", "LLM 故障排查（可选）"}},
    });

    const json payload = build_defect_payload(analysis_goal, steps, aggregated, req.question);

    json metrics_summary = json::object();
    if (payload.contains("metrics") && payload["metrics"].is_object()) {
        for (auto it = payload["metrics"].begin(); it != payload["metrics"].end(); ++it) {
            if (it.key() != "detection_stats") {
                metrics_summary[it.key()] = it.value();
            }
        }
    }

    json result = json::object();
    result["query"] = json{
        {"time_range_start", time_start_out},
        {"time_range_end", time_end_out},
        {"backend_mode", req.backend_mode},
        {"db_dsn", req.db_dsn},
        {"db_log_source_file", req.log_source_file},
    };
    result["observations"] = payload.value("observations", json::array());
    result["llm_stats_view"] = payload.value("llm_stats_view", json::object());
    result["metrics_summary"] = std::move(metrics_summary);

    if (req.invoke_llm) {
        const String human = payload.value(
            "llm_context",
            build_fault_analysis_prompt(payload, req.question));
        try {
            result["llm_answer"] = invoke_defect_llm(kDefectAnswerSystem, human);
        } catch (const std::exception& ex) {
            result["llm_error"] = ex.what();
        }
    }

    return result;
}

}  // namespace industrial_agent
