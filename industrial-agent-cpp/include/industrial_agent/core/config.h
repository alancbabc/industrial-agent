#pragma once

#include "schemas/types.h"

namespace industrial_agent {

class AppSettings {
public:
    static AppSettings& get();

    String dashscope_api_key;
    String dashscope_base_url;
    String qwen_model;
    Double qwen_planner_temperature;
    Double qwen_answer_temperature;
    Double qwen_chat_temperature;

    String backend_mode;
    String backend_base_url;
    String backend_fetch_path;
    Double backend_timeout_seconds;
    Int backend_max_retries;

    String db_dsn;
    String db_log_source_file;

    String skills_registry_path;

    void load_from_env();
    void load_from_file(const String& path);

private:
    AppSettings();
    AppSettings(const AppSettings&) = delete;
    AppSettings& operator=(const AppSettings&) = delete;
};

AppSettings& get_settings();

}
