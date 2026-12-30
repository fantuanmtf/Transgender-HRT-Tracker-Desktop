#pragma once

#include <cstdint>
#include <string>
#include <type_traits>
#include <utility>
#include <variant>

#include "hrt/base/result.h"
#include "hrt/store/json_value.h"

namespace hrt::json_detail {

inline void append_escaped_string(std::string& out, const std::string& text) {
    static constexpr char kHex[] = "0123456789abcdef";
    out.push_back('"');
    for (const unsigned char c : text) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c < 0x20) {
                    out += "\\u00";
                    out.push_back(kHex[(c >> 4) & 0x0F]);
                    out.push_back(kHex[c & 0x0F]);
                } else {
                    out.push_back(static_cast<char>(c));
                }
                break;
        }
    }
    out.push_back('"');
}

inline Status append_json_value(const JsonValue& value, std::string& out, std::size_t depth);

inline Status append_json_value(const JsonValue& value, std::string& out, std::size_t depth) {
    if (depth > kMaxJsonDepth) {
        return Status::err(ErrorCode::invalid_argument, "JSON nesting too deep to write");
    }
    return std::visit(
        [&](const auto& item) -> Status {
            using T = std::decay_t<decltype(item)>;
            if constexpr (std::is_same_v<T, std::nullptr_t>) {
                out += "null";
            } else if constexpr (std::is_same_v<T, bool>) {
                out += item ? "true" : "false";
            } else if constexpr (std::is_same_v<T, std::int64_t>) {
                out += std::to_string(item);
            } else if constexpr (std::is_same_v<T, std::string>) {
                append_escaped_string(out, item);
            } else if constexpr (std::is_same_v<T, JsonValue::Array>) {
                out.push_back('[');
                for (std::size_t i = 0; i < item.size(); ++i) {
                    if (i != 0) out.push_back(',');
                    const Status status = append_json_value(item[i], out, depth + 1);
                    if (!status.ok()) return status;
                }
                out.push_back(']');
            } else {
                out.push_back('{');
                for (std::size_t i = 0; i < item.size(); ++i) {
                    for (std::size_t j = 0; j < i; ++j) {
                        if (item[j].first == item[i].first) {
                            return Status::err(ErrorCode::invalid_argument,
                                               "duplicate object key in JSON output");
                        }
                    }
                    if (i != 0) out.push_back(',');
                    append_escaped_string(out, item[i].first);
                    out.push_back(':');
                    const Status status = append_json_value(item[i].second, out, depth + 1);
                    if (!status.ok()) return status;
                }
                out.push_back('}');
            }
            return Status::ok(std::monostate{});
        },
        value.data);
}

}  // namespace hrt::json_detail

namespace hrt {

inline Result<std::string> write_json(const JsonValue& value) {
    std::string out;
    const Status status = json_detail::append_json_value(value, out, 0);
    if (!status.ok()) return Result<std::string>::err(status.error().code, status.error().message);
    return Result<std::string>::ok(std::move(out));
}

}  // namespace hrt
