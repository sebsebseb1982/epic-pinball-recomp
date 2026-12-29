#pragma once

#include "core/binary_reader.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace epic::core {

struct HelpImage {
    std::uint16_t width = 0;
    std::uint8_t height = 0;
    std::vector<std::uint8_t> pixels;        // Row-major; 0 is transparent.
    std::array<std::uint8_t, 768> palette{}; // Six bits per component, as stored.
};

struct HelpGlyph {
    std::uint8_t width = 0;
    std::span<const std::byte> pixels; // Row-major; 0 is transparent, FE the text colour.
};

// A .TFP file of the original help viewer (ORDER.EXE): pages of drawing operations, colour
// fonts and pictures. Pages, fonts and pictures are numbered from 1, as in the operations.
class HelpFile {
public:
    explicit HelpFile(ByteBuffer data);

    std::size_t page_count() const noexcept { return page_count_; }
    std::span<const std::byte> page(std::size_t number) const;
    std::uint8_t font_height(std::size_t number) const;
    HelpGlyph glyph(std::size_t font, std::uint8_t character) const;
    HelpImage image(std::size_t number) const;
    std::string picture_file(std::size_t number) const; // A PCX file next to this one.

private:
    std::span<const std::byte> font(std::size_t number) const;

    ByteBuffer data_;
    std::size_t page_count_ = 0;
    std::vector<std::span<const std::byte>> fonts_;
};

} // namespace epic::core
