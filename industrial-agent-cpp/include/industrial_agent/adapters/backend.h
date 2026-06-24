#pragma once

#include "services/backend.h"

namespace industrial_agent {

class HttpBackendClient : public BackendClient {
public:
    HttpBackendClient(const String& base_url,
                      const String& fetch_path,
                      Double timeout_seconds,
                      Int max_retries);

    BackendData fetch_data(const DataRequest& request, const Map<String, String>& context) override;

private:
    String base_url_;
    String fetch_path_;
    Double timeout_seconds_;
    Int max_retries_;
};

}
