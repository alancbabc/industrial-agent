#pragma once

#include "schemas/types.h"
#include "schemas/backend_data.h"
#include "schemas/data_request.h"

namespace industrial_agent {

class BackendClient {
public:
    virtual ~BackendClient() = default;
    virtual BackendData fetch_data(const DataRequest& request, const Map<String, String>& context) = 0;
};

BackendClient* create_backend_client(const String& mode,
                                      const String& base_url,
                                      const String& fetch_path,
                                      Double timeout_seconds,
                                      Int max_retries);

}
