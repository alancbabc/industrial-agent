#pragma once

#include <map>
#include <vector>
#include <string>
#include <variant>
#include <optional>
#include <stdexcept>
#include <sstream>
#include <iostream>

namespace nlohmann {

class json {
public:
    using null_t = std::nullptr_t;
    using bool_t = bool;
    using int_t = int64_t;
    using float_t = double;
    using string_t = std::string;
    using array_t = std::vector<json>;
    using object_t = std::map<std::string, json>;
    
    enum class value_t {
        null,
        boolean,
        number_integer,
        number_float,
        string,
        array,
        object
    };

    json() : type_(value_t::null) {}
    json(std::nullptr_t) : type_(value_t::null) {}
    json(bool b) : type_(value_t::boolean), bool_val_(b) {}
    json(int i) : type_(value_t::number_integer), int_val_(i) {}
    json(int64_t i) : type_(value_t::number_integer), int_val_(i) {}
    json(double d) : type_(value_t::number_float), float_val_(d) {}
    json(const char* s) : type_(value_t::string), string_val_(s) {}
    json(const std::string& s) : type_(value_t::string), string_val_(s) {}
    json(const array_t& a) : type_(value_t::array), array_val_(a) {}
    json(const object_t& o) : type_(value_t::object), object_val_(o) {}
    
    // Initializer list constructors
    json(std::initializer_list<std::pair<const std::string, json>> init) 
        : type_(value_t::object), object_val_(init) {}
    
    json(std::initializer_list<json> init) 
        : type_(value_t::array), array_val_(init) {}
    
    static json array() { return json(array_t()); }
    static json object() { return json(object_t()); }
    
    value_t type() const { return type_; }
    bool is_null() const { return type_ == value_t::null; }
    bool is_boolean() const { return type_ == value_t::boolean; }
    bool is_number_integer() const { return type_ == value_t::number_integer; }
    bool is_number_float() const { return type_ == value_t::number_float; }
    bool is_string() const { return type_ == value_t::string; }
    bool is_array() const { return type_ == value_t::array; }
    bool is_object() const { return type_ == value_t::object; }
    
    bool get_bool() const {
        if (type_ != value_t::boolean) throw std::runtime_error("Not a boolean");
        return bool_val_;
    }
    
    int64_t get_int() const {
        if (type_ != value_t::number_integer) throw std::runtime_error("Not an integer");
        return int_val_;
    }
    
    double get_double() const {
        if (type_ == value_t::number_integer) return static_cast<double>(int_val_);
        if (type_ != value_t::number_float) throw std::runtime_error("Not a number");
        return float_val_;
    }
    
    std::string get_string() const {
        if (type_ != value_t::string) throw std::runtime_error("Not a string");
        return string_val_;
    }
    
    array_t& get_array() {
        if (type_ != value_t::array) throw std::runtime_error("Not an array");
        return array_val_;
    }
    
    const array_t& get_array() const {
        if (type_ != value_t::array) throw std::runtime_error("Not an array");
        return array_val_;
    }
    
    object_t& get_object() {
        if (type_ != value_t::object) throw std::runtime_error("Not an object");
        return object_val_;
    }
    
    const object_t& get_object() const {
        if (type_ != value_t::object) throw std::runtime_error("Not an object");
        return object_val_;
    }
    
    // Template get<T>() method
    template<typename T>
    T get() const;
    
    // at() method
    json& at(const std::string& key) {
        if (type_ != value_t::object) throw std::runtime_error("Not an object");
        auto it = object_val_.find(key);
        if (it == object_val_.end()) throw std::runtime_error("Key not found: " + key);
        return it->second;
    }
    
    const json& at(const std::string& key) const {
        if (type_ != value_t::object) throw std::runtime_error("Not an object");
        auto it = object_val_.find(key);
        if (it == object_val_.end()) throw std::runtime_error("Key not found: " + key);
        return it->second;
    }
    
    json& at(size_t idx) {
        if (type_ != value_t::array) throw std::runtime_error("Not an array");
        if (idx >= array_val_.size()) throw std::runtime_error("Index out of bounds");
        return array_val_[idx];
    }
    
    const json& at(size_t idx) const {
        if (type_ != value_t::array) throw std::runtime_error("Not an array");
        if (idx >= array_val_.size()) throw std::runtime_error("Index out of bounds");
        return array_val_[idx];
    }
    
    // Array operations
    void push_back(const json& j) {
        if (type_ != value_t::array) {
            type_ = value_t::array;
            array_val_ = array_t();
        }
        array_val_.push_back(j);
    }
    
    size_t size() const {
        if (type_ == value_t::array) return array_val_.size();
        if (type_ == value_t::object) return object_val_.size();
        return 0;
    }
    
    // Object operations
    bool contains(const std::string& key) const {
        if (type_ != value_t::object) return false;
        return object_val_.find(key) != object_val_.end();
    }
    
    json& operator[](const std::string& key) {
        if (type_ != value_t::object) {
            type_ = value_t::object;
            object_val_ = object_t();
        }
        return object_val_[key];
    }
    
    const json& operator[](const std::string& key) const {
        if (type_ != value_t::object) throw std::runtime_error("Not an object");
        auto it = object_val_.find(key);
        if (it == object_val_.end()) throw std::runtime_error("Key not found: " + key);
        return it->second;
    }
    
    json& operator[](size_t idx) {
        if (type_ != value_t::array) throw std::runtime_error("Not an array");
        return array_val_[idx];
    }
    
    const json& operator[](size_t idx) const {
        if (type_ != value_t::array) throw std::runtime_error("Not an array");
        return array_val_[idx];
    }
    
    // Iterators - for objects
    object_t::iterator begin() { return object_val_.begin(); }
    object_t::iterator end() { return object_val_.end(); }
    object_t::const_iterator begin() const { return object_val_.begin(); }
    object_t::const_iterator end() const { return object_val_.end(); }
    
    // Iterators - for arrays
    array_t::iterator array_begin() { return array_val_.begin(); }
    array_t::iterator array_end() { return array_val_.end(); }
    array_t::const_iterator array_begin() const { return array_val_.begin(); }
    array_t::const_iterator array_end() const { return array_val_.end(); }
    
    // Parsing (simplified)
    static json parse(const std::string& s);
    
    // Serialization
    std::string dump(int indent = -1) const;
    
    // Value getters with defaults
    template<typename T>
    T value(const std::string& key, const T& default_val) const;
    
private:
    value_t type_;
    bool bool_val_ = false;
    int64_t int_val_ = 0;
    double float_val_ = 0.0;
    std::string string_val_;
    array_t array_val_;
    object_t object_val_;
};

// Template specializations for get<T>()
template<>
inline std::string json::get<std::string>() const {
    return get_string();
}

template<>
inline int json::get<int>() const {
    return static_cast<int>(get_int());
}

template<>
inline int64_t json::get<int64_t>() const {
    return get_int();
}

template<>
inline double json::get<double>() const {
    return get_double();
}

template<>
inline bool json::get<bool>() const {
    return get_bool();
}

// Template specializations for value()
template<>
inline std::string json::value<std::string>(const std::string& key, const std::string& default_val) const {
    if (type_ != value_t::object) return default_val;
    auto it = object_val_.find(key);
    if (it == object_val_.end() || it->second.type_ != value_t::string) return default_val;
    return it->second.string_val_;
}

template<>
inline int json::value<int>(const std::string& key, const int& default_val) const {
    if (type_ != value_t::object) return default_val;
    auto it = object_val_.find(key);
    if (it == object_val_.end()) return default_val;
    if (it->second.type_ == value_t::number_integer) return static_cast<int>(it->second.int_val_);
    return default_val;
}

template<>
inline bool json::value<bool>(const std::string& key, const bool& default_val) const {
    if (type_ != value_t::object) return default_val;
    auto it = object_val_.find(key);
    if (it == object_val_.end() || it->second.type_ != value_t::boolean) return default_val;
    return it->second.bool_val_;
}

// Simple serialization
inline std::string json::dump(int indent) const {
    std::ostringstream oss;
    
    switch (type_) {
        case value_t::null:
            oss << "null";
            break;
        case value_t::boolean:
            oss << (bool_val_ ? "true" : "false");
            break;
        case value_t::number_integer:
            oss << int_val_;
            break;
        case value_t::number_float:
            oss << float_val_;
            break;
        case value_t::string:
            oss << "\"" << string_val_ << "\"";
            break;
        case value_t::array: {
            oss << "[";
            for (size_t i = 0; i < array_val_.size(); ++i) {
                if (i > 0) oss << ",";
                if (indent >= 0) oss << "\n" << std::string(indent, ' ');
                oss << array_val_[i].dump(indent >= 0 ? indent + 2 : -1);
            }
            if (indent >= 0 && !array_val_.empty()) oss << "\n" << std::string(indent - 2, ' ');
            oss << "]";
            break;
        }
        case value_t::object: {
            oss << "{";
            bool first = true;
            for (const auto& [k, v] : object_val_) {
                if (!first) oss << ",";
                first = false;
                if (indent >= 0) oss << "\n" << std::string(indent, ' ');
                oss << "\"" << k << "\":";
                if (indent >= 0) oss << " ";
                oss << v.dump(indent >= 0 ? indent + 2 : -1);
            }
            if (indent >= 0 && !object_val_.empty()) oss << "\n" << std::string(indent - 2, ' ');
            oss << "}";
            break;
        }
    }
    
    return oss.str();
}

// Simple parsing (placeholder - would need full implementation)
inline json json::parse(const std::string& s) {
    json result;
    
    size_t start = s.find_first_not_of(" \t\n\r");
    if (start == std::string::npos) return result;
    size_t end = s.find_last_not_of(" \t\n\r");
    std::string trimmed = s.substr(start, end - start + 1);
    
    if (trimmed == "null") {
        return json(nullptr);
    } else if (trimmed == "true") {
        return json(true);
    } else if (trimmed == "false") {
        return json(false);
    } else if (trimmed.front() == '"' && trimmed.back() == '"') {
        return json(trimmed.substr(1, trimmed.size() - 2));
    } else if (trimmed.front() == '[' && trimmed.back() == ']') {
        json arr = json::array();
        return arr;
    } else if (trimmed.front() == '{' && trimmed.back() == '}') {
        json obj = json::object();
        return obj;
    } else {
        try {
            size_t pos;
            int64_t int_val = std::stoll(trimmed, &pos);
            if (pos == trimmed.size()) return json(int_val);
        } catch (...) {}
        
        try {
            size_t pos;
            double float_val = std::stod(trimmed, &pos);
            if (pos == trimmed.size()) return json(float_val);
        } catch (...) {}
    }
    
    return result;
}

} // namespace nlohmann
