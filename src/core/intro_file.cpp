#include "core/intro_file.h"

#include "core/format_error.h"

#include <utility>

namespace epic::core {
namespace {

constexpr std::size_t font_block_word = 42; // DS:00A8.
constexpr std::size_t font_directory = 0x200;
constexpr std::size_t logo_dots = 0x5d4;
constexpr std::size_t glyph_count = 0x41; // 0x20..0x60.
constexpr std::size_t letter_stride = 0x210;
constexpr std::size_t letter_pixels = 8; // After the two position words and two unused ones.

std::uint16_t u16(const ByteBuffer& data, const std::size_t offset) {
    BinaryReader reader(checked_subspan(data, offset, 2, "INTRO.PIN word"));
    return reader.read_u16_le();
}

} // namespace

IntroFile::IntroFile(ByteBuffer data) : data_(std::move(data)) {
    const std::size_t fonts = entry_offset(font_block_word) + font_directory;
    const auto pointer = [&](const std::size_t word) { return fonts + u16(data_, fonts + 2 * word); };
    // cs:0DD0..0E64 reads twelve of these words.
    const std::size_t logo = pointer(8);
    large_font_ = pointer(9);
    small_font_ = pointer(10);
    const std::size_t letters = pointer(12);
    static_cast<void>(checked_subspan(data_, large_font_, glyph_count * 8, "INTRO.PIN large font"));
    static_cast<void>(checked_subspan(data_, small_font_, glyph_count * 5, "INTRO.PIN small font"));
    logo_.reserve(logo_dots);
    for (std::size_t dot = 0; dot < logo_dots; ++dot) {
        logo_.push_back(u16(data_, logo + 2 * dot));
    }
    // The file keeps a letter as four planes per row, five bytes each (cs:39EA).
    big_letters_.resize(big_letter_count * big_letter_width * big_letter_height);
    for (std::size_t letter = 0; letter < big_letter_count; ++letter) {
        const auto source = checked_subspan(data_, letters + letter * letter_stride + letter_pixels,
                                            big_letter_width * big_letter_height, "INTRO.PIN letter");
        for (std::size_t row = 0; row < big_letter_height; ++row) {
            for (std::size_t x = 0; x < big_letter_width; ++x) {
                big_letters_[(letter * big_letter_height + row) * big_letter_width + x] =
                    std::to_integer<std::uint8_t>(source[row * big_letter_width + (x % 4) * 5 + x / 4]);
            }
        }
    }
}

std::size_t IntroFile::entry_offset(const std::size_t word) const {
    return u16(data_, 4 * word) + 16U * static_cast<std::size_t>(u16(data_, 4 * word + 2));
}

std::vector<std::uint8_t> IntroFile::picture(const std::size_t entry) const {
    BinaryReader reader(data_);
    reader.seek(entry_offset(2 * entry));
    std::vector<std::uint8_t> pixels;
    pixels.reserve(picture_size);
    while (pixels.size() < picture_size) {
        const auto value = reader.read_u8();
        if (value != 0xff) {
            pixels.push_back(value);
            continue;
        }
        const std::size_t count = reader.read_u8(); // One more than the run (cs:3FF4).
        const auto repeated = reader.read_u8();
        if (count < 2) {
            throw FormatError("INTRO.PIN picture has an empty run");
        }
        pixels.insert(pixels.end(), count - 1, repeated);
    }
    if (pixels.size() != picture_size) {
        throw FormatError("INTRO.PIN picture does not end on its last pixel");
    }
    return pixels;
}

std::array<std::uint8_t, 768> IntroFile::palette(const std::size_t entry) const {
    const auto source = checked_subspan(data_, entry_offset(2 * entry + 1), 768, "INTRO.PIN palette");
    std::array<std::uint8_t, 768> result{};
    for (std::size_t index = 0; index < result.size(); ++index) {
        result[index] = std::to_integer<std::uint8_t>(source[index]);
    }
    return result;
}

std::span<const std::byte> IntroFile::glyph(const std::size_t base, const std::size_t size,
                                            const char character) const {
    auto code = static_cast<std::uint8_t>(character);
    if (code > 0x60) {
        code = static_cast<std::uint8_t>(code - 0x20);
    }
    if (code < 0x20 || code > 0x60) {
        code = 0x20; // The original would read past the font.
    }
    return std::span<const std::byte>(data_).subspan(base + (code - 0x20U) * size, size);
}

std::span<const std::byte> IntroFile::large_glyph(const char character) const {
    return glyph(large_font_, 8, character).first(7);
}

std::span<const std::byte> IntroFile::small_glyph(const char character) const {
    return glyph(small_font_, 5, character);
}

std::span<const std::uint8_t> IntroFile::big_letter(const std::size_t index) const {
    constexpr std::size_t size = big_letter_width * big_letter_height;
    if (index >= big_letter_count) {
        throw FormatError("INTRO.PIN has no such letter");
    }
    return std::span<const std::uint8_t>(big_letters_).subspan(index * size, size);
}

} // namespace epic::core
