#pragma once

#include "core/binary_reader.h"
#include "core/mz_image.h"

#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>

namespace epic::test::synthetic {

inline void set_u16(core::ByteBuffer& data, const std::size_t offset, const std::uint16_t value) {
    core::require_range(data.size(), offset, 2, "Synthetic u16");
    data[offset] = static_cast<std::byte>(value & 0xffU);
    data[offset + 1] = static_cast<std::byte>(value >> 8U);
}

inline void set_u32(core::ByteBuffer& data, const std::size_t offset, const std::uint32_t value) {
    core::require_range(data.size(), offset, 4, "Synthetic u32");
    for (std::size_t index = 0; index < 4; ++index) {
        data[offset + index] = static_cast<std::byte>(value >> (index * 8U));
    }
}

inline void set_bytes(core::ByteBuffer& data, const std::size_t offset,
                      const std::initializer_list<std::uint8_t> bytes) {
    core::require_range(data.size(), offset, bytes.size(), "Synthetic bytes");
    std::size_t position = offset;
    for (const std::uint8_t value : bytes) {
        data[position++] = static_cast<std::byte>(value);
    }
}

inline void set_mz_sizes(core::ByteBuffer& data, const std::size_t declared_size,
                         const std::uint16_t relocations) {
    const std::size_t pages = (declared_size + 511U) / 512U;
    const std::size_t last_page = declared_size % 512U;
    set_u16(data, 0x02, static_cast<std::uint16_t>(last_page));
    set_u16(data, 0x04, static_cast<std::uint16_t>(pages));
    set_u16(data, 0x06, relocations);
}

inline core::ByteBuffer make_mz() {
    core::ByteBuffer data(0x400, std::byte{0});
    set_bytes(data, 0, {0x4d, 0x5a});
    set_mz_sizes(data, data.size(), 1);
    set_u16(data, 0x08, 4); // 0x40-byte header
    set_u16(data, 0x14, 0); // IP
    set_u16(data, 0x16, 1); // CS
    set_u16(data, 0x18, 0x1c);
    set_u16(data, 0x1c, 0); // relocation offset
    set_u16(data, 0x1e, 2); // relocation segment
    set_u16(data, 0x60, 0x1234);
    set_bytes(data, 0x50, {0x1e, 0xb8, 0x00, 0x00, 0x50, 0xb8, 0x02, 0x00, 0x8e, 0xd8});
    return data;
}

inline core::ByteBuffer make_playfield_mz() {
    constexpr std::uint16_t top = 0x20;
    constexpr std::uint16_t bottom = top + core::MzImage::playfield_half_paragraphs;
    constexpr std::uint16_t after = bottom + core::MzImage::playfield_half_paragraphs;
    const std::size_t size = 0x40U + (static_cast<std::size_t>(after) + 1U) * 16U;
    core::ByteBuffer data(size, std::byte{0});
    set_bytes(data, 0, {0x4d, 0x5a});
    set_mz_sizes(data, size, 3);
    set_u16(data, 0x08, 4);
    set_u16(data, 0x14, 0x10);
    set_u16(data, 0x16, 1);
    set_u16(data, 0x18, 0x1c);
    for (std::size_t index = 0; index < 3; ++index) {
        set_u16(data, 0x1c + index * 4U, static_cast<std::uint16_t>(index * 2U));
        set_u16(data, 0x1e + index * 4U, 1);
    }
    set_u16(data, 0x50, top);
    set_u16(data, 0x52, bottom);
    set_u16(data, 0x54, after);
    set_bytes(data, 0x60, {0x1e, 0xb8, 0x00, 0x00, 0x50, 0xb8, 0x01, 0x00, 0x8e, 0xd8});
    const std::size_t playfield = 0x40U + static_cast<std::size_t>(top) * 16U;
    for (std::size_t index = 0; index < core::MzImage::playfield_half_size * 2U; ++index) {
        data[playfield + index] = static_cast<std::byte>(index % 251U);
    }
    return data;
}

inline core::ByteBuffer make_pcx() {
    core::ByteBuffer data(128, std::byte{0});
    set_bytes(data, 0, {0x0a, 0x05, 0x01, 0x08});
    set_u16(data, 4, 0);
    set_u16(data, 6, 0);
    set_u16(data, 8, 2); // width 3
    set_u16(data, 10, 1); // height 2
    data[65] = std::byte{1};
    set_u16(data, 66, 4); // one padding byte per row
    data.resize(136);
    set_bytes(data, 128, {0xc3, 0x01, 0x09, 0xc1, 0xc0, 0x02, 0x03, 0x04});
    data.resize(140);
    set_bytes(data, 136, {0xde, 0xad, 0xbe, 0xef});
    data.push_back(std::byte{0x0c});
    for (std::size_t index = 0; index < 768; ++index) {
        data.push_back(static_cast<std::byte>(index % 256U));
    }
    return data;
}

inline core::ByteBuffer make_sfx() {
    core::ByteBuffer data(256, std::byte{0});
    set_u16(data, 0, 64);
    set_u16(data, 2, 7); // 112-byte table, raw sample 0 at 112
    set_u16(data, 4, 50);
    set_u16(data, 6, 10); // launcher sample 1 at 176, 10 bytes
    // Entry 2 remains (0,0), terminating the launcher's table.
    set_bytes(data, 128, {0x80, 0xff, 0x7f, 0x01});
    set_bytes(data, 176, {0xfe, 0x02, 0x03, 0x04});
    return data;
}

inline core::ByteBuffer make_psm() {
    core::ByteBuffer data(12, std::byte{0});
    set_bytes(data, 0, {'P', 'S', 'M', ' '});
    set_bytes(data, 8, {'F', 'I', 'L', 'E'});
    const auto chunk = [&data](const std::initializer_list<std::uint8_t> id,
                               const std::initializer_list<std::uint8_t> payload) {
        const std::size_t offset = data.size();
        data.resize(offset + 8 + payload.size());
        set_bytes(data, offset, id);
        set_u32(data, offset + 4, static_cast<std::uint32_t>(payload.size()));
        set_bytes(data, offset + 8, payload);
    };
    chunk({'T', 'I', 'T', 'L'}, {'A', 'B', 'C'});
    chunk({'S', 'D', 'F', 'T'}, {'M', 'A', 'I', 'N', 'S', 'O', 'N', 'G'});
    chunk({'S', 'O', 'N', 'G'}, {1, 2});
    set_u32(data, 4, static_cast<std::uint32_t>(data.size() - 12U));
    return data;
}

inline void write_file(const std::filesystem::path& path, const std::span<const std::byte> bytes) {
    std::ofstream output(path, std::ios::binary);
    if (!output) {
        throw std::runtime_error("Cannot create synthetic test file");
    }
    if (!bytes.empty()) {
        output.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    }
    if (!output) {
        throw std::runtime_error("Cannot write synthetic test file");
    }
}

class TempDirectory {
public:
    TempDirectory() {
        static std::atomic<std::uint64_t> counter{0};
        const char* configured = std::getenv("EPIC_TEST_TEMP");
        const std::filesystem::path base = configured != nullptr && *configured != '\0'
                                               ? std::filesystem::path(configured)
                                               : std::filesystem::temp_directory_path();
        // Two tests started together can read the same clock value: the later one tries again.
        bool created = false;
        for (int attempt = 0; attempt < 100 && !created; ++attempt) {
            const auto ticks = std::chrono::high_resolution_clock::now().time_since_epoch().count();
            path_ = base / ("epic-native-tests-" + std::to_string(ticks) + "-" +
                            std::to_string(counter.fetch_add(1)));
            created = std::filesystem::create_directories(path_);
        }
        if (!created) {
            throw std::runtime_error("Cannot create synthetic test directory");
        }
    }

    ~TempDirectory() {
        std::error_code error;
        std::filesystem::remove_all(path_, error);
    }

    TempDirectory(const TempDirectory&) = delete;
    TempDirectory& operator=(const TempDirectory&) = delete;

    const std::filesystem::path& path() const noexcept { return path_; }

private:
    std::filesystem::path path_;
};

} // namespace epic::test::synthetic
