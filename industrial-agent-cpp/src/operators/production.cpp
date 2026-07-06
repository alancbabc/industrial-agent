#include "operators/production.h"

#include <cmath>
#include <iomanip>
#include <sstream>

namespace industrial_agent {

static std::chrono::system_clock::time_point now_or_default(const Optional<Timestamp>& opt_now) {
    return opt_now.has_value() ? *opt_now : std::chrono::system_clock::now();
}

ProductionMetrics build_production_metrics(const BackendData& backend_data, const Optional<Timestamp>& opt_now) {
    ProductionMetrics metrics;
    Timestamp now = now_or_default(opt_now);

    if (backend_data.machine_start_time.has_value()) {
        double runtime_minutes = std::chrono::duration<double>(now - *backend_data.machine_start_time).count() / 60.0;
        metrics.data["runtime_minutes"] = std::round(runtime_minutes * 10.0) / 10.0;
    }

    if (backend_data.output_count.has_value() && backend_data.target_output.has_value() && *backend_data.target_output != 0) {
        double output_rate = static_cast<double>(*backend_data.output_count) / static_cast<double>(*backend_data.target_output);
        metrics.data["output_rate"] = std::round(output_rate * 10000.0) / 10000.0;
    }

    if (backend_data.downtime_minutes.has_value()) {
        auto it = metrics.data.find("runtime_minutes");
        if (it != metrics.data.end() && it->second > 0) {
            double availability = 1.0 - (static_cast<double>(*backend_data.downtime_minutes) / it->second);
            metrics.data["availability_rate"] = std::round(std::max(0.0, availability) * 10000.0) / 10000.0;
        }
    }

    return metrics;
}

List<String> build_production_observations(const BackendData& backend_data, const Map<String, Double>& metrics) {
    List<String> obs;

    if (backend_data.machine_id.has_value()) {
        std::ostringstream oss;
        oss << "Current machine is " << *backend_data.machine_id << ".";
        obs.push_back(oss.str());
    }

    auto it = metrics.find("runtime_minutes");
    if (it != metrics.end()) {
        std::ostringstream oss;
        oss << "Machine runtime is approximately " << std::fixed << std::setprecision(1) << it->second << " minutes.";
        obs.push_back(oss.str());
    }

    it = metrics.find("output_rate");
    if (it != metrics.end()) {
        std::ostringstream oss;
        oss << "Output rate is " << std::fixed << std::setprecision(2) << (it->second * 100) << "%.";
        obs.push_back(oss.str());
    }

    it = metrics.find("availability_rate");
    if (it != metrics.end()) {
        std::ostringstream oss;
        oss << "Availability rate is approximately " << std::fixed << std::setprecision(2) << (it->second * 100) << "%.";
        obs.push_back(oss.str());
    }

    return obs;
}

ProductionPayload build_production_payload(const String& analysis_goal, const List<nlohmann::json>& steps, const BackendData& backend_data, const Optional<Timestamp>& opt_now) {
    ProductionPayload payload;
    payload.analysis_goal = analysis_goal;
    payload.steps = steps;

    ProductionMetrics metrics = build_production_metrics(backend_data, opt_now);
    payload.metrics = metrics.data;

    payload.observations = build_production_observations(backend_data, metrics.data);
    payload.backend_summary = backend_data.to_prompt_text();

    return payload;
}

nlohmann::json ProductionMetrics::to_json() const {
    nlohmann::json j;
    for (const auto& pair : data) {
        j[pair.first] = pair.second;
    }
    return j;
}

nlohmann::json ProductionPayload::to_json() const {
    nlohmann::json j;
    j["analysis_goal"] = analysis_goal;
    j["steps"] = nlohmann::json::array();
    for (size_t i = 0; i < steps.size(); ++i) {
        j["steps"].push_back(steps[i]);
    }
    j["metrics"] = nlohmann::json::object();
    for (const auto& pair : metrics) {
        j["metrics"][pair.first] = pair.second;
    }
    j["observations"] = nlohmann::json::array();
    for (size_t i = 0; i < observations.size(); ++i) {
        j["observations"].push_back(observations[i]);
    }
    j["backend_summary"] = backend_summary;
    return j;
}

}