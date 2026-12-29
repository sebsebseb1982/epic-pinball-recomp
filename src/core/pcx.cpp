// Adapted from GPL-3.0-or-later Epic Pinball HD:
// https://github.com/tmm22/epic-pinball-hd (tools/pcx.py).

#include "core/pcx.h"

#include "core/binary_reader.h"
#include "core/format_error.h"

#include <algorithm>
#include <limits>
#include <string>

namespace epic::core {
namespace {

std::uint8_t u8(const std::span<const std::byte> data, const std::size_t offset) {
    return std::to_integer<std::uint8_t>(checked_subspan(data, offset, 1, "PCX byte")[0]);
}

std::uint16_t u16(const std::span<const std::byte> data, const std::size_t offset) {
    BinaryReader reader(data);
    reader.seek(offset);
    return reader.read_u16_le();
}

} // namespace

PcxImage decode_pcx(const std::span<const std::byte> data, const std::size_t maximum_decoded_bytes) {
    if (maximum_decoded_bytes == 0) {
        throw std::invalid_argument("PCX decoded-size limit must be positive");
    }
    require_range(data.size(), 0, 128, "PCX header");
    if (u8(data, 0) != 0x0a) {
        throw FormatError("Not a PCX file (manufacturer is not 0x0A)");
    }
    if (u8(data, 1) != 5) {
        throw FormatError("Unsupported PCX version " + std::to_string(u8(data, 1)) + "; expected version 5");
    }
    if (u8(data, 2) != 1 || u8(data, 3) != 8) {
        throw FormatError("Unsupported PCX encoding/bpp; expected RLE, 8 bits per pixel");
    }
    if (u8(data, 65) != 1) {
        throw FormatError("Unsupported PCX plane count " + std::to_string(u8(data, 65)) + "; expected one");
    }

    const std::uint16_t xmin = u16(data, 4);
    const std::uint16_t ymin = u16(data, 6);
    const std::uint16_t xmax = u16(data, 8);
    const std::uint16_t ymax = u16(data, 10);
    if (xmax < xmin || ymax < ymin) {
        throw FormatError("Invalid PCX coordinate rectangle");
    }
    const std::uint32_t width = static_cast<std::uint32_t>(xmax) - xmin + 1U;
    const std::uint32_t height = static_cast<std::uint32_t>(ymax) - ymin + 1U;
    const std::uint16_t bytes_per_line = u16(data, 66);
    if (bytes_per_line < width || bytes_per_line == 0) {
        throw FormatError("PCX bytes-per-line is smaller than the image width");
    }
    if (height > maximum_decoded_bytes / bytes_per_line ||
        height > maximum_decoded_bytes / width) {
        throw FormatError("PCX decoded dimensions exceed the configured size limit");
    }
    const std::size_t decoded_stride_size = static_cast<std::size_t>(bytes_per_line) * height;
    const std::size_t pixel_count = static_cast<std::size_t>(width) * height;

    std::vector<std::uint8_t> decoded(decoded_stride_size);
    std::size_t input_position = 128;
    std::size_t output_position = 0;
    while (output_position < decoded.size()) {
        require_range(data.size(), input_position, 1, "PCX RLE stream");
        const std::uint8_t first = u8(data, input_position++);
        std::size_t count = 1;
        std::uint8_t value = first;
        if (first >= 0xc0) {
            count = first & 0x3fU;
            if (count == 0) {
                throw FormatError("PCX RLE contains a zero-length run");
            }
            require_range(data.size(), input_position, 1, "PCX RLE run value");
            value = u8(data, input_position++);
        }
        if (count > decoded.size() - output_position) {
            throw FormatError("PCX RLE run exceeds the declared image dimensions");
        }
        std::fill_n(decoded.begin() + static_cast<std::ptrdiff_t>(output_position), count, value);
        output_position += count;
    }

    PcxImage result;
    result.width = width;
    result.height = height;
    result.rle_end = input_position;
    result.pixels.resize(pixel_count);
    for (std::size_t row = 0; row < height; ++row) {
        const auto begin = decoded.begin() + static_cast<std::ptrdiff_t>(row * bytes_per_line);
        std::copy_n(begin, width, result.pixels.begin() + static_cast<std::ptrdiff_t>(row * width));
    }

    // EPn.DAT may carry additional data between the RLE stream and the normal
    // trailing v5 palette, so locate the marker relative to EOF as the original
    // extractor does, then prove that it does not overlap the RLE stream.
    if (data.size() >= 769 && u8(data, data.size() - 769) == 0x0c) {
        const std::size_t marker = data.size() - 769;
        if (marker < input_position) {
            throw FormatError("PCX palette marker overlaps the RLE stream");
        }
        result.has_palette = true;
        result.palette_offset = marker;
        for (std::size_t index = 0; index < result.palette.size(); ++index) {
            result.palette[index] = u8(data, marker + 1 + index);
        }
    }
    return result;
}

} // namespace epic::core
