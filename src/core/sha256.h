// Adapted from GPL-3.0-or-later jill-of-the-jungle-recomp:
// https://github.com/sebsebseb1982/jill-of-the-jungle-recomp (src/core/sha256.h).
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <span>
#include <string>
#include <string_view>

namespace epic::core {

class Sha256 {
public:
    Sha256();

    void reset();
    void update(std::span<const std::byte> input);
    std::array<std::byte, 32> finish();

private:
    void compress(const std::byte* block);

    std::array<std::uint32_t, 8> state_{};
    std::array<std::byte, 64> buffer_{};
    std::size_t buffer_size_ = 0;
    std::uint64_t total_size_ = 0;
};

std::string hex_encode(std::span<const std::byte> bytes);
std::string sha256(std::span<const std::byte> bytes);
std::string sha256(std::string_view bytes);
std::string sha256_file(const std::filesystem::path& path);

} // namespace epic::core
