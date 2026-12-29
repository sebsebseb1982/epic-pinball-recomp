// Sprite formats/scans adapted from GPL-3.0-or-later Epic Pinball HD:
// https://github.com/tmm22/epic-pinball-hd (tools/sprites.py and PinballImport/SpriteExtract.swift).
#pragma once

#include "core/mz_image.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace epic::engine {

enum class SpriteKind { lamp, flipper, digit, animation, ball, pause_banner, plunger, centre };
enum class SpriteFormat { planar, chunky, ball };
enum class FontKind { font8, font5 };

std::string_view to_string(SpriteKind kind) noexcept;
std::string_view to_string(FontKind kind) noexcept;

struct PlanarLimits {
    std::uint32_t x_limit = 320;
    std::uint32_t y_limit = 400;
    std::uint32_t maximum_w4 = 30;
    std::uint32_t maximum_height = 100;
};

struct PlanarImage {
    std::uint16_t x = 0;
    std::uint16_t y = 0;
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::vector<std::uint8_t> pixels;
    std::size_t record_size = 0;
};

struct ChunkyImage {
    std::uint16_t x = 0;
    std::uint16_t y = 0;
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    bool has_position = false;
    std::vector<std::uint8_t> pixels;
    std::size_t record_size = 0;
};

struct Sprite {
    std::string name;
    SpriteKind kind = SpriteKind::animation;
    SpriteFormat format = SpriteFormat::planar;
    std::size_t file_offset = 0;
    std::size_t record_size = 0;
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::uint16_t x = 0;
    std::uint16_t y = 0;
    bool has_position = false;
    std::vector<std::uint8_t> pixels;
    std::optional<std::uint8_t> transparent_index;
    bool dummy = false;
    std::string note;
};

struct Font {
    FontKind kind = FontKind::font8;
    std::size_t file_offset = 0;
    std::uint32_t first_character = 0x20;
    std::uint32_t glyph_count = 0;
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::uint32_t bytes_per_glyph = 0;
    std::vector<std::uint8_t> pixels; // Glyph-major, row-major, values 0 or 1.
};

struct SpriteSequence {
    SpriteKind kind = SpriteKind::animation;
    std::uint16_t segment = 0;
    std::size_t pointer_table_offset = 0;
    std::vector<std::size_t> sprite_indices;
};

struct OcclusionRange {
    std::uint8_t low = 0;
    std::uint8_t high = 0;
};

struct SpriteSet {
    std::vector<Sprite> sprites;
    std::vector<Font> fonts;
    std::vector<SpriteSequence> sequences;
    std::vector<OcclusionRange> ball_occlusion;
    std::size_t lamp_table_offset = 0;
    std::uint16_t object_segment = 0;
    std::optional<std::uint32_t> display_rows;
    std::vector<std::string> warnings;

    std::size_t count_kind(SpriteKind kind) const noexcept;
    std::size_t glyph_count() const noexcept;
};

bool is_valid_planar(std::span<const std::byte> data, std::size_t offset,
                     PlanarLimits limits = {}) noexcept;
PlanarImage decode_planar(std::span<const std::byte> data, std::size_t offset,
                          PlanarLimits limits = {});
// positioned=false reads the ball header (w,h); positioned=true reads x,y,w,h.
ChunkyImage decode_chunky(std::span<const std::byte> data, std::size_t offset, bool positioned,
                          std::size_t maximum_pixels = 16U * 1024U * 1024U);
Font decode_font(std::span<const std::byte> data, std::size_t offset, FontKind kind,
                 std::uint32_t glyph_count, std::uint32_t bytes_per_glyph,
                 std::uint32_t rows, std::uint32_t columns,
                 std::uint32_t first_character = 0x20, std::uint32_t first_bit = 7);

// Signature scans adapted from GPL-3.0-or-later Epic Pinball HD
// tools/sprites.py and app/Sources/PinballImport/SpriteExtract.swift:
// https://github.com/tmm22/epic-pinball-hd
// Heuristic unnamed pointer-table scraping is intentionally not used.
SpriteSet scan_table_sprites(const core::MzImage& executable, int table);

} // namespace epic::engine
