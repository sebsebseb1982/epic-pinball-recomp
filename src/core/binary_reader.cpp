// Bounded little-endian reader adapted from the GPL-3.0-or-later
// jill-of-the-jungle-recomp project:
// https://github.com/sebsebseb1982/jill-of-the-jungle-recomp
// src/core/binary_reader.cpp (reference revision supplied with this task).

#include "core/binary_reader.h"

#include "core/format_error.h"

#include <fstream>
#include <limits>
#include <stdexcept>
#include <string>

namespace epic::core {

void require_range(const std::size_t total_size, const std::size_t offset, const std::size_t count,
                   const std::string_view description) {
    if (offset > total_size || count > total_size - offset) {
        throw FormatError(std::string(description) + ": range [" + std::to_string(offset) + ", " +
                          std::to_string(offset) + "+" + std::to_string(count) +
                          ") exceeds size " + std::to_string(total_size));
    }
}

std::span<const std::byte> checked_subspan(const std::span<const std::byte> data,
                                           const std::size_t offset, const std::size_t count,
                                           const std::string_view description) {
    require_range(data.size(), offset, count, description);
    return data.subspan(offset, count);
}

BinaryReader::BinaryReader(const std::span<const std::byte> data) noexcept : data_(data) {}

std::span<const std::byte> BinaryReader::take(const std::size_t count) {
    const auto result = checked_subspan(data_, position_, count, "Binary read");
    position_ += count;
    return result;
}

std::uint8_t BinaryReader::read_u8() {
    return std::to_integer<std::uint8_t>(take(1)[0]);
}

std::uint16_t BinaryReader::read_u16_le() {
    const auto bytes = take(2);
    return static_cast<std::uint16_t>(std::to_integer<std::uint8_t>(bytes[0])) |
           static_cast<std::uint16_t>(static_cast<std::uint16_t>(std::to_integer<std::uint8_t>(bytes[1])) << 8U);
}

std::uint32_t BinaryReader::read_u32_le() {
    const auto bytes = take(4);
    std::uint32_t value = 0;
    for (std::size_t index = 0; index < bytes.size(); ++index) {
        value |= static_cast<std::uint32_t>(std::to_integer<std::uint8_t>(bytes[index])) << (index * 8U);
    }
    return value;
}

std::uint64_t BinaryReader::read_u64_le() {
    const auto bytes = take(8);
    std::uint64_t value = 0;
    for (std::size_t index = 0; index < bytes.size(); ++index) {
        value |= static_cast<std::uint64_t>(std::to_integer<std::uint8_t>(bytes[index])) << (index * 8U);
    }
    return value;
}

std::span<const std::byte> BinaryReader::read_bytes(const std::size_t count) {
    return take(count);
}

BinaryReader BinaryReader::read_reader(const std::size_t count) {
    return BinaryReader(take(count));
}

void BinaryReader::skip(const std::size_t count) {
    static_cast<void>(take(count));
}

void BinaryReader::seek(const std::size_t position) {
    if (position > data_.size()) {
        throw FormatError("Binary seek past end: " + std::to_string(position) + " > " +
                          std::to_string(data_.size()));
    }
    position_ = position;
}

ByteBuffer read_file_bytes(const std::filesystem::path& path, const std::uint64_t maximum_size) {
    if (maximum_size == 0 || maximum_size > std::numeric_limits<std::size_t>::max() ||
        maximum_size > static_cast<std::uint64_t>(std::numeric_limits<std::streamsize>::max())) {
        throw std::invalid_argument("Invalid maximum binary file size");
    }

    std::error_code error;
    if (!std::filesystem::is_regular_file(path, error) || error) {
        throw FormatError("Not a regular file: " + path.string());
    }
    const auto size = std::filesystem::file_size(path, error);
    if (error) {
        throw FormatError("Cannot determine file size: " + path.string() + ": " + error.message());
    }
    if (size > maximum_size) {
        throw FormatError("File exceeds configured size limit (" + std::to_string(maximum_size) +
                          " bytes): " + path.string());
    }

    std::ifstream input(path, std::ios::binary);
    if (!input) {
        throw FormatError("Cannot open file: " + path.string());
    }
    ByteBuffer data(static_cast<std::size_t>(size));
    if (!data.empty()) {
        input.read(reinterpret_cast<char*>(data.data()), static_cast<std::streamsize>(data.size()));
        if (input.gcount() != static_cast<std::streamsize>(data.size())) {
            throw FormatError("File changed or could not be read completely: " + path.string());
        }
    }
    char extra = 0;
    if (input.read(&extra, 1)) {
        throw FormatError("File grew while being read: " + path.string());
    }
    if (!input.eof()) {
        throw FormatError("Error while reading file: " + path.string());
    }
    return data;
}

} // namespace epic::core
