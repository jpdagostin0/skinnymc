// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <expected>
#include <string>
#include <utility>

namespace core {

/// A value or a user-facing error message (a full sentence).
template <typename T>
using Result = std::expected<T, std::string>;
using Status = Result<void>;

inline std::unexpected<std::string> fail(std::string message)
{
    return std::unexpected(std::move(message));
}

}  // namespace core

/// Returns the error of a Result-typed expression from the current function, which must return a Result too.
#define SKINNY_TRY(expr)                                         \
    do {                                                         \
        if (auto skinnyTryResult_ = (expr); !skinnyTryResult_) { \
            return core::fail(std::move(skinnyTryResult_).error()); \
        }                                                        \
    } while (false)
