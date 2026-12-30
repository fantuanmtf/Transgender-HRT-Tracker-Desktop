#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace hrt {

inline constexpr std::size_t kMaxJsonDepth = 32;

struct JsonValue {
    using Array = std::vector<JsonValue>;
    using Object = std::vector<std::pair<std::string, JsonValue>>;
    using Data = std::variant<std::nullptr_t, bool, std::int64_t, std::string, Array, Object>;

    Data data;

    JsonValue() : data(nullptr) {}
    JsonValue(std::nullptr_t) : data(nullptr) {}
    JsonValue(bool value) : data(value) {}
    JsonValue(std::int64_t value) : data(value) {}
    JsonValue(std::string value) : data(std::move(value)) {}
    JsonValue(Array value) : data(std::move(value)) {}
    JsonValue(Object value) : data(std::move(value)) {}

    bool operator==(const JsonValue&) const = default;
};

}  // namespace hrt
