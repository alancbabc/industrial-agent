#pragma once

#include "schemas/types.h"

namespace industrial_agent {

/** Cross-platform HTTP POST (libcurl). */
String http_post_json(
    const String& url,
    const String& body,
    const String& bearer_token,
    int timeout_ms = 30000);

}  // namespace industrial_agent
