// Adapted from GPL-3.0-or-later jill-of-the-jungle-recomp:
// https://github.com/sebsebseb1982/jill-of-the-jungle-recomp (src/core/binary_reader.h).
#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <span>
#include <string_view>
#include <vector>

namespace epic::core {

using ByteBuffer = std::vector<std::byte>;

void require_range(std::size_t total_size, std::size_t offset, std::size_t count,
                   std::string_view description);
std::span<const std::byte> checked_subspan(std::span<const std::byte> data, std::size_t offset,
                                           std::size_t count, std::string_view description);

class BinaryReader {
public:
    explicit BinaryReader(std::span<const std::byte> data) noexcept;

    std::size_t position() const noexcept { return position_; }
    std::size_t remaining() const noexcept { return data_.size() - position_; }
    bool empty() const noexcept { return remaining() == 0; }

    std::uint8_t read_u8();
    std::uint16_t read_u16_le();
    std::uint32_t read_u32_le();
    std::uint64_t read_u64_le();
    std::span<const std::byte> read_bytes(std::size_t count);
    BinaryReader read_reader(std::size_t count);
    void skip(std::size_t count);
    void seek(std::size_t position);

private:
    std::span<const std::byte> take(std::size_t count);

    std::span<const std::byte> data_;
    std::size_t position_ = 0;
};

// The file is read completely in memory, with a hard size limit and checks for
// files that change while being read. No original executable is ever run.
ByteBuffer read_file_bytes(const std::filesystem::path& path,
                           std::uint64_t maximum_size = 16U * 1024U * 1024U);

} // namespace epic::core
