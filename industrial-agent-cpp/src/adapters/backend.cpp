#include "adapters/backend.h"

#include "net/http_client.h"

namespace industrial_agent {

HttpBackendClient::HttpBackendClient(const String& base_url,
                                     const String& fetch_path,
                                     Double timeout_seconds,
                                     Int max_retries)
    : base_url_(base_url),
      fetch_path_(fetch_path),
      timeout_seconds_(timeout_seconds),
      max_retries_(max_retries) {}

BackendData HttpBackendClient::fetch_data(const DataRequest& request, const Map<String, String>& /*context*/) {
    (void)request;
    BackendData result;
    if (base_url_.empty()) {
        result.machine_id = "mock_machine";
        result.output_count = 100;
        result.target_output = 120;
        result.downtime_minutes = 30;
        return result;
    }

    String url = base_url_;
    if (!fetch_path_.empty()) {
        if (fetch_path_[0] != '/') url += '/';
        url += fetch_path_;
    }
    try {
        const String response = http_post_json(url, request.to_json().dump(), "", static_cast<int>(timeout_seconds_ * 1000));
        return BackendData::from_json(json::parse(response));
    } catch (...) {
        result.machine_id = "http_error";
        return result;
    }
}

}  // namespace industrial_agent
