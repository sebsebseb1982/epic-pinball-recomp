// The dot panel of the later tables (EP9 to EP13): 320x30 at the bottom of the screen, one
// colour per dot, three fonts and the effects 1 to 12 (EP11 cs:15D4, cs:38E6 and the font
// routines cs:4B40..4E4C). It only moves dots; PanelRules decides what to write.
#pragma once

#include "game/ep1_dmd_kernel.h"

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace epic::game {

struct PanelDmdData {
    Ep1DmdKernelData common; // Movement tables and the two larger fonts.
    std::array<std::int16_t, 8> stairs{};          // AL=4.
    std::array<std::uint8_t, Ep1DmdKernelData::glyph_count * Ep1DmdKernelData::font5_stride> font4{};
};

enum class PanelFont : std::uint8_t { large, medium, small };

class PanelDmd {
public:
    static constexpr std::uint16_t last_dot = 0x2580;

    // The original's words, which the rules also read and write.
    struct State {
        std::uint8_t effect = 0;
        std::uint16_t step = 0;
        std::uint16_t counter = 0;
        std::uint8_t fade = 0;
    };
    struct Tick {
        std::optional<std::uint16_t> sound_ax;
        bool expired = false; // The last drawn picture stays until something replaces it.
    };
    enum class Refusal : std::uint8_t { none, too_wide, glyph, capacity };

    PanelDmd() = default;
    explicit PanelDmd(const PanelDmdData& data);

    // too_wide: the original drops the text and keeps what runs.
    Refusal start(std::span<const std::uint8_t> text, std::uint16_t ax, std::uint16_t di, std::uint8_t color,
                  State& state);
    Refusal append(std::span<const std::uint8_t> text, PanelFont font, std::uint16_t di, std::uint8_t color);
    // One frame of the running effect. marquee: how many frames the lights of AL=7 last.
    Tick move(State& state, std::uint16_t marquee);
    // The dots as they are now, in drawing order; the first word counts even when it is zero.
    void plot(std::vector<std::uint16_t>& dots, std::vector<std::uint8_t>& colors) const;

    // DAC index 255: a red level, or nothing while it is a colour of the table's palette.
    std::optional<std::uint8_t> red() const noexcept { return red_; }
    void release_red() noexcept { red_.reset(); }

private:
    static constexpr std::size_t dots = 1200; // Then as many colours, in the same words.

    Refusal check(std::span<const std::uint8_t> text) const noexcept;
    Refusal rasterize(std::span<const std::uint8_t> text, PanelFont font, unsigned columns, unsigned advance,
                      std::uint16_t di, std::uint8_t color);
    bool fade(State& state) noexcept; // True when it is over.
    void scatter();
    void chain(std::span<const std::int16_t> table, std::uint16_t restart, State& state, bool stairs);
    void wave(State& state);
    void fountain();
    void slide(int step);
    void marquee(std::uint16_t frames);
    void shimmer();

    PanelDmdData data_;
    std::array<std::uint16_t, 2U * dots + 8U> words_{};
    std::array<std::uint16_t, dots + 8U> delay_{};
    std::size_t end_ = 0; // Where the next text goes.
    std::uint16_t fall_ = 0;
    std::uint16_t marquee_clock_ = 0;
    std::uint16_t marquee_offset_ = 0;
    std::int16_t shimmer_ = -8;
    std::optional<std::uint8_t> red_;
};

} // namespace epic::game
