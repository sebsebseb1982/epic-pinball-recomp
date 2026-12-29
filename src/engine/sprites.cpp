// Adapted from GPL-3.0-or-later Epic Pinball HD:
// https://github.com/tmm22/epic-pinball-hd (tools/sprites.py and PinballImport/SpriteExtract.swift).

#include "engine/sprites.h"

#include "core/binary_reader.h"
#include "core/format_error.h"

#include <algorithm>
#include <array>
#include <iomanip>
#include <limits>
#include <map>
#include <set>
#include <sstream>
#include <stdexcept>
#include <utility>

namespace epic::engine {
namespace {

std::uint8_t u8(const std::span<const std::byte> data, const std::size_t offset) {
    return std::to_integer<std::uint8_t>(data[offset]);
}

std::uint16_t u16(const std::span<const std::byte> data, const std::size_t offset) {
    return static_cast<std::uint16_t>(u8(data, offset)) |
           static_cast<std::uint16_t>(static_cast<std::uint16_t>(u8(data, offset + 1)) << 8U);
}

std::string hex_value(const std::size_t value, const int width = 0) {
    std::ostringstream output;
    output << "0x" << std::hex << std::setfill('0') << std::setw(width) << value;
    return output.str();
}

std::string indexed_name(const std::string& prefix, const std::size_t index, const std::string& suffix = {}) {
    return prefix + std::to_string(index) + suffix;
}

} // namespace

bool is_valid_planar(const std::span<const std::byte> data, const std::size_t offset,
                     const PlanarLimits limits) noexcept {
    if (offset > data.size() || data.size() - offset < 8 || limits.x_limit == 0 ||
        limits.y_limit == 0 || limits.maximum_w4 == 0 || limits.maximum_height == 0) {
        return false;
    }
    const std::uint16_t x = u16(data, offset);
    const std::uint16_t y = u16(data, offset + 2);
    const std::uint16_t w4 = u16(data, offset + 4);
    const std::uint16_t height = u16(data, offset + 6);
    if (x >= limits.x_limit || y >= limits.y_limit || w4 == 0 || w4 > limits.maximum_w4 ||
        height == 0 || height > limits.maximum_height) {
        return false;
    }
    const std::size_t row_size = static_cast<std::size_t>(w4) * 4U;
    const std::size_t available = data.size() - offset - 8;
    // Division before multiplication keeps the check overflow-safe even on 32-bit.
    return height <= available / row_size;
}

PlanarImage decode_planar(const std::span<const std::byte> data, const std::size_t offset,
                          const PlanarLimits limits) {
    if (!is_valid_planar(data, offset, limits)) {
        throw core::FormatError("Invalid or truncated planar sprite at file offset " + hex_value(offset));
    }
    PlanarImage result;
    result.x = u16(data, offset);
    result.y = u16(data, offset + 2);
    const std::uint16_t w4 = u16(data, offset + 4);
    result.height = u16(data, offset + 6);
    result.width = static_cast<std::uint32_t>(w4) * 4U;
    result.record_size = 8U + static_cast<std::size_t>(w4) * 4U * result.height;
    result.pixels.resize(static_cast<std::size_t>(result.width) * result.height);

    std::size_t source = offset + 8;
    for (std::uint32_t row = 0; row < result.height; ++row) {
        for (std::uint32_t plane = 0; plane < 4; ++plane) {
            for (std::uint32_t index = 0; index < w4; ++index) {
                result.pixels[static_cast<std::size_t>(row) * result.width + 4U * index + plane] =
                    u8(data, source++);
            }
        }
    }
    return result;
}

ChunkyImage decode_chunky(const std::span<const std::byte> data, const std::size_t offset,
                          const bool positioned, const std::size_t maximum_pixels) {
    if (maximum_pixels == 0) {
        throw std::invalid_argument("Chunky decoded-size limit must be positive");
    }
    const std::size_t header_size = positioned ? 8U : 4U;
    core::require_range(data.size(), offset, header_size, "Chunky sprite header");
    std::size_t width_offset = offset;
    if (positioned) {
        width_offset += 4;
    }
    const std::uint32_t width = u16(data, width_offset);
    const std::uint32_t height = u16(data, width_offset + 2);
    if (width == 0 || height == 0 || width > maximum_pixels / height) {
        throw core::FormatError("Invalid chunky sprite dimensions at file offset " + hex_value(offset));
    }
    const std::size_t pixel_count = static_cast<std::size_t>(width) * height;
    core::require_range(data.size(), offset, header_size, "Chunky sprite header");
    core::require_range(data.size(), offset + header_size, pixel_count, "Chunky sprite pixels");

    ChunkyImage result;
    result.width = width;
    result.height = height;
    result.has_position = positioned;
    result.record_size = header_size + pixel_count;
    if (positioned) {
        result.x = u16(data, offset);
        result.y = u16(data, offset + 2);
    }
    result.pixels.reserve(pixel_count);
    for (std::size_t index = 0; index < pixel_count; ++index) {
        result.pixels.push_back(u8(data, offset + header_size + index));
    }
    return result;
}

Font decode_font(const std::span<const std::byte> data, const std::size_t offset, const FontKind kind,
                 const std::uint32_t glyph_count, const std::uint32_t bytes_per_glyph,
                 const std::uint32_t rows, const std::uint32_t columns,
                 const std::uint32_t first_character, const std::uint32_t first_bit) {
    constexpr std::size_t maximum_pixels = 16U * 1024U * 1024U;
    if (glyph_count == 0 || rows == 0 || columns == 0 || bytes_per_glyph < rows || first_bit > 7 ||
        columns > first_bit + 1U) {
        throw std::invalid_argument("Invalid font geometry");
    }
    const std::uint64_t glyph_pixels = static_cast<std::uint64_t>(rows) * columns;
    if (glyph_pixels > maximum_pixels || glyph_count > maximum_pixels / glyph_pixels) {
        throw core::FormatError("Font exceeds the configured decoded-size limit");
    }
    const std::uint64_t pixel_count = glyph_pixels * glyph_count;
    const std::uint64_t byte_count = static_cast<std::uint64_t>(bytes_per_glyph) * glyph_count;
    if (byte_count > std::numeric_limits<std::size_t>::max()) {
        throw core::FormatError("Font exceeds the configured decoded-size limit");
    }
    core::require_range(data.size(), offset, static_cast<std::size_t>(byte_count), "Font glyphs");

    Font result;
    result.kind = kind;
    result.file_offset = offset;
    result.first_character = first_character;
    result.glyph_count = glyph_count;
    result.width = columns;
    result.height = rows;
    result.bytes_per_glyph = bytes_per_glyph;
    result.pixels.resize(static_cast<std::size_t>(pixel_count));
    for (std::uint32_t glyph = 0; glyph < glyph_count; ++glyph) {
        for (std::uint32_t row = 0; row < rows; ++row) {
            const std::uint8_t bits = u8(data, offset + static_cast<std::size_t>(glyph) * bytes_per_glyph + row);
            for (std::uint32_t column = 0; column < columns; ++column) {
                const auto destination = (static_cast<std::size_t>(glyph) * rows + row) * columns + column;
                result.pixels[destination] = static_cast<std::uint8_t>((bits >> (first_bit - column)) & 1U);
            }
        }
    }
    return result;
}

std::size_t SpriteSet::count_kind(const SpriteKind kind) const noexcept {
    return static_cast<std::size_t>(std::count_if(sprites.begin(), sprites.end(), [kind](const Sprite& sprite) {
        return sprite.kind == kind;
    }));
}

std::size_t SpriteSet::glyph_count() const noexcept {
    std::size_t result = 0;
    for (const auto& font : fonts) {
        result += font.glyph_count;
    }
    return result;
}

std::string_view to_string(const SpriteKind kind) noexcept {
    switch (kind) {
    case SpriteKind::lamp: return "lamp";
    case SpriteKind::flipper: return "flipper";
    case SpriteKind::digit: return "digit";
    case SpriteKind::animation: return "animation";
    case SpriteKind::ball: return "ball";
    case SpriteKind::pause_banner: return "pause";
    case SpriteKind::plunger: return "plunger";
    case SpriteKind::centre: return "centre";
    }
    return "unknown";
}

std::string_view to_string(const FontKind kind) noexcept {
    switch (kind) {
    case FontKind::font8: return "font8";
    case FontKind::font5: return "font5";
    }
    return "unknown";
}

namespace {

class Scanner {
public:
    Scanner(const core::MzImage& executable, const int table)
        : executable_(executable), table_(table), data_(executable.file_bytes()),
          code_begin_(executable.image_off(executable.entry_cs())), code_end_(executable.image_end()),
          data_segment_(executable.data_segment()) {}

    SpriteSet run() {
        const auto lamp = one_code({0xba, -1, -1, 0x8e, 0xda, 0x8b, 0xb7, -1, -1, 0x56, 0x9a},
                                   "lamp/overlay routine");
        object_segment_ = u16(data_, lamp + 1);
        output_.object_segment = object_segment_;
        lamp_table_ = u16(data_, lamp + 7);

        const auto bounded = find_bounded();
        scan_ball();
        scan_pause();
        scan_plunger();
        scan_fonts();
        scan_lamps(lamp);
        scan_bounded(bounded);
        scan_animations();
        scan_centre_sets();
        scan_sign_and_apples();
        validate();
        return std::move(output_);
    }

private:
    struct Bounded {
        std::uint8_t bound = 0;
        std::uint16_t table = 0;
        std::uint16_t segment = 0;
        std::size_t count = 0;
        bool cs_relative = false;
        bool context_ds_dx = false;
    };

    struct ValidTable {
        std::uint16_t segment = 0;
        std::size_t base = 0;
        std::size_t offset = 0;
        std::vector<std::uint16_t> pointers;
    };

    std::vector<std::size_t> find(const std::initializer_list<int> pattern, const std::size_t begin,
                                  const std::size_t end, const std::size_t limit = 1024) const {
        if (pattern.size() == 0 || begin > end || end > data_.size() || limit == 0) {
            throw std::invalid_argument("Invalid signature-search range");
        }
        std::vector<int> bytes(pattern);
        std::vector<std::size_t> results;
        if (bytes.size() > end - begin) {
            return results;
        }
        for (std::size_t at = begin; at <= end - bytes.size(); ++at) {
            bool matches = true;
            for (std::size_t index = 0; index < bytes.size(); ++index) {
                if (bytes[index] >= 0 && u8(data_, at + index) != static_cast<std::uint8_t>(bytes[index])) {
                    matches = false;
                    break;
                }
            }
            if (matches) {
                if (results.size() >= limit) {
                    throw core::FormatError("Signature match limit exceeded");
                }
                results.push_back(at);
            }
        }
        return results;
    }

    std::vector<std::size_t> find_code(const std::initializer_list<int> pattern,
                                       const std::size_t limit = 1024) const {
        return find(pattern, code_begin_, code_end_, limit);
    }

    std::size_t one_code(const std::initializer_list<int> pattern, const std::string_view name) const {
        const auto matches = find_code(pattern, 2);
        if (matches.size() != 1) {
            throw core::FormatError("Expected one " + std::string(name) + " signature, found " +
                                    std::to_string(matches.size()));
        }
        return matches.front();
    }

    std::optional<std::size_t> optional_one_code(const std::initializer_list<int> pattern,
                                                 const std::string_view name) const {
        const auto matches = find_code(pattern, 2);
        if (matches.size() > 1) {
            throw core::FormatError("Ambiguous " + std::string(name) + " signature");
        }
        if (matches.empty()) {
            return std::nullopt;
        }
        return matches.front();
    }

    std::vector<Bounded> find_bounded() const {
        std::vector<Bounded> results;
        for (std::size_t at = code_begin_; at < code_end_ && code_end_ - at >= 8; ++at) {
            if (u8(data_, at) != 0x83 || u8(data_, at + 1) != 0xfb ||
                (u8(data_, at + 3) != 0x72 && u8(data_, at + 3) != 0x76) ||
                u8(data_, at + 4) != 0x03 || u8(data_, at + 5) != 0xbb || u8(data_, at + 7) != 0x00) {
                continue;
            }
            std::size_t position = at + 8;
            if (position < code_end_ && u8(data_, position) == 0x53) {
                ++position;
            }
            if (position > code_end_ || code_end_ - position < 4 || u8(data_, position) != 0xd1 ||
                u8(data_, position + 1) != 0xe3) {
                continue;
            }
            position += 2;
            bool cs_relative = false;
            if (position < code_end_ && u8(data_, position) == 0x2e) {
                cs_relative = true;
                ++position;
            }
            if (position > code_end_ || code_end_ - position < 4 || u8(data_, position) != 0x8b ||
                u8(data_, position + 1) != 0xb7) {
                continue;
            }
            Bounded result;
            result.bound = u8(data_, at + 2);
            result.count = static_cast<std::size_t>(result.bound) + 1U;
            result.cs_relative = cs_relative;
            result.segment = cs_relative ? executable_.entry_cs() : object_segment_;
            result.table = u16(data_, position + 2);
            result.context_ds_dx = at >= 2 && u8(data_, at - 2) == 0x8e && u8(data_, at - 1) == 0xda;
            results.push_back(result);
            if (results.size() >= 1024) {
                throw core::FormatError("Bounded pointer-table signature limit exceeded");
            }
        }
        return results;
    }

    std::optional<ValidTable> valid_table(const std::uint16_t segment, const std::uint16_t table_offset,
                                          const std::size_t count, const bool allow_ds_fallback = true) const {
        if (count == 0 || count > 4096) {
            return std::nullopt;
        }
        const auto attempt = [&](const std::uint16_t candidate) -> std::optional<ValidTable> {
            try {
                ValidTable result;
                result.segment = candidate;
                result.base = executable_.image_off(candidate);
                result.offset = executable_.image_off(candidate, table_offset);
                core::require_range(code_end_, result.offset, count * 2U, "Sprite pointer table");
                result.pointers.reserve(count);
                for (std::size_t index = 0; index < count; ++index) {
                    const std::uint16_t pointer = executable_.read_u16(result.offset + index * 2U);
                    if (result.base > code_end_ || pointer > code_end_ - result.base) {
                        return std::nullopt;
                    }
                    const std::size_t target = result.base + pointer;
                    if (!is_valid_planar(data_.first(code_end_), target)) {
                        return std::nullopt;
                    }
                    result.pointers.push_back(pointer);
                }
                return result;
            } catch (const core::FormatError&) {
                return std::nullopt;
            }
        };

        auto result = attempt(segment);
        // Documented DS-relative alternate used by some bounded tables. The
        // selected segment is preserved in SpriteSequence, never hidden.
        if (!result && allow_ds_fallback && segment != data_segment_) {
            result = attempt(data_segment_);
        }
        return result;
    }

    std::size_t add_planar(const std::string& name, const SpriteKind kind, const std::size_t offset,
                           const PlanarImage& image, const bool dummy = false) {
        Sprite sprite;
        sprite.name = name;
        sprite.kind = kind;
        sprite.format = SpriteFormat::planar;
        sprite.file_offset = offset;
        sprite.record_size = image.record_size;
        sprite.width = image.width;
        sprite.height = image.height;
        sprite.x = image.x;
        sprite.y = image.y;
        sprite.has_position = true;
        sprite.pixels = image.pixels;
        sprite.dummy = dummy;
        output_.sprites.push_back(std::move(sprite));
        return output_.sprites.size() - 1;
    }

    std::size_t add_chunky(const std::string& name, const SpriteKind kind, const SpriteFormat format,
                           const std::size_t offset, const ChunkyImage& image) {
        Sprite sprite;
        sprite.name = name;
        sprite.kind = kind;
        sprite.format = format;
        sprite.file_offset = offset;
        sprite.record_size = image.record_size;
        sprite.width = image.width;
        sprite.height = image.height;
        sprite.x = image.x;
        sprite.y = image.y;
        sprite.has_position = image.has_position;
        sprite.pixels = image.pixels;
        output_.sprites.push_back(std::move(sprite));
        return output_.sprites.size() - 1;
    }

    std::vector<PlanarImage> decode_table(const ValidTable& table) const {
        std::vector<PlanarImage> images;
        images.reserve(table.pointers.size());
        for (const std::uint16_t pointer : table.pointers) {
            images.push_back(decode_planar(data_.first(code_end_), table.base + pointer));
        }
        return images;
    }

    void add_planar_sequence(const SpriteKind kind, const ValidTable& table,
                             const std::vector<PlanarImage>& images,
                             const std::vector<std::string>& names) {
        if (images.size() != names.size() || images.size() != table.pointers.size()) {
            throw std::invalid_argument("Sprite sequence metadata has inconsistent sizes");
        }
        SpriteSequence sequence;
        sequence.kind = kind;
        sequence.segment = table.segment;
        sequence.pointer_table_offset = table.offset;
        std::map<std::size_t, std::size_t> seen;
        for (std::size_t index = 0; index < images.size(); ++index) {
            const std::size_t target = table.base + table.pointers[index];
            if (const auto found = seen.find(target); found != seen.end()) {
                sequence.sprite_indices.push_back(found->second);
                continue;
            }
            const std::size_t sprite = add_planar(names[index], kind, target, images[index]);
            seen.emplace(target, sprite);
            sequence.sprite_indices.push_back(sprite);
        }
        output_.sequences.push_back(std::move(sequence));
    }

    void scan_lamps(const std::size_t code_offset) {
        static_cast<void>(code_offset);
        const std::size_t base = executable_.image_off(object_segment_);
        const std::size_t table = executable_.image_off(object_segment_, lamp_table_);
        output_.lamp_table_offset = table;
        std::vector<std::size_t> targets;
        std::size_t minimum_target = std::numeric_limits<std::size_t>::max();
        bool reached_records = false;
        for (std::size_t index = 0; index < 4096; ++index) {
            const std::size_t entry = table + index * 2U;
            if (entry > code_end_ || code_end_ - entry < 2) {
                break;
            }
            const std::uint16_t pointer = executable_.read_u16(entry);
            if (base > code_end_ || pointer > code_end_ - base) {
                break;
            }
            const std::size_t target = base + pointer;
            if (!is_valid_planar(data_.first(code_end_), target)) {
                break;
            }
            targets.push_back(target);
            minimum_target = std::min(minimum_target, target);
            if (table + (index + 1U) * 2U >= minimum_target) {
                reached_records = true;
                break;
            }
        }
        if (!reached_records) {
            throw core::FormatError("Lamp pointer table does not terminate at its first planar record");
        }
        if (targets.empty() || targets.size() % 2 != 0) {
            throw core::FormatError("Lamp table must contain a non-zero even number of a/b entries");
        }

        std::vector<std::size_t> distinct = targets;
        std::sort(distinct.begin(), distinct.end());
        distinct.erase(std::unique(distinct.begin(), distinct.end()), distinct.end());
        for (std::size_t index = 0; index < targets.size(); ++index) {
            const std::size_t target = targets[index];
            const auto image = decode_planar(data_.first(code_end_), target);
            const auto next = std::upper_bound(distinct.begin(), distinct.end(), target);
            const bool dummy = image.pixels.size() <= 16 ||
                               (next != distinct.end() && target + image.record_size > *next);
            std::ostringstream name;
            name << "lamp" << std::setfill('0') << std::setw(3) << index / 2 << (index % 2 == 0 ? "_a" : "_b");
            add_planar(name.str(), SpriteKind::lamp, target, image, dummy);
        }
    }

    void scan_ball() {
        const auto direct = find_code({0x8d, 0x36, -1, -1, 0x8d, 0x3e, -1, -1,
                                       0xb9, 0xd6, 0x00, 0xf3, 0xa4}, 2);
        const auto variant = find_code({0x83, 0xfb, -1, 0x76, 0x03, 0xbb, 0x00, 0x00,
                                        0xd1, 0xe3, 0x8b, 0xb7, -1, -1, 0x8d, 0x3e, -1, -1,
                                        0xb9, 0xd6, 0x00, 0xf3, 0xa4}, 2);
        if (direct.size() > 1 || variant.size() > 1 || (!direct.empty() && !variant.empty())) {
            throw core::FormatError("Ambiguous ball-template signature");
        }

        std::vector<std::size_t> offsets;
        std::size_t code_offset = 0;
        if (!direct.empty()) {
            code_offset = direct.front();
            offsets.push_back(executable_.image_off(data_segment_, u16(data_, code_offset + 2)));
        } else if (!variant.empty()) {
            code_offset = variant.front();
            const std::size_t count = static_cast<std::size_t>(u8(data_, code_offset + 2)) + 1U;
            const std::size_t table = executable_.image_off(data_segment_, u16(data_, code_offset + 12));
            core::require_range(code_end_, table, count * 2U, "Ball pointer table");
            for (std::size_t index = 0; index < count; ++index) {
                offsets.push_back(executable_.image_off(data_segment_, executable_.read_u16(table + index * 2U)));
            }
        } else {
            throw core::FormatError("Ball-template signature not found");
        }

        for (std::size_t index = 0; index < offsets.size(); ++index) {
            const auto image = decode_chunky(data_.first(code_end_), offsets[index], false);
            if (image.width != 15 || image.height != 14) {
                throw core::FormatError("Ball template is not the expected 15x14 image");
            }
            const std::string name = offsets.size() == 1 ? "ball" : indexed_name("ball_", index);
            const std::size_t sprite = add_chunky(name, SpriteKind::ball, SpriteFormat::ball,
                                                  offsets[index], image);
            output_.sprites[sprite].transparent_index = std::uint8_t{0};
        }

        const std::size_t end = std::min(code_end_, code_offset + 0x80U);
        for (std::size_t at = code_offset; at < end && end - at >= 4; ++at) {
            if (u8(data_, at) == 0xb3 && u8(data_, at + 2) == 0xb7) {
                output_.ball_occlusion.push_back({u8(data_, at + 1), u8(data_, at + 3)});
            }
        }
    }

    void scan_pause() {
        const auto match = optional_one_code({0xba, -1, -1, 0x8e, 0xda, 0x8d, 0x36, -1, -1,
                                              0x8b, 0x0c, 0x8b, 0x44, 0x02, 0x83, 0xc6, 0x04},
                                             "pause banner");
        if (!match) {
            if (table_ <= 8) {
                throw core::FormatError("Pause-banner signature not found for EP1..8");
            }
            return;
        }
        const std::size_t offset = executable_.image_off(u16(data_, *match + 1), u16(data_, *match + 7));
        const auto image = decode_chunky(data_.first(code_end_), offset, true);
        const std::size_t sprite = add_chunky("pause", SpriteKind::pause_banner, SpriteFormat::chunky,
                                              offset, image);
        output_.sprites[sprite].note = "x/y are display-strip coordinates";
    }

    void scan_plunger() {
        const auto match = optional_one_code({0x8d, 0x36, -1, -1, 0xa3, -1, -1, 0xb8, -1, -1,
                                              0x8e, 0xc0, 0xfc, 0x55, 0x8b, 0xec, 0xad, 0x8b,
                                              0xc8, 0xad, 0x8b, 0xf8, 0xd1, 0xe7, 0x26, 0x8b,
                                              0xbd, -1, -1, 0x81, 0xc7, -1, -1},
                                             "plunger");
        if (!match) {
            if (table_ != 8) {
                throw core::FormatError("Plunger signature not found (EP8 is the documented exception)");
            }
            output_.warnings.push_back("No plunger signature; this is expected for EP8");
            return;
        }
        const std::size_t offset = executable_.image_off(u16(data_, *match + 8), u16(data_, *match + 2));
        const auto image = decode_planar(data_.first(code_end_), offset);
        add_planar("plunger", SpriteKind::plunger, offset, image);
        const std::uint16_t page_offset = u16(data_, *match + 31);
        if (page_offset == 0 || page_offset % 80U != 0) {
            throw core::FormatError("Invalid display page offset in plunger signature");
        }
        output_.display_rows = page_offset / 80U;
    }

    void scan_fonts() {
        const auto font5_matches = find_code({0xbb, 0x05, 0x00, 0xf7, 0xe3, 0x8b, 0xd8, 0xb1,
                                              0x01, 0xb2, 0x05, 0x53, 0x57, 0x8a, 0x87, -1, -1});
        std::set<std::size_t> unique_font5;
        for (const std::size_t match : font5_matches) {
            unique_font5.insert(executable_.image_off(object_segment_, u16(data_, match + 15)));
        }
        const std::vector<std::size_t> font5(unique_font5.begin(), unique_font5.end());
        const std::size_t expected_font5_count = table_ <= 8 ? 1U : 2U;
        if (font5.size() != expected_font5_count) {
            throw core::FormatError("Expected " + std::to_string(expected_font5_count) +
                                    " font5 signatures, found " + std::to_string(font5.size()));
        }

        const std::size_t font8_match = one_code({0x8d, 0x36, -1, -1, 0x2c, 0x20, 0x3c, 0x80},
                                                 "font8");
        const std::size_t font8 = executable_.image_off(object_segment_, u16(data_, font8_match + 2));
        const std::uint32_t font8_glyphs = table_ <= 8 ? 71U : 65U;
        const auto next_font5 = std::find_if(font5.begin(), font5.end(), [font8](const std::size_t offset) {
            return offset > font8;
        });
        if (next_font5 != font5.end() && *next_font5 != font8 + font8_glyphs * 8U) {
            throw core::FormatError("font8/font5 adjacency does not match the expected glyph count");
        }
        output_.fonts.push_back(decode_font(data_.first(code_end_), font8, FontKind::font8,
                                            font8_glyphs, 8, 8, 8));

        if (font5.size() == 1) {
            output_.fonts.push_back(decode_font(data_.first(code_end_), font5[0], FontKind::font5,
                                                71, 5, 5, 5));
        } else {
            if (font5[1] <= font5[0] || font5[1] - font5[0] != 64U * 5U) {
                throw core::FormatError("The two font5 banks are not adjacent 64-glyph banks");
            }
            for (std::size_t index = 0; index < font5.size(); ++index) {
                output_.fonts.push_back(decode_font(data_.first(code_end_), font5[index], FontKind::font5,
                                                    64, 5, 5, 5));
            }
        }
    }

    void scan_bounded(const std::vector<Bounded>& bounded) {
        for (const auto& candidate : bounded) {
            const auto table = valid_table(candidate.segment, candidate.table, candidate.count);
            if (!table) {
                continue;
            }
            const auto images = decode_table(*table);
            if (images.empty()) {
                continue;
            }
            const bool digit = candidate.count == 11 && candidate.bound == 10;
            if (digit && std::all_of(images.begin(), images.end(), [](const PlanarImage& image) {
                    return image.pixels.size() <= 16;
                })) {
                output_.warnings.push_back("Big-digit table at " + hex_value(table->offset) +
                                           " contains only 1x1 stubs; no digit sprites decoded");
                continue;
            }

            SpriteKind kind = SpriteKind::animation;
            if (digit) {
                kind = SpriteKind::digit;
            } else if (candidate.context_ds_dx || (candidate.cs_relative && images.front().y > 300)) {
                kind = SpriteKind::flipper;
            }

            std::vector<std::string> names;
            names.reserve(images.size());
            if (kind == SpriteKind::digit) {
                for (std::size_t index = 0; index < images.size(); ++index) {
                    names.push_back(index < 10 ? indexed_name("digit_", index) : "digit_blank");
                }
            } else if (kind == SpriteKind::flipper) {
                // The original picks (angle + 2) / 3, plus 4 for each flipper before (EP9 cs:0487).
                // The four pictures of one flipper can differ in position and width (EP9, EP13).
                constexpr std::size_t frames_per_flipper = 4;
                if (images.size() % frames_per_flipper != 0) {
                    throw core::FormatError("Flipper pointer table is not a multiple of four pictures");
                }
                for (std::size_t index = 0; index < images.size(); ++index) {
                    const auto& rest = images[index / frames_per_flipper * frames_per_flipper + 3U];
                    const char side = static_cast<std::uint32_t>(rest.x) + rest.width / 2U < 160U ? 'L' : 'R';
                    names.push_back("flipper" + std::to_string(index / frames_per_flipper) + side + "_" +
                                    std::to_string(index % frames_per_flipper));
                }
            } else {
                for (std::size_t index = 0; index < images.size(); ++index) {
                    names.push_back("table" + hex_value(candidate.table, 4).substr(2) + "_" +
                                    std::to_string(index));
                }
            }
            add_planar_sequence(kind, *table, images, names);
        }
    }

    void scan_animations() {
        const auto matches = find_code({0x2e, 0x8b, 0x1e, -1, -1, 0xd1, 0xe3,
                                        0x2e, 0x8b, 0xb7, -1, -1});
        std::set<std::uint16_t> seen_tables;
        for (const std::size_t match : matches) {
            const std::uint16_t counter = u16(data_, match + 3);
            const std::uint16_t table_offset = u16(data_, match + 10);
            if (!seen_tables.insert(table_offset).second) {
                continue;
            }
            const std::size_t begin = match - code_begin_ > 64 ? match - 64 : code_begin_;
            std::optional<std::size_t> count;
            for (std::size_t at = begin; at < match && match - at >= 7; ++at) {
                if (u8(data_, at) == 0x2e && u8(data_, at + 1) == 0x83 && u8(data_, at + 2) == 0x3e &&
                    u16(data_, at + 3) == counter && u8(data_, at + 6) == 0x76) {
                    count = static_cast<std::size_t>(u8(data_, at + 5)) + 1U;
                    break;
                }
            }
            if (!count) {
                output_.warnings.push_back("Animation table " + hex_value(table_offset) +
                                           " has no bounded frame counter; skipped explicitly");
                continue;
            }
            const auto table = valid_table(executable_.entry_cs(), table_offset, *count, false);
            if (!table) {
                output_.warnings.push_back("Animation table " + hex_value(table_offset) +
                                           " has invalid planar pointers; skipped explicitly");
                continue;
            }
            const auto images = decode_table(*table);
            std::vector<std::string> names;
            for (std::size_t index = 0; index < images.size(); ++index) {
                names.push_back("anim" + hex_value(table_offset, 4).substr(2) + "_" + std::to_string(index));
            }
            add_planar_sequence(SpriteKind::animation, *table, images, names);
        }
    }

    void scan_centre_sets() {
        const auto match = optional_one_code({0xba, -1, -1, 0x8e, 0xda, 0xb9, -1, 0x00,
                                              0xbb, 0x00, 0x00, 0x8d, 0x3e, -1, -1, 0x3c,
                                              0x01, 0x74, 0x04, 0x8d, 0x3e, -1, -1},
                                             "centre sprite sets");
        if (!match) {
            if (table_ == 8) {
                throw core::FormatError("EP8 centre-set signature not found");
            }
            return;
        }
        const std::uint16_t segment = u16(data_, *match + 1);
        const std::size_t count = u8(data_, *match + 6);
        if (count == 0 || count > 64) {
            throw core::FormatError("Invalid EP8 centre-set count");
        }
        const std::array<std::pair<const char*, std::uint16_t>, 2> sets = {
            std::make_pair("centre_on_", u16(data_, *match + 13)),
            std::make_pair("centre_off_", u16(data_, *match + 21)),
        };
        for (const auto& [prefix, offset] : sets) {
            const auto table = valid_table(segment, offset, count, false);
            if (!table) {
                throw core::FormatError("Invalid centre-set planar pointer table");
            }
            const auto images = decode_table(*table);
            std::vector<std::string> names;
            for (std::size_t index = 0; index < images.size(); ++index) {
                names.push_back(indexed_name(prefix, index));
            }
            add_planar_sequence(SpriteKind::centre, *table, images, names);
        }
    }

    // EP6: the pictures of its wooden sign (cs:41A0), then four apples that share twelve
    // frames (cs:5206) and only differ by their column.
    void scan_sign_and_apples() {
        if (table_ != 6) {
            return;
        }
        const auto sign = optional_one_code({0xba, -1, -1, 0x8e, 0xda, 0x8b, 0xf0, 0x4e, 0xd1, 0xe6, 0x8b, 0xb4,
                                             -1, -1, 0x56, 0x9a},
                                            "EP6 sign pictures");
        const auto apples = optional_one_code({0xba, -1, -1, 0x8e, 0xda, 0x4e, 0xd1, 0xe6, 0x8b, 0x84, -1, -1,
                                               0xff, 0x84, -1, -1, 0x83, 0xbc, -1, -1, -1, 0x75, 0x06, 0xc7,
                                               0x84, -1, -1, 0x00, 0x00, 0x8b, 0xb4, -1, -1, 0xd1, 0xe6, 0x8b,
                                               0xb4, -1, -1},
                                              "EP6 apples");
        if (!sign || !apples) {
            throw core::FormatError("EP6 sign or apple signature not found");
        }
        const auto add = [&](const std::uint16_t segment, const std::uint16_t offset, const std::size_t count,
                             const std::string& prefix, const std::optional<std::uint16_t> column) {
            const auto table = valid_table(segment, offset, count, false);
            if (!table) {
                throw core::FormatError("Invalid EP6 picture table");
            }
            auto images = decode_table(*table);
            std::vector<std::string> names;
            for (std::size_t index = 0; index < images.size(); ++index) {
                if (column) {
                    images[index].x = *column;
                }
                names.push_back(indexed_name(prefix.c_str(), index));
            }
            add_planar_sequence(SpriteKind::animation, *table, images, names);
        };
        const std::uint16_t sign_segment = u16(data_, *sign + 1);
        const std::uint16_t sign_table = u16(data_, *sign + 12);
        // The first picture follows the table.
        const std::uint16_t first = executable_.read_u16(executable_.image_off(sign_segment, sign_table));
        if (first <= sign_table || first - sign_table > 128) {
            throw core::FormatError("Invalid EP6 sign table size");
        }
        add(sign_segment, sign_table, (first - sign_table) / 2U, "sign_", std::nullopt);
        const std::uint16_t apple_segment = u16(data_, *apples + 1);
        const std::uint16_t columns = u16(data_, *apples + 10);
        for (std::uint16_t apple = 0; apple < 4; ++apple) {
            add(apple_segment, u16(data_, *apples + 37), u8(data_, *apples + 20),
                "apple" + std::to_string(apple) + "_",
                executable_.read_u16(executable_.image_off(
                    apple_segment, static_cast<std::uint16_t>(columns + 2U * apple))));
        }
    }

    void validate() const {
        if (output_.count_kind(SpriteKind::lamp) == 0 || output_.count_kind(SpriteKind::ball) == 0) {
            throw core::FormatError("Required lamp or ball sprites were not decoded");
        }
        const auto sequence_count = [this](const SpriteKind kind) {
            return static_cast<std::size_t>(std::count_if(output_.sequences.begin(), output_.sequences.end(),
                                                          [kind](const SpriteSequence& sequence) {
                                                              return sequence.kind == kind;
                                                          }));
        };
        if (sequence_count(SpriteKind::flipper) != 1 || output_.count_kind(SpriteKind::flipper) == 0) {
            throw core::FormatError("Expected exactly one non-empty flipper pointer table");
        }
        if (table_ <= 8 && sequence_count(SpriteKind::digit) != 1) {
            throw core::FormatError("Expected one big-digit pointer table for EP1..8");
        }
        if (sequence_count(SpriteKind::digit) > 1) {
            throw core::FormatError("Ambiguous big-digit pointer tables");
        }
        const std::size_t expected_fonts = table_ <= 8 ? 2U : 3U;
        if (output_.fonts.size() != expected_fonts) {
            throw core::FormatError("Not all required fonts were decoded");
        }
    }

    const core::MzImage& executable_;
    int table_;
    std::span<const std::byte> data_;
    std::size_t code_begin_;
    std::size_t code_end_;
    std::uint16_t data_segment_;
    std::uint16_t object_segment_ = 0;
    std::uint16_t lamp_table_ = 0;
    SpriteSet output_;
};

} // namespace

SpriteSet scan_table_sprites(const core::MzImage& executable, const int table) {
    if (table < 1 || table > 13) {
        throw std::invalid_argument("Table number must be in 1..13");
    }
    return Scanner(executable, table).run();
}

} // namespace epic::engine
