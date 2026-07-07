#pragma once

#if defined(_WIN32)
#  if defined(INDUSTRIAL_AGENT_BUILD_SHARED)
#    define INDUSTRIAL_AGENT_API __declspec(dllexport)
#  elif defined(INDUSTRIAL_AGENT_USE_DLL)
#    define INDUSTRIAL_AGENT_API __declspec(dllimport)
#  else
#    define INDUSTRIAL_AGENT_API
#  endif
#  ifndef INDUSTRIAL_AGENT_CALL
#    define INDUSTRIAL_AGENT_CALL __cdecl
#  endif
#else
#  if defined(INDUSTRIAL_AGENT_BUILD_SHARED) && defined(__GNUC__)
#    define INDUSTRIAL_AGENT_API __attribute__((visibility("default")))
#  else
#    define INDUSTRIAL_AGENT_API
#  endif
#  ifndef INDUSTRIAL_AGENT_CALL
#    define INDUSTRIAL_AGENT_CALL
#  endif
#endif

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    const char* time_start_iso;
    const char* time_end_iso;
    const char* question;
    int invoke_llm;
    const char* db_dsn;
    const char* log_source_file;
    const char* line_id;
    const char* device_id;
    const char* batch_id;
    const char* group_id;
    const char* camera_uuid;
} IndustrialAgentDefectRequest;

/** Returns heap-allocated JSON string; free with industrial_agent_free_string. */
INDUSTRIAL_AGENT_API const char* INDUSTRIAL_AGENT_CALL industrial_agent_analyze_defect(
    const IndustrialAgentDefectRequest* req);

/** Full Agent chat (ChatRequest JSON in, ChatResponse JSON out). */
INDUSTRIAL_AGENT_API const char* INDUSTRIAL_AGENT_CALL industrial_agent_chat(
    const char* request_json);

INDUSTRIAL_AGENT_API void INDUSTRIAL_AGENT_CALL industrial_agent_free_string(const char* s);

#ifdef __cplusplus
}
#endif
