#pragma once

#include <string>
#include <vector>
#include <optional>
#include <variant>
#include <unordered_map>
#include <chrono>
#include <stdexcept>
#include <sstream>
#include <iomanip>
#include <map>

// 使用简化版 json 实现
#include "json.hpp"

namespace industrial_agent {

using String = std::string;
using Int = int;
using Int64 = long long;
using Double = double;
using Bool = bool;
using Timestamp = std::chrono::system_clock::time_point;

template<typename T>
using Optional = std::optional<T>;

template<typename T>
using List = std::vector<T>;

template<typename K, typename V>
using Map = std::unordered_map<K, V>;

template<typename... Ts>
using Variant = std::variant<Ts...>;

using Bytes = std::vector<char>;

// JSON 类型别名
using json = nlohmann::json;

} // namespace industrial_agent
