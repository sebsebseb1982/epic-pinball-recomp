#pragma once

#include <stdexcept>
#include <string>

namespace epic::core {

// Malformed, truncated, or unsupported user data. API usage errors use
// std::invalid_argument instead, so callers can distinguish the two cases.
class FormatError : public std::runtime_error {
public:
    explicit FormatError(const std::string& message) : std::runtime_error(message) {}
    explicit FormatError(const char* message) : std::runtime_error(message) {}
};

} // namespace epic::core
