#pragma once

#include "schemas/types.h"
#include "schemas/backend_data.h"

namespace industrial_agent {

struct ProductionMetrics {
    Map<String, Double> data;

    nlohmann::json to_json() const;
};

struct ProductionPayload {
    String analysis_goal;
    List<nlohmann::json> steps;
    Map<String, Double> metrics;
    List<String> observations;
    String backend_summary;

    nlohmann::json to_json() const;
};

ProductionMetrics build_production_metrics(const BackendData& backend_data, const Optional<Timestamp>& now = std::nullopt);

List<String> build_production_observations(const BackendData& backend_data, const Map<String, Double>& metrics);

ProductionPayload build_production_payload(
    const String& analysis_goal,
    const List<nlohmann::json>& steps,
    const BackendData& backend_data,
    const Optional<Timestamp>& now = std::nullopt
);

}
