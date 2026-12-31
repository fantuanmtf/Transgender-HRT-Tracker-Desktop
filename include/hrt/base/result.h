#pragma once

#include <optional>
#include <string>
#include <utility>
#include <variant>

namespace hrt {

enum class ErrorCode {
    invalid_argument,
    out_of_range,
    not_found,
    io_error,
    corrupt_data,
    unsupported,
    internal,
};

struct Error {
    ErrorCode code;
    std::string message;
};

template <class T>
class Result {
public:
    bool ok() const noexcept { return std::holds_alternative<T>(storage_); }
    T& value() { return std::get<T>(storage_); }
    const T& value() const { return std::get<T>(storage_); }
    const Error& error() const { return std::get<Error>(storage_); }

    static Result ok(T value) { return Result(std::move(value)); }
    static Result err(ErrorCode code, std::string message) {
        return Result(Error{code, std::move(message)});
    }

private:
    explicit Result(T value) : storage_(std::move(value)) {}
    explicit Result(Error error) : storage_(std::move(error)) {}
    std::variant<T, Error> storage_;
};

template <>
class Result<void> {
public:
    bool ok() const noexcept { return !error_.has_value(); }
    const Error& error() const { return *error_; }

    static Result success() { return Result(); }
    static Result err(ErrorCode code, std::string message) {
        return Result(Error{code, std::move(message)});
    }

private:
    Result() = default;
    explicit Result(Error error) : error_(std::move(error)) {}
    std::optional<Error> error_;
};

using Status = Result<std::monostate>;

}  // namespace hrt
