#include "platform/framebuffer.h"

#include <algorithm>
#include <fstream>
#include <limits>
#include <stdexcept>
#include <string>

namespace epic::platform {
namespace {

std::size_t checked_pixel_count(const std::uint32_t width, const std::uint32_t height) {
    if (width == 0 || height == 0) {
        throw std::invalid_argument("Frame dimensions must be non-zero");
    }
    const std::uint64_t count = static_cast<std::uint64_t>(width) * height;
    if (count > maximum_frame_pixels || count > std::numeric_limits<std::size_t>::max()) {
        throw std::invalid_argument("Frame exceeds the configured pixel limit");
    }
    return static_cast<std::size_t>(count);
}

void append_u16(std::vector<std::uint8_t>& output, const std::uint16_t value) {
    output.push_back(static_cast<std::uint8_t>(value & 0xffU));
    output.push_back(static_cast<std::uint8_t>((value >> 8U) & 0xffU));
}

void append_u32(std::vector<std::uint8_t>& output, const std::uint32_t value) {
    output.push_back(static_cast<std::uint8_t>(value & 0xffU));
    output.push_back(static_cast<std::uint8_t>((value >> 8U) & 0xffU));
    output.push_back(static_cast<std::uint8_t>((value >> 16U) & 0xffU));
    output.push_back(static_cast<std::uint8_t>((value >> 24U) & 0xffU));
}

} // namespace

void validate_indexed_frame(const IndexedFrame& frame) {
    const auto expected = checked_pixel_count(frame.width, frame.height);
    if (frame.pixels.size() != expected) {
        throw std::invalid_argument("Indexed framebuffer size does not match its dimensions");
    }
}

void validate_abgr_frame(const AbgrFrame& frame) {
    const auto expected = checked_pixel_count(frame.width, frame.height);
    if (frame.pixels.size() != expected) {
        throw std::invalid_argument("ABGR framebuffer size does not match its dimensions");
    }
}

AbgrFrame to_abgr(const IndexedFrame& frame) {
    validate_indexed_frame(frame);
    AbgrFrame result{frame.width, frame.height, {}};
    result.pixels.reserve(frame.pixels.size());
    for (const std::uint8_t index : frame.pixels) {
        const std::size_t color = static_cast<std::size_t>(index) * 3U;
        result.pixels.push_back(pack_abgr8888(frame.palette[color], frame.palette[color + 1U],
                                              frame.palette[color + 2U]));
    }
    return result;
}

IndexedFrame extract_camera(const IndexedFrame& source, const std::uint32_t view_height,
                            const int camera_y) {
    validate_indexed_frame(source);
    if (view_height == 0 || view_height > source.height) {
        throw std::invalid_argument("Camera height must be in 1..source height");
    }
    const std::uint32_t maximum_y = source.height - view_height;
    const std::int64_t requested = camera_y;
    const std::int64_t clamped = std::clamp<std::int64_t>(requested, 0, maximum_y);
    const auto first_row = static_cast<std::uint32_t>(clamped);

    IndexedFrame result{source.width, view_height, {}, source.palette};
    result.pixels.resize(static_cast<std::size_t>(source.width) * view_height);
    for (std::uint32_t row = 0; row < view_height; ++row) {
        const auto source_begin = source.pixels.begin() +
                                  static_cast<std::size_t>(first_row + row) * source.width;
        const auto destination_begin = result.pixels.begin() +
                                       static_cast<std::size_t>(row) * source.width;
        std::copy_n(source_begin, source.width, destination_begin);
    }
    return result;
}

AbgrFrame scale_abgr(const AbgrFrame& source, const unsigned scale) {
    validate_abgr_frame(source);
    if (scale == 0 || scale > maximum_output_scale) {
        throw std::invalid_argument("Scale must be in 1..4");
    }
    const std::uint64_t width = static_cast<std::uint64_t>(source.width) * scale;
    const std::uint64_t height = static_cast<std::uint64_t>(source.height) * scale;
    if (width > std::numeric_limits<std::uint32_t>::max() ||
        height > std::numeric_limits<std::uint32_t>::max()) {
        throw std::invalid_argument("Scaled frame dimensions overflow");
    }
    AbgrFrame result{static_cast<std::uint32_t>(width), static_cast<std::uint32_t>(height), {}};
    result.pixels.resize(checked_pixel_count(result.width, result.height));
    for (std::uint32_t y = 0; y < result.height; ++y) {
        const std::uint32_t source_y = y / scale;
        for (std::uint32_t x = 0; x < result.width; ++x) {
            const std::uint32_t source_x = x / scale;
            result.pixels[static_cast<std::size_t>(y) * result.width + x] =
                source.pixels[static_cast<std::size_t>(source_y) * source.width + source_x];
        }
    }
    return result;
}

std::vector<std::uint8_t> encode_bmp(const AbgrFrame& frame) {
    validate_abgr_frame(frame);
    const std::uint64_t row_bytes = static_cast<std::uint64_t>(frame.width) * 3U;
    const std::uint64_t stride = (row_bytes + 3U) & ~std::uint64_t{3U};
    const std::uint64_t image_size = stride * frame.height;
    const std::uint64_t file_size = 54U + image_size;
    if (image_size > std::numeric_limits<std::uint32_t>::max() ||
        file_size > std::numeric_limits<std::uint32_t>::max() || file_size > maximum_bmp_bytes) {
        throw std::invalid_argument("BMP exceeds the configured 64 MiB output limit");
    }

    std::vector<std::uint8_t> output;
    output.reserve(static_cast<std::size_t>(file_size));
    output.push_back('B');
    output.push_back('M');
    append_u32(output, static_cast<std::uint32_t>(file_size));
    append_u16(output, 0);
    append_u16(output, 0);
    append_u32(output, 54);
    append_u32(output, 40); // BITMAPINFOHEADER
    append_u32(output, frame.width);
    append_u32(output, frame.height); // Positive height: bottom-up rows.
    append_u16(output, 1);
    append_u16(output, 24);
    append_u32(output, 0); // BI_RGB
    append_u32(output, static_cast<std::uint32_t>(image_size));
    append_u32(output, 2835); // 72 DPI, informational only.
    append_u32(output, 2835);
    append_u32(output, 0);
    append_u32(output, 0);

    for (std::uint32_t output_y = 0; output_y < frame.height; ++output_y) {
        const std::uint32_t source_y = frame.height - 1U - output_y;
        for (std::uint32_t x = 0; x < frame.width; ++x) {
            const std::uint32_t pixel =
                frame.pixels[static_cast<std::size_t>(source_y) * frame.width + x];
            output.push_back(static_cast<std::uint8_t>((pixel >> 16U) & 0xffU)); // Blue
            output.push_back(static_cast<std::uint8_t>((pixel >> 8U) & 0xffU));  // Green
            output.push_back(static_cast<std::uint8_t>(pixel & 0xffU));          // Red
        }
        for (std::uint64_t padding = row_bytes; padding < stride; ++padding) {
            output.push_back(0);
        }
    }
    if (output.size() != static_cast<std::size_t>(file_size)) {
        throw std::runtime_error("Internal BMP size mismatch");
    }
    return output;
}

void write_bmp(const std::filesystem::path& path, const AbgrFrame& frame) {
    const auto bytes = encode_bmp(frame);
    std::ofstream output(path, std::ios::binary | std::ios::trunc);
    if (!output) {
        throw std::runtime_error("Cannot open snapshot for writing: " + path.string());
    }
    output.write(reinterpret_cast<const char*>(bytes.data()),
                 static_cast<std::streamsize>(bytes.size()));
    if (!output) {
        throw std::runtime_error("Cannot write snapshot: " + path.string());
    }
}

IndexedFrame make_synthetic_playfield() {
    IndexedFrame result{320, 400, {}, {}};
    for (std::size_t index = 0; index < 256; ++index) {
        result.palette[index * 3U] = static_cast<std::uint8_t>(index);
        result.palette[index * 3U + 1U] = static_cast<std::uint8_t>(255U - index);
        result.palette[index * 3U + 2U] = static_cast<std::uint8_t>((index * 53U) & 0xffU);
    }
    result.pixels.resize(static_cast<std::size_t>(result.width) * result.height);
    for (std::uint32_t y = 0; y < result.height; ++y) {
        for (std::uint32_t x = 0; x < result.width; ++x) {
            std::uint8_t index = static_cast<std::uint8_t>((x * 3U + y * 5U + (x >> 3U) + (y >> 2U)) &
                                                           0xffU);
            if (x < 4 || y < 4 || x >= result.width - 4U || y >= result.height - 4U) {
                index = 255;
            }
            result.pixels[static_cast<std::size_t>(y) * result.width + x] = index;
        }
    }
    return result;
}

std::uint8_t nearest_color(const ColorPalette& palette, const std::uint8_t red,
                           const std::uint8_t green, const std::uint8_t blue) noexcept {
    std::uint8_t best_index = 0;
    int best_distance = std::numeric_limits<int>::max();
    for (std::size_t index = 0; index < 256; ++index) {
        const int red_delta = static_cast<int>(palette[index * 3U]) - red;
        const int green_delta = static_cast<int>(palette[index * 3U + 1U]) - green;
        const int blue_delta = static_cast<int>(palette[index * 3U + 2U]) - blue;
        const int distance = red_delta * red_delta + green_delta * green_delta +
                             blue_delta * blue_delta;
        if (distance < best_distance) {
            best_distance = distance;
            best_index = static_cast<std::uint8_t>(index);
        }
    }
    return best_index;
}

void blit_sprite(IndexedFrame& destination, const engine::Sprite& sprite, const int x, const int y) {
    validate_indexed_frame(destination);
    const std::uint64_t expected = static_cast<std::uint64_t>(sprite.width) * sprite.height;
    if (sprite.width == 0 || sprite.height == 0 || expected > maximum_frame_pixels ||
        sprite.pixels.size() != static_cast<std::size_t>(expected)) {
        throw std::invalid_argument("Sprite pixel buffer size does not match its dimensions: " +
                                    sprite.name);
    }
    for (std::uint32_t row = 0; row < sprite.height; ++row) {
        const std::int64_t target_y = static_cast<std::int64_t>(y) + row;
        if (target_y < 0 || target_y >= destination.height) {
            continue;
        }
        for (std::uint32_t column = 0; column < sprite.width; ++column) {
            const std::int64_t target_x = static_cast<std::int64_t>(x) + column;
            if (target_x < 0 || target_x >= destination.width) {
                continue;
            }
            const std::uint8_t value =
                sprite.pixels[static_cast<std::size_t>(row) * sprite.width + column];
            if (sprite.transparent_index && value == *sprite.transparent_index) {
                continue;
            }
            destination.pixels[static_cast<std::size_t>(target_y) * destination.width +
                               static_cast<std::size_t>(target_x)] = value;
        }
    }
}

} // namespace epic::platform
