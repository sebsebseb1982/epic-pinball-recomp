#include "core/help_file.h"

#include "core/format_error.h"

#include <utility>

namespace epic::core {
namespace {

// File offsets. The viewer reads the header from the second byte of the file.
constexpr std::size_t page_count_at = 0x005;
constexpr std::size_t pages_at = 0x006;
constexpr std::size_t images_at = 0x197;
constexpr std::size_t font_count_at = 0x25f;
constexpr std::size_t fonts_at = 0x260;
constexpr std::size_t picture_names_at = 0x26d; // Entries of 17 bytes: a length, then the name.
constexpr std::size_t header_size = 0x318;

} // namespace

HelpFile::HelpFile(ByteBuffer data) : data_(std::move(data)) {
    const auto header = checked_subspan(data_, 0, header_size, "TFP header");
    if (header[1] != std::byte{'T'}) { // The viewer checks nothing more.
        throw FormatError("This is not a TFP help file");
    }
    page_count_ = std::to_integer<std::size_t>(header[page_count_at]);
    BinaryReader reader(data_);
    reader.seek(fonts_at);
    reader.seek(reader.read_u32_le());
    for (auto left = std::to_integer<std::size_t>(header[font_count_at]); left != 0; --left) {
        const std::size_t size = reader.read_u16_le();
        if (size < 2) {
            throw FormatError("TFP font is too short");
        }
        fonts_.push_back(reader.read_bytes(size - 2));
    }
}

std::span<const std::byte> HelpFile::page(const std::size_t number) const {
    if (number == 0 || number > page_count_) {
        throw FormatError("TFP file has no such page");
    }
    BinaryReader reader(data_);
    reader.seek(pages_at + 4 * (number - 1));
    reader.seek(reader.read_u32_le());
    const std::size_t size = reader.read_u16_le();
    return reader.read_bytes(size);
}

std::span<const std::byte> HelpFile::font(const std::size_t number) const {
    if (number == 0 || number > fonts_.size()) {
        throw FormatError("TFP file has no such font");
    }
    return fonts_[number - 1];
}

std::uint8_t HelpFile::font_height(const std::size_t number) const {
    return BinaryReader(font(number)).read_u8();
}

HelpGlyph HelpFile::glyph(const std::size_t number, const std::uint8_t character) const {
    BinaryReader reader(font(number));
    const std::size_t height = reader.read_u8();
    reader.seek(2 + 2 * static_cast<std::size_t>(static_cast<std::uint8_t>(character - 0x20)));
    reader.seek(reader.read_u16_le());
    HelpGlyph result;
    result.width = reader.read_u8();
    reader.skip(1);
    result.pixels = reader.read_bytes(result.width * height);
    return result;
}

HelpImage HelpFile::image(const std::size_t number) const {
    if (number == 0) {
        throw FormatError("TFP file has no such picture");
    }
    BinaryReader reader(data_);
    reader.seek(images_at + 4 * (number - 1));
    reader.seek(reader.read_u32_le());
    HelpImage result;
    result.width = reader.read_u16_le();
    result.height = reader.read_u8();
    for (const auto pixel : reader.read_bytes(static_cast<std::size_t>(result.width) * result.height)) {
        result.pixels.push_back(std::to_integer<std::uint8_t>(pixel));
    }
    for (auto& component : result.palette) {
        component = reader.read_u8() & 0x3fU;
    }
    return result;
}

std::string HelpFile::picture_file(const std::size_t number) const {
    if (number == 0) {
        throw FormatError("TFP file has no such picture file");
    }
    std::string name;
    for (const auto byte : checked_subspan(data_, picture_names_at + 17 * (number - 1) + 1, 16, "TFP picture name")) {
        if (byte == std::byte{0}) {
            break;
        }
        name.push_back(std::to_integer<char>(byte));
    }
    return name;
}

} // namespace epic::core
