// Case-insensitive data-location approach adapted from the GPL-3.0-or-later
// jill-of-the-jungle-recomp project:
// https://github.com/sebsebseb1982/jill-of-the-jungle-recomp
// src/core/data.cpp (reference revision supplied with this task).

#include "core/data_locator.h"

#include "core/format_error.h"

#include <cctype>
#include <system_error>

namespace epic::core {
namespace {

std::string validate_filename(const std::string_view name) {
    if (name.empty()) {
        throw std::invalid_argument("Data filename is empty");
    }
    if (name == "." || name == "..") {
        throw std::invalid_argument("Data filename must not be a relative path: " + std::string(name));
    }
    for (const unsigned char value : name) {
        if (value == 0 || value == '/' || value == '\\' || value == ':' || value < 0x20 || value == 0x7f) {
            throw std::invalid_argument("Unsafe data filename (expected one plain filename): " +
                                        std::string(name));
        }
    }
    return ascii_lower(name);
}

} // namespace

std::string ascii_lower(const std::string_view text) {
    std::string result;
    result.reserve(text.size());
    for (const unsigned char value : text) {
        result.push_back(value >= 'A' && value <= 'Z' ? static_cast<char>(value + ('a' - 'A'))
                                                     : static_cast<char>(value));
    }
    return result;
}

DataDirectory::DataDirectory(const std::filesystem::path& root) {
    std::error_code error;
    const auto absolute = std::filesystem::absolute(root, error);
    if (error) {
        throw FormatError("Cannot resolve data directory: " + root.string() + ": " + error.message());
    }
    root_ = absolute.lexically_normal();
    if (!std::filesystem::is_directory(root_, error) || error) {
        throw FormatError("Data root is not a directory: " + root_.string());
    }

    std::filesystem::directory_iterator iterator(root_, error);
    if (error) {
        throw FormatError("Cannot list data directory: " + root_.string() + ": " + error.message());
    }
    const std::filesystem::directory_iterator end;
    for (; iterator != end; iterator.increment(error)) {
        if (error) {
            throw FormatError("Cannot list data directory: " + root_.string() + ": " + error.message());
        }
        const auto& entry = *iterator;
        const bool is_symlink = entry.is_symlink(error);
        if (error) {
            throw FormatError("Cannot inspect data entry: " + entry.path().string() + ": " +
                              error.message());
        }
        if (is_symlink) {
            throw FormatError("Symbolic links are not accepted in the data directory: " +
                              entry.path().string());
        }
        const bool is_regular = entry.is_regular_file(error);
        if (error) {
            throw FormatError("Cannot inspect data entry: " + entry.path().string() + ": " +
                              error.message());
        }
        if (!is_regular) {
            continue;
        }
        const std::string key = validate_filename(entry.path().filename().string());
        const auto [_, inserted] = entries_.emplace(key, entry.path());
        if (!inserted) {
            throw FormatError("Ambiguous case-insensitive data filename: " + entry.path().filename().string());
        }
    }
}

const std::filesystem::path* DataDirectory::find(const std::string_view name) const {
    const auto iterator = entries_.find(validate_filename(name));
    return iterator == entries_.end() ? nullptr : &iterator->second;
}

const std::filesystem::path& DataDirectory::require(const std::string_view name) const {
    if (const auto* path = find(name)) {
        return *path;
    }
    throw FormatError("Required data file not found in " + root_.string() + ": " + std::string(name));
}

ByteBuffer DataDirectory::read(const std::string_view name, const std::uint64_t maximum_size) const {
    return read_file_bytes(require(name), maximum_size);
}

} // namespace epic::core
