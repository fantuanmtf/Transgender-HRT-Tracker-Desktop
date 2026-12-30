#pragma once

#include <cstdint>
#include <limits>
#include <string>
#include <string_view>
#include <utility>

#include "hrt/base/result.h"
#include "hrt/store/json_value.h"

namespace hrt::json_detail {

inline bool is_digit(char c) noexcept { return c >= '0' && c <= '9'; }

inline int hex_value(char c) noexcept {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

inline void append_utf8(std::string& out, std::uint32_t cp) {
    if (cp <= 0x7F) {
        out.push_back(static_cast<char>(cp));
    } else if (cp <= 0x7FF) {
        out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else if (cp <= 0xFFFF) {
        out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else {
        out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    }
}

class Engine {
public:
    explicit Engine(std::string_view text) : text_(text) {}

    Result<JsonValue> run() {
        JsonValue value;
        skip_ws();
        if (!parse_value(value, 0)) return Result<JsonValue>::err(code_, std::move(message_));
        skip_ws();
        if (pos_ != text_.size()) {
            return Result<JsonValue>::err(ErrorCode::invalid_argument,
                                          "trailing characters after JSON value");
        }
        return Result<JsonValue>::ok(std::move(value));
    }

private:
    std::string_view text_;
    std::size_t pos_{};
    ErrorCode code_{ErrorCode::invalid_argument};
    std::string message_;

    bool fail(ErrorCode code, std::string message) {
        code_ = code;
        message_ = std::move(message) + " at byte " + std::to_string(pos_);
        return false;
    }

    void skip_ws() noexcept {
        while (pos_ < text_.size()) {
            const char c = text_[pos_];
            if (c != ' ' && c != '\t' && c != '\n' && c != '\r') break;
            ++pos_;
        }
    }

    bool parse_value(JsonValue& out, std::size_t depth) {
        if (pos_ >= text_.size()) return fail(ErrorCode::invalid_argument, "unexpected end of JSON");
        const char c = text_[pos_];
        if (c == '{') return parse_object(out, depth);
        if (c == '[') return parse_array(out, depth);
        if (c == '"') {
            std::string s;
            if (!parse_string(s)) return false;
            out = JsonValue(std::move(s));
            return true;
        }
        if (c == '-' || is_digit(c)) return parse_number(out);
        if (text_.substr(pos_, 4) == "null") {
            pos_ += 4;
            out = JsonValue(nullptr);
            return true;
        }
        if (text_.substr(pos_, 4) == "true") {
            pos_ += 4;
            out = JsonValue(true);
            return true;
        }
        if (text_.substr(pos_, 5) == "false") {
            pos_ += 5;
            out = JsonValue(false);
            return true;
        }
        return fail(ErrorCode::invalid_argument, "unexpected token in JSON");
    }

    bool parse_number(JsonValue& out) {
        const bool negative = text_[pos_] == '-';
        if (negative) {
            ++pos_;
            if (pos_ >= text_.size()) return fail(ErrorCode::invalid_argument, "incomplete number");
        }
        if (!is_digit(text_[pos_])) return fail(ErrorCode::invalid_argument, "invalid number");
        const std::uint64_t limit = negative ? 9223372036854775808ULL : 9223372036854775807ULL;
        std::uint64_t acc = 0;
        if (text_[pos_] == '0') {
            ++pos_;
            if (pos_ < text_.size() && is_digit(text_[pos_])) {
                return fail(ErrorCode::invalid_argument, "leading zero in number");
            }
        } else {
            while (pos_ < text_.size() && is_digit(text_[pos_])) {
                const std::uint64_t digit = static_cast<std::uint64_t>(text_[pos_] - '0');
                if (acc > (limit - digit) / 10ULL) {
                    return fail(ErrorCode::out_of_range, "integer out of int64 range");
                }
                acc = acc * 10ULL + digit;
                ++pos_;
            }
        }
        if (pos_ < text_.size() &&
            (text_[pos_] == '.' || text_[pos_] == 'e' || text_[pos_] == 'E')) {
            return fail(ErrorCode::invalid_argument, "only integer JSON numbers are supported");
        }
        std::int64_t value = 0;
        if (negative) {
            if (acc == 9223372036854775808ULL) {
                value = std::numeric_limits<std::int64_t>::min();
            } else {
                value = -static_cast<std::int64_t>(acc);
            }
        } else {
            value = static_cast<std::int64_t>(acc);
        }
        out = JsonValue(value);
        return true;
    }

    bool parse_hex4(std::uint32_t& cp) {
        if (pos_ + 4 > text_.size()) return fail(ErrorCode::invalid_argument, "incomplete unicode escape");
        cp = 0;
        for (int i = 0; i < 4; ++i) {
            const int digit = hex_value(text_[pos_++]);
            if (digit < 0) return fail(ErrorCode::invalid_argument, "invalid unicode escape");
            cp = (cp << 4) | static_cast<std::uint32_t>(digit);
        }
        return true;
    }

    bool parse_string(std::string& out) {
        if (pos_ >= text_.size() || text_[pos_] != '"') {
            return fail(ErrorCode::invalid_argument, "expected string");
        }
        ++pos_;
        while (pos_ < text_.size()) {
            const unsigned char c = static_cast<unsigned char>(text_[pos_]);
            if (c == '"') {
                ++pos_;
                return true;
            }
            if (c == '\\') {
                ++pos_;
                if (pos_ >= text_.size()) return fail(ErrorCode::invalid_argument, "incomplete escape");
                const char esc = text_[pos_++];
                switch (esc) {
                    case '"': out.push_back('"'); break;
                    case '\\': out.push_back('\\'); break;
                    case '/': out.push_back('/'); break;
                    case 'b': out.push_back('\b'); break;
                    case 'f': out.push_back('\f'); break;
                    case 'n': out.push_back('\n'); break;
                    case 'r': out.push_back('\r'); break;
                    case 't': out.push_back('\t'); break;
                    case 'u': {
                        std::uint32_t cp = 0;
                        if (!parse_hex4(cp)) return false;
                        if (cp >= 0xD800 && cp <= 0xDBFF) {
                            if (pos_ + 2 > text_.size() || text_[pos_] != '\\' ||
                                text_[pos_ + 1] != 'u') {
                                return fail(ErrorCode::invalid_argument, "unpaired high surrogate");
                            }
                            pos_ += 2;
                            std::uint32_t low = 0;
                            if (!parse_hex4(low)) return false;
                            if (low < 0xDC00 || low > 0xDFFF) {
                                return fail(ErrorCode::invalid_argument, "invalid low surrogate");
                            }
                            cp = 0x10000 + ((cp - 0xD800) << 10) + (low - 0xDC00);
                        } else if (cp >= 0xDC00 && cp <= 0xDFFF) {
                            return fail(ErrorCode::invalid_argument, "unpaired low surrogate");
                        }
                        append_utf8(out, cp);
                        break;
                    }
                    default:
                        return fail(ErrorCode::invalid_argument, "invalid escape");
                }
                continue;
            }
            if (c < 0x20) return fail(ErrorCode::invalid_argument, "raw control character in string");
            out.push_back(static_cast<char>(c));
            ++pos_;
        }
        return fail(ErrorCode::invalid_argument, "unterminated string");
    }

    bool parse_array(JsonValue& out, std::size_t depth) {
        if (depth > kMaxJsonDepth) return fail(ErrorCode::invalid_argument, "JSON nesting too deep");
        ++pos_;
        skip_ws();
        JsonValue::Array array;
        if (pos_ < text_.size() && text_[pos_] == ']') {
            ++pos_;
            out = JsonValue(std::move(array));
            return true;
        }
        while (true) {
            JsonValue element;
            if (!parse_value(element, depth + 1)) return false;
            array.push_back(std::move(element));
            skip_ws();
            if (pos_ >= text_.size()) return fail(ErrorCode::invalid_argument, "unterminated array");
            if (text_[pos_] == ']') {
                ++pos_;
                out = JsonValue(std::move(array));
                return true;
            }
            if (text_[pos_] != ',') return fail(ErrorCode::invalid_argument, "expected comma in array");
            ++pos_;
            skip_ws();
        }
    }

    bool parse_object(JsonValue& out, std::size_t depth) {
        if (depth > kMaxJsonDepth) return fail(ErrorCode::invalid_argument, "JSON nesting too deep");
        ++pos_;
        skip_ws();
        JsonValue::Object object;
        if (pos_ < text_.size() && text_[pos_] == '}') {
            ++pos_;
            out = JsonValue(std::move(object));
            return true;
        }
        while (true) {
            if (pos_ >= text_.size() || text_[pos_] != '"') {
                return fail(ErrorCode::invalid_argument, "expected object key");
            }
            std::string key;
            if (!parse_string(key)) return false;
            for (const auto& entry : object) {
                if (entry.first == key) return fail(ErrorCode::invalid_argument, "duplicate object key");
            }
            skip_ws();
            if (pos_ >= text_.size() || text_[pos_] != ':') {
                return fail(ErrorCode::invalid_argument, "expected colon after object key");
            }
            ++pos_;
            skip_ws();
            JsonValue value;
            if (!parse_value(value, depth + 1)) return false;
            object.emplace_back(std::move(key), std::move(value));
            skip_ws();
            if (pos_ >= text_.size()) return fail(ErrorCode::invalid_argument, "unterminated object");
            if (text_[pos_] == '}') {
                ++pos_;
                out = JsonValue(std::move(object));
                return true;
            }
            if (text_[pos_] != ',') return fail(ErrorCode::invalid_argument, "expected comma in object");
            ++pos_;
            skip_ws();
        }
    }
};

}  // namespace hrt::json_detail

namespace hrt {

inline Result<JsonValue> parse_json(std::string_view text) {
    json_detail::Engine engine(text);
    return engine.run();
}

}  // namespace hrt
