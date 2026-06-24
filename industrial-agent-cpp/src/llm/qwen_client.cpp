#include "llm/qwen_client.h"
#include "core/config.h"
#include <windows.h>
#include <winhttp.h>
#include <sstream>
#include <iomanip>
#include <chrono>
#include <algorithm>

#pragma comment(lib, "winhttp.lib")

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

static String http_post(const String& url, const String& body, const String& api_key, int timeout_ms) {
    URL_COMPONENTS urlComp;
    ZeroMemory(&urlComp, sizeof(urlComp));
    urlComp.dwStructSize = sizeof(urlComp);
    
    wchar_t hostName[256] = {0};
    wchar_t urlPath[1024] = {0};
    urlComp.lpszHostName = hostName;
    urlComp.dwHostNameLength = sizeof(hostName) / sizeof(hostName[0]);
    urlComp.lpszUrlPath = urlPath;
    urlComp.dwUrlPathLength = sizeof(urlPath) / sizeof(urlPath[0]);
    
    std::wstring wurl(url.begin(), url.end());
    if (!WinHttpCrackUrl(wurl.c_str(), 0, 0, &urlComp)) {
        return "{}";
    }
    
    HINTERNET hSession = WinHttpOpen(L"IndustrialAgent/1.0", 
        WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
        WINHTTP_NO_PROXY_NAME, 
        WINHTTP_NO_PROXY_BYPASS, 0);
    if (!hSession) return "{}";
    
    HINTERNET hConnect = WinHttpConnect(hSession, hostName, 
        urlComp.nPort == 0 ? INTERNET_DEFAULT_HTTPS_PORT : urlComp.nPort, 0);
    if (!hConnect) {
        WinHttpCloseHandle(hSession);
        return "{}";
    }
    
    HINTERNET hRequest = WinHttpOpenRequest(hConnect, L"POST", urlPath,
        NULL, WINHTTP_NO_REFERER, 
        WINHTTP_DEFAULT_ACCEPT_TYPES,
        urlComp.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0);
    if (!hRequest) {
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        return "{}";
    }
    
    std::wstring headers = L"Content-Type: application/json\\r\\n";
    headers += L"Authorization: Bearer " + std::wstring(api_key.begin(), api_key.end()) + L"\\r\\n";
    
    BOOL bResults = WinHttpSendRequest(hRequest,
        headers.c_str(), (DWORD)(headers.length() * sizeof(wchar_t)),
        (LPVOID)body.c_str(), (DWORD)body.length(),
        (DWORD)body.length(), 0);
    
    if (!bResults) {
        WinHttpCloseHandle(hRequest);
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        return "{}";
    }
    
    bResults = WinHttpReceiveResponse(hRequest, NULL);
    if (!bResults) {
        WinHttpCloseHandle(hRequest);
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        return "{}";
    }
    
    String response;
    DWORD dwSize = 0;
    DWORD dwDownloaded = 0;
    do {
        dwSize = 0;
        WinHttpQueryDataAvailable(hRequest, &dwSize);
        if (dwSize == 0) break;
        
        std::vector<char> buffer(dwSize + 1);
        ZeroMemory(buffer.data(), dwSize + 1);
        WinHttpReadData(hRequest, buffer.data(), dwSize, &dwDownloaded);
        response.append(buffer.data(), dwDownloaded);
    } while (dwSize > 0);
    
    WinHttpCloseHandle(hRequest);
    WinHttpCloseHandle(hConnect);
    WinHttpCloseHandle(hSession);
    
    return response;
}

static bool is_math_expression(const String& text) {
    String s = text;
    std::transform(s.begin(), s.end(), s.begin(), ::tolower);
    
    if (s.find("calculate") != String::npos ||
        s.find("compute") != String::npos ||
        s.find("evaluate") != String::npos ||
        s.find("what is") != String::npos ||
        s.find("how much is") != String::npos ||
        s.find("solve") != String::npos) {
        return true;
    }
    
    int digit_count = 0;
    int op_count = 0;
    for (char c : text) {
        if (isdigit(c)) digit_count++;
        if (c == '+' || c == '-' || c == '*' || c == '/' || c == '=' || c == '^') op_count++;
    }
    
    return (digit_count >= 2 && op_count >= 1);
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
    
    String url = base_url_ + "/chat/completions";
    String request_str = request_body.dump();
    
    String response = http_post(url, request_str, api_key_, 30000);
    
    try {
        return json::parse(response);
    } catch (...) {
        return json::object();
    }
}

ChatResponse QwenClient::chat(const String& user_message, const List<Message>& history, Double temperature) const {
    List<json> messages;
    
    json system_msg = json::object();
    system_msg["role"] = "system";
    system_msg["content"] = "You are a helpful assistant.";
    messages.push_back(system_msg);
    
    for (size_t i = 0; i < history.size(); ++i) {
        json jmsg = json::object();
        jmsg["role"] = history[i].role;
        jmsg["content"] = history[i].content;
        messages.push_back(jmsg);
    }
    
    json user_msg = json::object();
    user_msg["role"] = "user";
    user_msg["content"] = user_message;
    messages.push_back(user_msg);
    
    json body = json::object();
    body["messages"] = json::array();
    for (size_t i = 0; i < messages.size(); ++i) {
        body["messages"].push_back(messages[i]);
    }
    
    json response = do_chat(body, temperature);
    
    ChatResponse result;
    result.request_id = "";
    result.session_id = "default";
    result.answer = "";
    
    if (response.contains("choices") && response["choices"].is_array() && response["choices"].size() > 0) {
        auto& choice = response["choices"][0];
        if (choice.contains("message") && choice["message"].contains("content")) {
            result.answer = choice["message"]["content"].get<String>();
        }
    }
    
    return result;
}

PlannerDecision QwenClient::plan(const String& user_message, const SessionContext& ctx) const {
    const AppSettings& settings = get_settings();
    
    String system_prompt = "You are an intelligent intent recognition assistant. "
        "Analyze user input and classify it into one of these intents:\n\n"
        "1. math_expression - Any mathematical calculation or arithmetic expression\n"
        "2. general_chat - Regular conversation, questions, or other non-mathematical requests\n\n"
        "Math expression examples: \"2 + 3\", \"5 * (2 + 4)\", \"10 / 2\", \"calculate 5 squared\"\n"
        "General chat examples: \"Hello\", \"How are you?\", \"Tell me about yourself\"\n\n"
        "Output ONLY a valid JSON object with these fields:\n"
        "- intent: \"math_expression\" or \"general_chat\"\n"
        "- expression: the extracted math expression if applicable, otherwise empty string\n"
        "- reasoning: brief explanation of your classification\n\n"
        "DO NOT output anything else except the JSON object.";

    List<json> messages;
    json system_msg = json::object();
    system_msg["role"] = "system";
    system_msg["content"] = system_prompt;
    messages.push_back(system_msg);
    
    json user_msg = json::object();
    user_msg["role"] = "user";
    user_msg["content"] = user_message;
    messages.push_back(user_msg);
    
    json body = json::object();
    body["messages"] = json::array();
    for (size_t i = 0; i < messages.size(); ++i) {
        body["messages"].push_back(messages[i]);
    }
    
    json response = do_chat(body, settings.qwen_planner_temperature);
    
    PlannerDecision decision;
    decision.intent = INTENT_GENERAL_CHAT;
    
    if (response.contains("choices") && response["choices"].is_array() && response["choices"].size() > 0) {
        auto& choice = response["choices"][0];
        if (choice.contains("message") && choice["message"].contains("content")) {
            String content = choice["message"]["content"].get<String>();
            
            try {
                size_t start = content.find('{');
                size_t end = content.rfind('}');
                if (start != String::npos && end != String::npos && end > start) {
                    String json_str = content.substr(start, end - start + 1);
                    json plan_json = json::parse(json_str);
                    
                    if (plan_json.contains("intent")) {
                        decision.intent = plan_json["intent"].get<String>();
                    }
                    
                    if (plan_json.contains("expression")) {
                        decision.expression = plan_json["expression"].get<String>();
                    }
                    
                    if (plan_json.contains("reasoning")) {
                        decision.reasoning = plan_json["reasoning"].get<String>();
                    }
                }
            } catch (...) {
                if (is_math_expression(user_message)) {
                    decision.intent = INTENT_MATH_EXPRESSION;
                    decision.expression = user_message;
                } else {
                    String lower_content = content;
                    std::transform(lower_content.begin(), lower_content.end(), lower_content.begin(), ::tolower);
                    if (lower_content.find("math_expression") != String::npos) {
                        decision.intent = INTENT_MATH_EXPRESSION;
                    }
                }
                decision.reasoning = content;
            }
        }
    }
    
    if (decision.intent == INTENT_GENERAL_CHAT && is_math_expression(user_message)) {
        decision.intent = INTENT_MATH_EXPRESSION;
        decision.expression = user_message;
    }
    
    return decision;
}

ChatResponse QwenClient::answer(const String& question, const json& context, const SessionContext& ctx) const {
    const AppSettings& settings = get_settings();
    
    String system_prompt = "You are a professional data analysis assistant. Please answer the user's question based on the provided data context.";
    
    List<json> messages;
    json system_msg = json::object();
    system_msg["role"] = "system";
    system_msg["content"] = system_prompt;
    messages.push_back(system_msg);
    
    if (!context.is_null()) {
        json context_msg = json::object();
        context_msg["role"] = "assistant";
        context_msg["content"] = "Data context: " + context.dump();
        messages.push_back(context_msg);
    }
    
    json user_msg = json::object();
    user_msg["role"] = "user";
    user_msg["content"] = question;
    messages.push_back(user_msg);
    
    json body = json::object();
    body["messages"] = json::array();
    for (size_t i = 0; i < messages.size(); ++i) {
        body["messages"].push_back(messages[i]);
    }
    
    List<Message> empty_history;
    return chat(question, empty_history, settings.qwen_answer_temperature);
}

}