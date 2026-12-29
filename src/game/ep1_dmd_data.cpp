#include "game/ep1_dmd_data.h"

#include "core/format_error.h"
#include "core/mz_image.h"

#include <algorithm>
#include <bit>
#include <initializer_list>
#include <span>

namespace epic::game {
namespace {

std::uint8_t byte_at(const std::span<const std::byte> bytes, const std::size_t offset) {
    return std::to_integer<std::uint8_t>(bytes[offset]);
}

std::uint16_t u16_at(const std::span<const std::byte> bytes, const std::size_t offset) {
    return static_cast<std::uint16_t>(byte_at(bytes, offset) |
                                     (static_cast<std::uint16_t>(byte_at(bytes, offset + 1U)) << 8U));
}

bool expect(const core::MzImage& executable, const std::uint16_t ip,
            const std::initializer_list<std::uint8_t> expected) {
    const auto actual = executable.bytes(executable.entry_cs(), ip, expected.size());
    return std::equal(expected.begin(), expected.end(), actual.begin(),
                      [](const std::uint8_t left, const std::byte right) {
                          return left == std::to_integer<std::uint8_t>(right);
                      });
}

std::uint8_t code_u8(const core::MzImage& executable, const std::uint16_t ip) {
    return byte_at(executable.bytes(executable.entry_cs(), ip, 1), 0);
}

std::uint16_t code_u16(const core::MzImage& executable, const std::uint16_t ip) {
    return u16_at(executable.bytes(executable.entry_cs(), ip, 2), 0);
}

std::optional<std::uint8_t> ds_u8(const std::vector<std::uint8_t>& ds, const std::uint32_t address) {
    if (address >= ds.size()) {
        return std::nullopt;
    }
    return ds[address];
}

std::optional<std::uint16_t> ds_u16(const std::vector<std::uint8_t>& ds, const std::uint32_t address) {
    if (address > ds.size() || ds.size() - address < 2U) {
        return std::nullopt;
    }
    return static_cast<std::uint16_t>(ds[address] |
                                     (static_cast<std::uint16_t>(ds[address + 1U]) << 8U));
}

bool ds_range(const std::vector<std::uint8_t>& ds, const std::uint32_t address,
              const std::size_t count) {
    return address <= ds.size() && count <= ds.size() - address;
}

} // namespace

std::optional<Ep1DmdDataLayout> decode_ep1_dmd_data_layout(
    const core::MzImage& executable, const std::vector<std::uint8_t>& data_segment) {
    try {
        Ep1DmdDataLayout layout;

        // Main dmd_message data locations only; startup/out semantics are not validated.
        if (!expect(executable, 0x1625, {0xc7, 0x06, 0x3b, 0x0b, 0x00, 0x00}) ||
            !expect(executable, 0x162b, {0xa2, 0x3a, 0x0b}) ||
            !expect(executable, 0x162e, {0x8d, 0x36, 0xc2, 0x10}) ||
            !expect(executable, 0x165e, {0x8d, 0x3e, 0x86, 0x45}) ||
            !expect(executable, 0x1664, {0xc7, 0x06, 0x3d, 0x0b, 0x01, 0x00}) ||
            code_u8(executable, 0x1654) != 0xb9) {
            return std::nullopt;
        }
        layout.step = code_u16(executable, 0x1627);
        layout.effect = code_u16(executable, 0x162c);
        layout.list = code_u16(executable, 0x1630);
        layout.delay = code_u16(executable, 0x1660);
        layout.counter = code_u16(executable, 0x1666);
        layout.delay_words = code_u16(executable, 0x1655);

        // AL=1 data addresses and velocity-byte count only. Fade timing/update
        // semantics, sound, list accesses and kill behavior are outside this contract.
        if (!expect(executable, 0x3e63, {0xc6, 0x06, 0x3f, 0x0b}) ||
            !expect(executable, 0x3e95, {0x8b, 0x84, 0x40, 0x0b}) ||
            !expect(executable, 0x3eca, {0x83, 0xfe})) {
            return std::nullopt;
        }
        layout.fade = code_u16(executable, 0x3e65);
        layout.velocity = code_u16(executable, 0x3e97);
        const auto velocity_bytes = code_u8(executable, 0x3ecc);
        if (velocity_bytes == 0U || (velocity_bytes & 1U) != 0U) {
            return std::nullopt;
        }
        layout.velocity_words = static_cast<std::uint16_t>(velocity_bytes / 2U);

        // AL=3 wave/scratch/delay data locations and group geometry only.
        if (!expect(executable, 0x3f60, {0x80, 0x3e, 0x3a, 0x0b, 0x03}) ||
            !expect(executable, 0x3f6d, {0x8b, 0x3e, 0x3b, 0x0b}) ||
            !expect(executable, 0x3f75, {0x83, 0x3e, 0x3b, 0x0b}) ||
            !expect(executable, 0x3f87, {0x8b, 0x85, 0xf6, 0x0b}) ||
            !expect(executable, 0x3f8b, {0x01, 0x06, 0xc0, 0x10}) ||
            !expect(executable, 0x3f92, {0x8b, 0x8d, 0x86, 0x45}) ||
            !expect(executable, 0x3f9a, {0x83, 0xc7, 0x0e}) ||
            !expect(executable, 0x3f9d, {0x83, 0xbd, 0xb4, 0x10, 0x00})) {
            return std::nullopt;
        }
        if (code_u16(executable, 0x3f6f) != layout.step) {
            return std::nullopt;
        }
        layout.wave_words = static_cast<std::uint16_t>(code_u8(executable, 0x3f79) + 1U);
        layout.wave = code_u16(executable, 0x3f89);
        layout.scratch = code_u16(executable, 0x3f8d);
        if (code_u16(executable, 0x3f94) != layout.delay) {
            return std::nullopt;
        }
        layout.delay_group_stride = code_u8(executable, 0x3f9c);
        if (code_u16(executable, 0x3f9f) + layout.delay_group_stride != layout.list) {
            return std::nullopt;
        }

        // Append-routine object/font data and the live sound-rate address.
        // Primary cs:584B/58B8 routines are deliberately not covered here.
        if (code_u8(executable, 0x592b) != 0xb8 ||
            !expect(executable, 0x5930, {0x8b, 0x36, 0x0c, 0x05}) ||
            !expect(executable, 0x5934, {0xc7, 0x06, 0x0c, 0x05, 0x00, 0x00}) ||
            !expect(executable, 0x5956, {0xc1, 0xe0}) ||
            !expect(executable, 0x5961, {0x8a, 0x87, 0x26, 0xbc}) ||
            !expect(executable, 0x59e9, {0x8a, 0x87, 0x5e, 0xbe}) ||
            code_u8(executable, 0x59b1) != 0xb8 ||
            !expect(executable, 0x59b6, {0x8b, 0x36, 0x0c, 0x05}) ||
            code_u8(executable, 0x59dc) != 0xbb || code_u8(executable, 0x0197) != 0xa1) {
            return std::nullopt;
        }
        layout.append_object_segment = code_u16(executable, 0x592c);
        layout.append_object_line_pointer = code_u16(executable, 0x5932);
        const auto font8_shift = code_u8(executable, 0x5958);
        const auto append_font5_stride = code_u16(executable, 0x59dd);
        if (font8_shift >= 8U || append_font5_stride == 0U || append_font5_stride > 0xffU) {
            return std::nullopt;
        }
        layout.append_font8_stride = static_cast<std::uint8_t>(1U << font8_shift);
        layout.append_font8 = code_u16(executable, 0x5963);
        layout.append_font5 = code_u16(executable, 0x59eb);
        if (code_u16(executable, 0x59b2) != layout.append_object_segment ||
            code_u16(executable, 0x59b8) != layout.append_object_line_pointer) {
            return std::nullopt;
        }
        layout.append_font5_stride = static_cast<std::uint8_t>(append_font5_stride);
        layout.sound_rate = code_u16(executable, 0x0198);

        // Supported data layout only. This is not a complete routine proof.
        if (layout.list != 0x10c2 || layout.scratch != 0x10c0 || layout.effect != 0x0b3a ||
            layout.step != 0x0b3b || layout.counter != 0x0b3d || layout.fade != 0x0b3f ||
            layout.velocity != 0x0b40 || layout.wave != 0x0bf6 || layout.delay != 0x4586 ||
            layout.sound_rate != 0x0adc || layout.append_object_segment != 0x2623 ||
            layout.append_object_line_pointer != 0x050c || layout.append_font8 != 0xbc26 ||
            layout.append_font5 != 0xbe5e ||
            layout.velocity_words != Ep1DmdDataLayout::velocity_capacity ||
            layout.wave_words != Ep1DmdDataLayout::wave_capacity || layout.delay_words != 0x0546 ||
            layout.delay_group_stride != 14U || layout.append_font8_stride != 8U ||
            layout.append_font5_stride != 5U) {
            return std::nullopt;
        }

        const auto initial_effect = ds_u8(data_segment, layout.effect);
        const auto initial_step = ds_u16(data_segment, layout.step);
        const auto initial_counter = ds_u16(data_segment, layout.counter);
        const auto initial_fade = ds_u8(data_segment, layout.fade);
        const auto initial_scratch = ds_u16(data_segment, layout.scratch);
        const auto initial_sound_rate = ds_u16(data_segment, layout.sound_rate);
        if (!initial_effect || !initial_step || !initial_counter || !initial_fade ||
            !initial_scratch || !initial_sound_rate ||
            !ds_range(data_segment, layout.delay,
                      static_cast<std::size_t>(layout.delay_words) * 2U)) {
            return std::nullopt;
        }
        layout.initial_effect = *initial_effect;
        layout.initial_step = *initial_step;
        layout.initial_counter = *initial_counter;
        layout.initial_fade = *initial_fade;
        layout.initial_scratch = *initial_scratch;
        layout.initial_sound_rate = *initial_sound_rate;
        for (std::size_t index = 0; index < layout.velocity_values.size(); ++index) {
            const auto value = ds_u16(data_segment,
                                      layout.velocity + static_cast<std::uint32_t>(index * 2U));
            if (!value) {
                return std::nullopt;
            }
            layout.velocity_values[index] = std::bit_cast<std::int16_t>(*value);
        }
        for (std::size_t index = 0; index < layout.wave_values.size(); ++index) {
            const auto value = ds_u16(data_segment,
                                      layout.wave + static_cast<std::uint32_t>(index * 2U));
            if (!value) {
                return std::nullopt;
            }
            layout.wave_values[index] = std::bit_cast<std::int16_t>(*value);
        }

        layout.initial_append_object_line_pointer = executable.read_u16(
            executable.image_off(layout.append_object_segment, layout.append_object_line_pointer));
        static_cast<void>(executable.bytes(layout.append_object_segment, layout.append_font8,
                                           Ep1DmdDataLayout::append_glyph_count * layout.append_font8_stride));
        static_cast<void>(executable.bytes(layout.append_object_segment, layout.append_font5,
                                           Ep1DmdDataLayout::append_glyph_count * layout.append_font5_stride));
        return layout;
    } catch (const core::FormatError&) {
        return std::nullopt;
    }
}

} // namespace epic::game
