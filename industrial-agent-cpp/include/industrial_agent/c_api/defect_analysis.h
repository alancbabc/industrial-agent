#pragma once

#include "schemas/defect_request.h"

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
} IndustrialAgentDefectRequest;

/** Returns heap-allocated JSON string; free with industrial_agent_free_string. */
const char* industrial_agent_analyze_defect(const IndustrialAgentDefectRequest* req);

/** Full Agent chat (ChatRequest JSON in, ChatResponse JSON out). */
const char* industrial_agent_chat(const char* request_json);

void industrial_agent_free_string(const char* s);

#ifdef __cplusplus
}
#endif
