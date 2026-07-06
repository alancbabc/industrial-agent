#include "core/config.h"
#include <cstdlib>
#include <fstream>
#include <sstream>

namespace industrial_agent {

static String get_env(const String& key, const String& default_val = "") {
    const char* val = std::getenv(key.c_str());
    return val ? String(val) : default_val;
}

static String trim(const String& s) {
    size_t start = s.find_first_not_of(" \t\r\n");
    if (start == String::npos) return "";
    size_t end = s.find_last_not_of(" \t\r\n");
    return s.substr(start, end - start + 1);
}

AppSettings::AppSettings() {
    dashscope_api_key = "";
    dashscope_base_url = "https://dashscope.aliyuncs.com/compatible-mode/v1";
    qwen_model = "qwen-plus";
    qwen_planner_temperature = 0.0;
    qwen_answer_temperature = 0.2;
    qwen_chat_temperature = 0.7;
    backend_mode = "mock";
    backend_base_url = "";
    backend_fetch_path = "/api/v1/production/batch-data";
    backend_timeout_seconds = 10.0;
    backend_max_retries = 2;
    db_dsn = "sqlite:///data/detection.db";
    db_log_source_file = "log_snippet.txt";
    skills_registry_path = "";
}

AppSettings& AppSettings::get() {
    static AppSettings instance;
    return instance;
}

void AppSettings::load_from_env() {
    dashscope_api_key = get_env("DASHSCOPE_API_KEY", dashscope_api_key);
    dashscope_base_url = get_env("DASHSCOPE_BASE_URL", dashscope_base_url);
    qwen_model = get_env("QWEN_MODEL", qwen_model);

    auto planner_temp = get_env("QWEN_PLANNER_TEMPERATURE", "");
    if (!planner_temp.empty()) {
        try { qwen_planner_temperature = std::stod(planner_temp); } catch (...) {}
    }
    auto answer_temp = get_env("QWEN_ANSWER_TEMPERATURE", "");
    if (!answer_temp.empty()) {
        try { qwen_answer_temperature = std::stod(answer_temp); } catch (...) {}
    }
    auto chat_temp = get_env("QWEN_CHAT_TEMPERATURE", "");
    if (!chat_temp.empty()) {
        try { qwen_chat_temperature = std::stod(chat_temp); } catch (...) {}
    }

    backend_mode = get_env("BACKEND_MODE", backend_mode);
    backend_base_url = get_env("BACKEND_BASE_URL", backend_base_url);
    backend_fetch_path = get_env("BACKEND_FETCH_PATH", backend_fetch_path);

    auto timeout = get_env("BACKEND_TIMEOUT_SECONDS", "");
    if (!timeout.empty()) {
        try { backend_timeout_seconds = std::stod(timeout); } catch (...) {}
    }
    auto retries = get_env("BACKEND_MAX_RETRIES", "");
    if (!retries.empty()) {
        try { backend_max_retries = std::stoi(retries); } catch (...) {}
    }

    skills_registry_path = get_env("SKILLS_REGISTRY_PATH", skills_registry_path);
    db_dsn = get_env("DB_DSN", db_dsn);
    db_log_source_file = get_env("DB_LOG_SOURCE_FILE", db_log_source_file);
}

void AppSettings::load_from_file(const String& path) {
    std::ifstream file(path);
    if (!file.is_open()) return;

    String line;
    while (std::getline(file, line)) {
        line = trim(line);
        if (line.empty() || line[0] == '#') continue;

        size_t eq_pos = line.find('=');
        if (eq_pos == String::npos) continue;

        String key = trim(line.substr(0, eq_pos));
        String value = trim(line.substr(eq_pos + 1));

        if (key == "DASHSCOPE_API_KEY") dashscope_api_key = value;
        else if (key == "DASHSCOPE_BASE_URL") dashscope_base_url = value;
        else if (key == "QWEN_MODEL") qwen_model = value;
        else if (key == "QWEN_PLANNER_TEMPERATURE") {
            try { qwen_planner_temperature = std::stod(value); } catch (...) {}
        }
        else if (key == "QWEN_ANSWER_TEMPERATURE") {
            try { qwen_answer_temperature = std::stod(value); } catch (...) {}
        }
        else if (key == "QWEN_CHAT_TEMPERATURE") {
            try { qwen_chat_temperature = std::stod(value); } catch (...) {}
        }
        else if (key == "BACKEND_MODE") backend_mode = value;
        else if (key == "BACKEND_BASE_URL") backend_base_url = value;
        else if (key == "BACKEND_FETCH_PATH") backend_fetch_path = value;
        else if (key == "BACKEND_TIMEOUT_SECONDS") {
            try { backend_timeout_seconds = std::stod(value); } catch (...) {}
        }
        else if (key == "BACKEND_MAX_RETRIES") {
            try { backend_max_retries = std::stoi(value); } catch (...) {}
        }
        else if (key == "SKILLS_REGISTRY_PATH") skills_registry_path = value;
        else if (key == "DB_DSN") db_dsn = value;
        else if (key == "DB_LOG_SOURCE_FILE") db_log_source_file = value;
    }
}

AppSettings& get_settings() {
    auto& settings = AppSettings::get();
    settings.load_from_env();
    std::ifstream dotenv(".env");
    if (dotenv.is_open()) {
        settings.load_from_file(".env");
    }
    return settings;
}

}
