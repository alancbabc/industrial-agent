#include "services/mock_backend.h"
#include <chrono>
#include <random>

namespace industrial_agent {

MockBackendClient::MockBackendClient(const Map<String, String>& context)
    : fixed_context_(context) {}

BackendData MockBackendClient::fetch_data(const DataRequest& request, const Map<String, String>& context) {
    (void)request;
    BackendData data;

    Map<String, String> merged_context = fixed_context_;
    merged_context.insert(context.begin(), context.end());

    if (merged_context.count("batch_id")) {
        data.machine_id = "M" + merged_context.at("batch_id").substr(0, 3);
    } else if (merged_context.count("line_id")) {
        data.machine_id = "M" + merged_context.at("line_id");
    } else if (merged_context.count("machine_id")) {
        data.machine_id = merged_context.at("machine_id");
    } else {
        data.machine_id = "M001";
    }

    std::random_device rd;
    std::mt19937 gen(rd());

    std::uniform_int_distribution<> output_dis(50, 100);
    data.output_count = output_dis(gen);

    std::uniform_int_distribution<> downtime_dis(0, 30);
    data.downtime_minutes = downtime_dis(gen);

    std::uniform_int_distribution<> target_dis(80, 120);
    data.target_output = target_dis(gen);

    auto now = std::chrono::system_clock::now();
    std::uniform_int_distribution<> hours_dis(1, 8);
    auto hours = hours_dis(gen);
    data.machine_start_time = now - std::chrono::hours(hours);

    return data;
}

}
