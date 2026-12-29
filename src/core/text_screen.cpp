#include "core/text_screen.h"

#include "core/format_error.h"

#include <array>
#include <cstdint>

namespace epic::core {
namespace {

constexpr std::size_t columns = 80;
constexpr std::size_t rows = 25;

// The PC's own characters: 01..1F, then 7F..FF.
constexpr std::array<char16_t, 32> low_characters{
    u' ', 0x263a, 0x263b, 0x2665, 0x2666, 0x2663, 0x2660, 0x2022, 0x25d8, 0x25cb, 0x25d9, 0x2642, 0x2640, 0x266a,
    0x266b, 0x263c, 0x25ba, 0x25c4, 0x2195, 0x203c, 0x00b6, 0x00a7, 0x25ac, 0x21a8, 0x2191, 0x2193, 0x2192, 0x2190,
    0x221f, 0x2194, 0x25b2, 0x25bc};
constexpr std::array<char16_t, 129> high_characters{
    0x2302, 0x00c7, 0x00fc, 0x00e9, 0x00e2, 0x00e4, 0x00e0, 0x00e5, 0x00e7, 0x00ea, 0x00eb, 0x00e8, 0x00ef, 0x00ee,
    0x00ec, 0x00c4, 0x00c5, 0x00c9, 0x00e6, 0x00c6, 0x00f4, 0x00f6, 0x00f2, 0x00fb, 0x00f9, 0x00ff, 0x00d6, 0x00dc,
    0x00a2, 0x00a3, 0x00a5, 0x20a7, 0x0192, 0x00e1, 0x00ed, 0x00f3, 0x00fa, 0x00f1, 0x00d1, 0x00aa, 0x00ba, 0x00bf,
    0x2310, 0x00ac, 0x00bd, 0x00bc, 0x00a1, 0x00ab, 0x00bb, 0x2591, 0x2592, 0x2593, 0x2502, 0x2524, 0x2561, 0x2562,
    0x2556, 0x2555, 0x2563, 0x2551, 0x2557, 0x255d, 0x255c, 0x255b, 0x2510, 0x2514, 0x2534, 0x252c, 0x251c, 0x2500,
    0x253c, 0x255e, 0x255f, 0x255a, 0x2554, 0x2569, 0x2566, 0x2560, 0x2550, 0x256c, 0x2567, 0x2568, 0x2564, 0x2565,
    0x2559, 0x2558, 0x2552, 0x2553, 0x256b, 0x256a, 0x2518, 0x250c, 0x2588, 0x2584, 0x258c, 0x2590, 0x2580, 0x03b1,
    0x00df, 0x0393, 0x03c0, 0x03a3, 0x03c3, 0x00b5, 0x03c4, 0x03a6, 0x0398, 0x03a9, 0x03b4, 0x221e, 0x03c6, 0x03b5,
    0x2229, 0x2261, 0x00b1, 0x2265, 0x2264, 0x2320, 0x2321, 0x00f7, 0x2248, 0x00b0, 0x2219, 0x00b7, 0x221a, 0x207f,
    0x00b2, 0x25a0, 0x00a0};

void append(std::string& text, const char16_t character) {
    const auto unit = static_cast<unsigned>(character);
    if (unit < 0x80) {
        text += static_cast<char>(unit);
    } else if (unit < 0x800) {
        text += static_cast<char>(0xc0U | unit >> 6U);
        text += static_cast<char>(0x80U | (unit & 0x3fU));
    } else {
        text += static_cast<char>(0xe0U | unit >> 12U);
        text += static_cast<char>(0x80U | (unit >> 6U & 0x3fU));
        text += static_cast<char>(0x80U | (unit & 0x3fU));
    }
}

std::string colours(const std::uint8_t attribute) {
    constexpr std::array<char, 8> ansi{'0', '4', '2', '6', '1', '5', '3', '7'}; // Blue and red change places.
    std::string code = "\x1b[0;";
    code += (attribute & 0x08U) != 0 ? "9" : "3";
    code += ansi[attribute & 0x07U];
    code += ";4";
    code += ansi[attribute >> 4U & 0x07U];
    if ((attribute & 0x80U) != 0) {
        code += ";5";
    }
    return code + "m";
}

} // namespace

std::string text_screen(const std::span<const std::byte> file) {
    if (file.size() != 2 * columns * rows) {
        throw FormatError("END.PIN must have 4000 bytes");
    }
    std::string result;
    for (std::size_t row = 0; row < rows; ++row) {
        int last = -1;
        for (std::size_t column = 0; column < columns; ++column) {
            const std::size_t at = 2 * (row * columns + column);
            const auto character = std::to_integer<std::uint8_t>(file[at]);
            const auto attribute = std::to_integer<std::uint8_t>(file[at + 1]);
            if (attribute != last) {
                result += colours(attribute);
                last = attribute;
            }
            append(result, character < 0x20   ? low_characters[character]
                           : character < 0x7f ? static_cast<char16_t>(character)
                                              : high_characters[character - 0x7fU]);
        }
        result += "\x1b[0m\n";
    }
    return result;
}

} // namespace epic::core
