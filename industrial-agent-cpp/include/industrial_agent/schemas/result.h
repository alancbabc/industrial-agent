#pragma once

#include "schemas/types.h"

namespace industrial_agent {

struct ResultData {
    Timestamp timestamp;
    Map<String, json> extra;

    json to_json() const;
    static ResultData from_json(const json& j);
};

struct Result {
    static constexpr const char* TYPE = "object";
    String type = TYPE;
    Timestamp generated_at;
    ResultData data;

    json to_json() const;
    static Result from_json(const json& j);

    static Result build(Timestamp generated_at, Timestamp data_timestamp,
                        const Map<String, json>& extra = {});
};

}
