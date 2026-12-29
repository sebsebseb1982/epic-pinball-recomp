#pragma once

#include "core/binary_reader.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

namespace epic::core {

// INTRO.PIN: the pictures, palettes and dot fonts of the original menu (PINBALL.EXE).
// A directory of {offset, paragraph} words gives a picture then a palette for each entry;
// entry 21 is the block of fonts, whose own directory starts 0x200 bytes later.
class IntroFile {
public:
    static constexpr std::size_t picture_size = 320U * 200U;
    static constexpr std::size_t menu_entry = 0;
    static constexpr std::size_t big_letters_entry = 13; // Only its palette is used.
    static constexpr std::size_t big_letter_count = 41;
    static constexpr std::size_t big_letter_width = 20;
    static constexpr std::size_t big_letter_height = 26;

    explicit IntroFile(ByteBuffer data);

    // Row-major pixels of a 320x200 picture (cs:3FB6: FF, length + 1, value is a run).
    std::vector<std::uint8_t> picture(std::size_t entry) const;
    // Eight bits per component, as stored.
    std::array<std::uint8_t, 768> palette(std::size_t entry) const;

    // One byte per row, bit 7 on the left. Characters above 0x60 use the capitals.
    std::span<const std::byte> large_glyph(char character) const; // 7 rows of 7 dots.
    std::span<const std::byte> small_glyph(char character) const; // 5 rows of 5 dots.

    // Screen positions (x + 320 y) of the dots of the title's logo.
    const std::vector<std::uint16_t>& logo() const noexcept { return logo_; }
    // The coloured letters of the shareware text, row-major.
    std::span<const std::uint8_t> big_letter(std::size_t index) const;

private:
    std::size_t entry_offset(std::size_t word) const;
    std::span<const std::byte> glyph(std::size_t base, std::size_t size, char character) const;

    ByteBuffer data_;
    std::size_t large_font_ = 0;
    std::size_t small_font_ = 0;
    std::vector<std::uint16_t> logo_;
    std::vector<std::uint8_t> big_letters_;
};

} // namespace epic::core
