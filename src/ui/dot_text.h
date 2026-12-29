#pragma once

#include "core/intro_file.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <initializer_list>
#include <span>
#include <string_view>
#include <vector>

namespace epic::ui {

// How the dots of a line move (jump table cs:54EC). The program has six more kinds, which its
// menu never asks for.
enum class DotEffect : std::uint8_t {
    still = 0,
    scatter = 1,
    up = 4,
    left = 8,
    right = 9,
    down = 11,
};

// The menu's texts: lines made of single dots on every second pixel, which fly away one by one
// (cs:544A..58DA). Up to 32 lines share one clock, and moving lines start when it reaches 0xAA.
class DotText {
public:
    enum class Font { small, large };
    // Colours are given to the dots in turn, column by column.
    struct Colours {
        std::uint8_t first = 0;
        std::uint8_t last = 0;
    };
    struct Window {
        std::uint16_t left = 0;
        std::uint16_t right = 0;
        std::uint16_t top = 0;
        std::uint16_t bottom = 0;
    };

    static constexpr std::uint8_t ground = 0xfe; // The colour left behind by a dot.
    static constexpr std::size_t maximum_lines = 32;

    DotText(const core::IntroFile& fonts, std::span<const std::uint16_t, 50> scatter);

    // Removes every line, writes the first one and restarts the clock (cs:544A).
    void start(Font font, std::string_view text, std::uint16_t position, Colours colours, DotEffect effect);
    // Adds a line. Its effect is the one last set for that line number (cs:5B84, cs:5C48).
    void append(Font font, std::string_view text, std::uint16_t position, Colours colours);
    void start_logo(std::uint8_t colour); // cs:53BA.
    void set_effects(std::initializer_list<DotEffect> effects);
    void set_effects(std::size_t count, DotEffect effect);
    void set_effect(std::size_t line, DotEffect effect) { effects_.at(line) = effect; }
    void set_clock(std::int16_t value) noexcept { clock_ = value; }
    void set_window(const Window& window) noexcept { window_ = window; }
    void clear() noexcept; // cs:3F71.

    // One frame: moves the dots (cs:54AD). play_sound receives the sample of an effect that starts.
    void move(const std::function<void(int)>& play_sound);
    // Erases the dots drawn last time on this page, then draws the current ones.
    void draw(std::span<std::uint8_t> page, std::vector<std::uint16_t>& drawn) const;

    std::size_t line_count() const noexcept { return lines_.size(); }
    std::size_t visible_dots() const noexcept;

private:
    struct Dot {
        std::uint16_t position = 0;
        std::uint8_t colour = 0;
        bool gone = false;
    };

    void write(Font font, std::string_view text, std::uint16_t position, Colours colours);
    bool inside(std::uint16_t position) const noexcept;

    const core::IntroFile& fonts_;
    std::array<std::uint16_t, 50> scatter_{};
    std::vector<Dot> dots_;
    std::vector<std::size_t> lines_; // Dots of each line.
    std::array<DotEffect, maximum_lines> effects_{};
    std::int16_t clock_ = 0;
    Window window_{};
};

} // namespace epic::ui
