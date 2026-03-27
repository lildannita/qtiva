#pragma once

#include <cassert>
#include <optional>
#include <utility>
#include <variant>

#include "cpp/CoreError.hpp"

namespace qtiva::core {
/// Result<Value, Error> — flapigen maps Rust's Result<T, E> to std::variant<T, E>
template <typename Value, typename Error = CoreError> using Result = std::variant<Value, Error>;
/// VoidResult<Error> — for Rust's Result<(), E>, flapigen maps to std::optional<E>
template <typename Error = CoreError> using VoidResult = std::optional<Error>;

template <typename Value, typename Error> inline bool hasError(const std::variant<Value, Error> &r)
{
    return std::get_if<Error>(&r) != nullptr;
}

template <typename Error> inline bool hasError(const std::optional<Error> &r)
{
    return r.has_value();
}

template <typename Value, typename Error> inline bool hasValue(const std::variant<Value, Error> &r)
{
    return !hasError(r);
}

template <typename Error> inline bool hasValue(const std::optional<Error> &r)
{
    return !hasError(r);
}

template <typename Value, typename Error> Value takeValue(std::variant<Value, Error> &&r)
{
    assert(hasValue(r));
    return std::get<Value>(std::move(r));
}

template <typename Value, typename Error> Error takeError(std::variant<Value, Error> &&r)
{
    assert(hasError(r));
    return std::get<Error>(std::move(r));
}

template <typename Error> Error takeError(std::optional<Error> &&r)
{
    assert(hasError(r));
    return std::move(*r);
}

template <typename Value, typename Error> const Value &value(const std::variant<Value, Error> &r)
{
    assert(hasValue(r));
    return std::get<Value>(r);
}

template <typename Value, typename Error> const Error &error(const std::variant<Value, Error> &r)
{
    assert(hasError(r));
    return std::get<Error>(r);
}
} // namespace qtiva::core
