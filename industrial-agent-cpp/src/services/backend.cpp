#include "services/backend.h"

#include "adapters/backend.h"

namespace industrial_agent {

BackendClient* create_backend_client(const String& mode,
                                     const String& base_url,
                                     const String& fetch_path,
                                     Double timeout_seconds,
                                     Int max_retries) {
    if (mode == "http") {
        return new HttpBackendClient(base_url, fetch_path, timeout_seconds, max_retries);
    }
    return new HttpBackendClient("", fetch_path, timeout_seconds, max_retries);
}

}  // namespace industrial_agent
