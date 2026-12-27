#pragma once

#include <optional>
#include <string>
#include <utility>

namespace lab {

enum class ErrorCode {
    Ok = 0,
    InvalidArgument,
    NotFound,
    DuplicateId,
    ReferentialError,
    Conflict,
    ParseError,
    IoError,
    InternalError
};

struct Status {
    ErrorCode code = ErrorCode::Ok;
    std::string message;

    bool ok() const noexcept { return code == ErrorCode::Ok; }

    static Status success() { return Status{}; }
    static Status failure(ErrorCode code, std::string message) {
        Status s;
        s.code = code;
        s.message = std::move(message);
        return s;
    }
};

template <typename T>
struct Result {
    ErrorCode code = ErrorCode::Ok;
    std::string message;
    std::optional<T> value;

    bool ok() const noexcept { return code == ErrorCode::Ok; }

    static Result success(T value) {
        Result r;
        r.value.emplace(std::move(value));
        return r;
    }
    static Result failure(ErrorCode code, std::string message) {
        Result r;
        r.code = code;
        r.message = std::move(message);
        return r;
    }
};

namespace dateutil {

bool isValid(const std::string& yyyyMMdd);

std::string today();

}

}
