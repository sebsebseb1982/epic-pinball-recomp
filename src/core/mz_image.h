// MZ/table layout adapted from GPL-3.0-or-later Epic Pinball HD:
// https://github.com/tmm22/epic-pinball-hd (tools/epexe.py and PinballImport/MZImage.swift).
#pragma once

#include "core/binary_reader.h"

#include <cstddef>
#include <cstdint>
#include <map>
#include <span>
#include <vector>

namespace epic::core {

struct MzRelocation {
    std::uint16_t segment = 0;
    std::uint16_t offset = 0;
    std::size_t target_file_offset = 0;
    std::uint16_t initial_value = 0;
};

struct PlayfieldSegments {
    std::uint16_t top = 0;
    std::uint16_t bottom = 0;
    std::uint16_t after = 0;
};

struct PlayfieldImage {
    static constexpr std::uint32_t width = 320;
    static constexpr std::uint32_t height = 400;
    std::vector<std::uint8_t> pixels;
    PlayfieldSegments segments;
    std::size_t file_offset = 0;
};

// Strict, read-only parser for the original real-mode MZ load image.
// Adapted from GPL-3.0-or-later epic-pinball-upstream-hd tools/epexe.py:
// https://github.com/tmm22/epic-pinball-hd
// (reference copy supplied with this task; no original game code is included).
class MzImage {
public:
    static constexpr std::size_t playfield_half_size = 320U * 200U;
    static constexpr std::uint32_t playfield_half_paragraphs = playfield_half_size / 16U; // 0xFA0

    explicit MzImage(ByteBuffer data);

    const ByteBuffer& storage() const noexcept { return data_; }
    std::span<const std::byte> file_bytes() const noexcept { return data_; }
    std::span<const std::byte> load_image() const noexcept;

    std::size_t header_size() const noexcept { return header_size_; }
    std::size_t image_end() const noexcept { return image_end_; }
    std::uint16_t entry_cs() const noexcept { return entry_cs_; }
    std::uint16_t entry_ip() const noexcept { return entry_ip_; }
    std::uint16_t initial_ss() const noexcept { return initial_ss_; }
    std::uint16_t initial_sp() const noexcept { return initial_sp_; }
    const std::vector<MzRelocation>& relocations() const noexcept { return relocations_; }
    const std::map<std::uint16_t, std::size_t>& segment_reference_counts() const noexcept {
        return segment_references_;
    }

    // Absolute file offset of a load-image seg:off address. The one-past-end
    // address is representable, but any actual read still requires bytes().
    std::size_t image_off(std::uint16_t segment, std::uint16_t offset = 0) const;
    std::span<const std::byte> bytes(std::uint16_t segment, std::uint16_t offset,
                                     std::size_t count) const;
    std::uint16_t read_u16(std::size_t file_offset) const;

    PlayfieldSegments find_playfield_segments() const;
    PlayfieldImage extract_playfield() const;
    std::uint16_t data_segment() const;

private:
    ByteBuffer data_;
    std::size_t header_size_ = 0;
    std::size_t image_end_ = 0;
    std::uint16_t entry_cs_ = 0;
    std::uint16_t entry_ip_ = 0;
    std::uint16_t initial_ss_ = 0;
    std::uint16_t initial_sp_ = 0;
    std::vector<MzRelocation> relocations_;
    std::map<std::uint16_t, std::size_t> segment_references_;
};

} // namespace epic::core
