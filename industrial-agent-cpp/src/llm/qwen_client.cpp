#include "llm/qwen_client.h"

#include "core/config.h"
#include "net/http_client.h"
#include "schemas/planner_decision.h"

#include <algorithm>
#include <cctype>

namespace industrial_agent {

QwenClient::QwenClient()
    : api_key_(get_settings().dashscope_api_key)
    , base_url_(get_settings().dashscope_base_url)
    , model_(get_settings().qwen_model) {
}

QwenClient::QwenClient(const String& api_key, const String& base_url, const String& model)
    : api_key_(api_key)
    , base_url_(base_url)
    , model_(model) {
}

json QwenClient::do_chat(const json& body, Double temperature) const {
    if (api_key_.empty()) {
        throw std::runtime_error("Qwen API key not configured");
    }

    json request_body = body;
    request_body["model"] = model_;
    if (temperature >= 0) {
        request_body["temperature"] = temperature;
    }

    const String url = base_url_ + "/chat/completions";
    const String response = http_post_json(url, request_body.dump(), api_key_, 120000);
    return json::parse(response);
}

static bool is_math_expression(const String& text) {
    String s = text;
    std::transform(s.begin(), s.end(), s.begin(), ::tolower);

    if (s.find("calculate") != String::npos || s.find("compute") != String::npos ||
        s.find("what is") != String::npos || s.find("solve") != String::npos) {
        return true;
    }

    int digit_count = 0;
    int op_count = 0;
    for (char c : text) {
        if (std::isdigit(static_cast<unsigned char>(c))) digit_count++;
        if (c == '+' || c == '-' || c == '*' || c == '/') op_count++;
    }
    return digit_count >= 2 && op_count >= 1;
}

static bool is_defect_query(const String& text) {
    String s = text;
    std::transform(s.begin(), s.end(), s.begin(), ::tolower);
    return s.find("缺陷") != String::npos || s.find("ng") != String::npos ||
           s.find("瓶盖") != String::npos || s.find("不良") != String::npos ||
           s.find("故障") != String::npos || s.find("检测异常") != String::npos;
}

ChatResponse QwenClient::chat(const String& user_message, const List<Message>& history, Double temperature) const {
    List<json> messages;
    messages.push_back({{"role", "system"}, {"content", "You are a helpful assistant."}});
    for (const auto& h : history) {
        messages.push_back({{"role", h.role}, {"content", h.content}});
    }
    messages.push_back({{"role", "user"}, {"content", user_message}});

    json body = {{"messages", messages}};
    json response = do_chat(body, temperature);

    ChatResponse result;
    result.session_id = "default";
    if (response.contains("choices") && response["choices"].is_array() && !response["choices"].empty()) {
        const auto& choice = response["choices"][0];
        if (choice.contains("message") && choice["message"].contains("content")) {
            result.answer = choice["message"]["content"].get<std::string>();
        }
    }
    return result;
}

PlannerDecision QwenClient::plan(const String& user_message, const SessionContext& /*ctx*/) const {
    PlannerDecision decision;
    decision.intent = INTENT_GENERAL_CHAT;

    if (is_math_expression(user_message)) {
        decision.intent = INTENT_MATH_EXPRESSION;
        decision.expression = user_message;
        return decision;
    }
    if (is_defect_query(user_message)) {
        decision.intent = INTENT_DEFECT_DETECTION;
        decision.analysis_goal = "缺陷检测故障分析";
        decision.time_range_start = "2026-06-14T02:45:50+08:00";
        decision.time_range_end = "2026-06-14T02:46:15+08:00";
        return decision;
    }

    const AppSettings& settings = get_settings();
    if (api_key_.empty()) {
        return decision;
    }

    const String system_prompt =
        "Classify intent as math_expression, production_analysis, defect_detection, or general_chat. "
        "Output JSON only with intent and optional expression/time_range_start/time_range_end.";

    json body = {{"messages", json::array({
        {{"role", "system"}, {"content", system_prompt}},
        {{"role", "user"}, {"content", user_message}},
    })}};

    try {
        json response = do_chat(body, settings.qwen_planner_temperature);
        if (response.contains("choices") && !response["choices"].empty()) {
            String content = response["choices"][0]["message"]["content"].get<std::string>();
            const size_t start = content.find('{');
            const size_t end = content.rfind('}');
            if (start != String::npos && end > start) {
                json plan_json = json::parse(content.substr(start, end - start + 1));
                if (plan_json.contains("intent")) {
                    decision.intent = plan_json["intent"].get<std::string>();
                }
                if (plan_json.contains("expression")) {
                    decision.expression = plan_json["expression"].get<std::string>();
                }
                if (plan_json.contains("time_range_start")) {
                    decision.time_range_start = plan_json["time_range_start"].get<std::string>();
                }
                if (plan_json.contains("time_range_end")) {
                    decision.time_range_end = plan_json["time_range_end"].get<std::string>();
                }
            }
        }
    } catch (...) {
        if (is_defect_query(user_message)) {
            decision.intent = INTENT_DEFECT_DETECTION;
        }
    }

    return decision;
}

ChatResponse QwenClient::answer(const String& question, const json& context, const SessionContext& /*ctx*/) const {
    const AppSettings& settings = get_settings();
    json body = {{"messages", json::array({
        {{"role", "system"}, {"content", "You are a professional data analysis assistant."}},
        {{"role", "user"}, {"content", question + "\nContext: " + context.dump()}},
    })}};
    json response = do_chat(body, settings.qwen_answer_temperature);

    ChatResponse result;
    if (response.contains("choices") && !response["choices"].empty()) {
        result.answer = response["choices"][0]["message"]["content"].get<std::string>();
    }
    return result;
}

String QwenClient::answer_defect(const String& system_prompt, const String& human_prompt) const {
    json body = {{"messages", json::array({
        {{"role", "system"}, {"content", system_prompt}},
        {{"role", "user"}, {"content", human_prompt}},
    })}};
    json response = do_chat(body, get_settings().qwen_answer_temperature);
    if (response.contains("choices") && !response["choices"].empty()) {
        return response["choices"][0]["message"]["content"].get<std::string>();
    }
    throw std::runtime_error("LLM empty response");
}

}  // namespace industrial_agent
