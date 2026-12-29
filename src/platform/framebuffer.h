#pragma once

#include "engine/sprites.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <span>
#include <vector>

namespace epic::platform {

using ColorPalette = std::array<std::uint8_t, 768>;

struct IndexedFrame {
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::vector<std::uint8_t> pixels; // Row-major palette indices.
    ColorPalette palette{};           // 256 RGB triplets, eight bits per component.
};

struct AbgrFrame {
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::vector<std::uint32_t> pixels; // Packed 0xAABBGGRR, SDL_PIXELFORMAT_ABGR8888.
};

constexpr std::uint32_t maximum_frame_pixels = 16U * 1024U * 1024U;
constexpr std::uint32_t maximum_bmp_bytes = 64U * 1024U * 1024U;
constexpr unsigned maximum_output_scale = 4;

// SDL_PIXELFORMAT_ABGR8888 is a packed integer format: 0xAABBGGRR.
// On little-endian hosts its in-memory byte order is R, G, B, A.
constexpr std::uint32_t pack_abgr8888(const std::uint8_t red, const std::uint8_t green,
                                      const std::uint8_t blue,
                                      const std::uint8_t alpha = 255) noexcept {
    return (static_cast<std::uint32_t>(alpha) << 24U) |
           (static_cast<std::uint32_t>(blue) << 16U) |
           (static_cast<std::uint32_t>(green) << 8U) |
           static_cast<std::uint32_t>(red);
}

void validate_indexed_frame(const IndexedFrame& frame);
void validate_abgr_frame(const AbgrFrame& frame);
AbgrFrame to_abgr(const IndexedFrame& frame);

// The horizontal geometry is unchanged. camera_y is clamped to the valid
// vertical range, including negative and excessively large input values.
IndexedFrame extract_camera(const IndexedFrame& source, std::uint32_t view_height, int camera_y);
AbgrFrame scale_abgr(const AbgrFrame& source, unsigned scale);

// Bounded, uncompressed 24-bit BMP, bottom-up with four-byte row alignment.
std::vector<std::uint8_t> encode_bmp(const AbgrFrame& frame);
void write_bmp(const std::filesystem::path& path, const AbgrFrame& frame);

IndexedFrame make_synthetic_playfield();
std::uint8_t nearest_color(const ColorPalette& palette, std::uint8_t red,
                           std::uint8_t green, std::uint8_t blue) noexcept;

// Clipped static sprite blit for the viewer's explicitly non-game overlay view.
// A transparent_index, when present, leaves the destination pixel unchanged.
void blit_sprite(IndexedFrame& destination, const engine::Sprite& sprite, int x, int y);

} // namespace epic::platform
