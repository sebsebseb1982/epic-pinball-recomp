#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace epic::core {
class MzImage;
}

namespace epic::game {

// Data-only DMD layout decoded from selected instructions and initial bytes.
// This is NOT a complete instruction-semantics validation and does NOT grant
// strict-DMD capabilities. Main-message and append-routine addresses are not
// assumed to be universal; a separate full semantic validator is required
// before any strict effect or F5 path can use this data.
struct Ep1DmdDataLayout {
    static constexpr std::size_t velocity_capacity = 50;
    static constexpr std::size_t wave_capacity = 35;
    static constexpr std::size_t append_glyph_count = 71;

    // Selected main/effect-routine data addresses; not universal routine proof.
    std::uint16_t list = 0;
    std::uint16_t scratch = 0;
    std::uint16_t effect = 0;
    std::uint16_t step = 0;
    std::uint16_t counter = 0;
    std::uint16_t fade = 0;
    std::uint16_t velocity = 0;
    std::uint16_t wave = 0;
    std::uint16_t delay = 0;
    std::uint16_t sound_rate = 0;

    // Append-routine addresses and geometry only; primary font routines are not covered.
    std::uint16_t append_object_segment = 0;
    std::uint16_t append_object_line_pointer = 0;
    std::uint16_t append_font8 = 0;
    std::uint16_t append_font5 = 0;

    std::uint16_t velocity_words = 0;
    std::uint16_t wave_words = 0;
    std::uint16_t delay_words = 0;
    std::uint16_t delay_group_stride = 0;
    std::uint8_t append_font8_stride = 0;
    std::uint8_t append_font5_stride = 0;

    std::uint8_t initial_effect = 0;
    std::uint16_t initial_step = 0;
    std::uint16_t initial_counter = 0;
    std::uint8_t initial_fade = 0;
    std::uint16_t initial_scratch = 0;
    std::uint16_t initial_sound_rate = 0;
    std::uint16_t initial_append_object_line_pointer = 0;
    std::array<std::int16_t, velocity_capacity> velocity_values{};
    std::array<std::int16_t, wave_capacity> wave_values{};
};

// Returns nullopt on data-signature, immediate, range or supported-data-layout
// mismatch. This says nothing about unchecked instruction semantics.
std::optional<Ep1DmdDataLayout> decode_ep1_dmd_data_layout(
    const core::MzImage& executable, const std::vector<std::uint8_t>& data_segment);

} // namespace epic::game
