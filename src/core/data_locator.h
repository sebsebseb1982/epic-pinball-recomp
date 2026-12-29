// Data-location approach adapted from GPL-3.0-or-later jill-of-the-jungle-recomp:
// https://github.com/sebsebseb1982/jill-of-the-jungle-recomp (src/core/data.h).
#pragma once

#include "core/binary_reader.h"

#include <filesystem>
#include <map>
#include <string>
#include <string_view>

namespace epic::core {

std::string ascii_lower(std::string_view text);

// Indexes only regular files directly inside root. Lookup is ASCII
// case-insensitive; requested names must be plain filenames, never paths.
class DataDirectory {
public:
    explicit DataDirectory(const std::filesystem::path& root);

    const std::filesystem::path* find(std::string_view name) const;
    const std::filesystem::path& require(std::string_view name) const;
    ByteBuffer read(std::string_view name, std::uint64_t maximum_size = 16U * 1024U * 1024U) const;

    const std::map<std::string, std::filesystem::path, std::less<>>& entries() const noexcept {
        return entries_;
    }
    const std::filesystem::path& root() const noexcept { return root_; }

private:
    std::filesystem::path root_;
    std::map<std::string, std::filesystem::path, std::less<>> entries_;
};

} // namespace epic::core
