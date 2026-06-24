#pragma once

#include "services/backend.h"

namespace industrial_agent {

class MockBackendClient : public BackendClient {
public:
    explicit MockBackendClient(const Map<String, String>& context);

    BackendData fetch_data(const DataRequest& request, const Map<String, String>& context) override;

private:
    Map<String, String> fixed_context_;
};

}
