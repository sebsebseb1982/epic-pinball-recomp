#pragma once

#include <string>
#include <string_view>

namespace epic::core {

enum class ExecutableKind { unknown, table, launcher };

struct VersionInfo {
    ExecutableKind kind = ExecutableKind::unknown;
    int table = 0; // Actual table identified by the hash, not merely the filename.
    std::string actual_sha256;
    std::string expected_sha256;
    bool supported = false;
    bool development_override = false;
};

std::string_view expected_table_sha256(int table) noexcept;
std::string_view expected_launcher_sha256() noexcept;

// Normal mode rejects every unknown hash. The explicitly named development
// override returns supported=false instead; it never silently blesses a file.
VersionInfo identify_executable(std::string_view actual_sha256,
                                bool allow_unknown_development = false);
VersionInfo identify_table_executable(int expected_table, std::string_view actual_sha256,
                                      bool allow_unknown_development = false);
VersionInfo identify_launcher(std::string_view actual_sha256,
                              bool allow_unknown_development = false);

} // namespace epic::core
