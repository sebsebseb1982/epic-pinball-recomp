#pragma once

#include "game/ep1_dmd_data.h"
#include "game/ep1_strict_dmd_capacity.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <vector>

namespace epic::core {
class MzImage;
}

namespace epic::game {

// When the text effects start and what they play. EP3 and EP5 differ from the others.
struct Ep1DmdTiming {
    std::uint16_t scatter_from = 200;     // AL=1.
    std::uint16_t scatter_sound = 0x700d; // Zero when silent, like the next one.
    std::uint16_t fade_from = 200;        // AL=6.
    std::uint16_t slide_sound = 0x000e;   // AL=8, 9 and 11.
};

// Immutable inputs of the production strict-DMD kernel, read from the user's EXE
// (or supplied by synthetic tests). Glyph bytes keep the original row bitmaps.
struct Ep1DmdKernelData {
    static constexpr std::size_t glyph_count = Ep1DmdDataLayout::append_glyph_count;
    static constexpr std::size_t font8_stride = 8;
    static constexpr std::size_t font5_stride = 5;
    static constexpr std::size_t shake_words = 36;
    static constexpr std::size_t sway_words = 178;

    std::array<std::int16_t, Ep1DmdDataLayout::velocity_capacity> velocity{};
    std::array<std::int16_t, Ep1DmdDataLayout::wave_capacity> wave{};
    std::array<std::int16_t, shake_words> shake{}; // AL=2, DS 0x0BA6.
    std::array<std::int16_t, sway_words> sway{};   // AL=5, DS 0x0C5C.
    std::array<std::uint8_t, glyph_count * font8_stride> font8{};
    std::array<std::uint8_t, glyph_count * font5_stride> font5{};
    Ep1DmdTiming timing;
    std::uint16_t initial_scratch = 0;
    std::uint8_t initial_fade = 0;

    // Requires the decoded data layout and additionally checks that the primary
    // routines cs:584B/58B8 use the same object segment, line pointer and glyph
    // tables as the append routines. Selected operands only: this is not the
    // test-only instruction-semantics validator. nullopt on any mismatch.
    static std::optional<Ep1DmdKernelData> decode(const core::MzImage& executable,
                                                  const Ep1DmdDataLayout& layout);
};

enum class Ep1DmdRefusal : std::uint8_t {
    none,
    unavailable, // No kernel data.
    effect,      // AL outside the implemented 0..3/5..11/100 set.
    font,        // AH outside 0/1/3/4 (cs:5925 is a bare retf).
    empty,       // The original font loops are do-while and read past a terminator.
    length,
    width,
    glyph,       // Outside the 71-glyph tables.
    dot,         // A generated word 0/1 would alias a terminator/dead dot.
    capacity,
    inactive,    // Append without a running message.
    list,        // Append behind an early zero produced by movement.
};

struct Ep1DmdTickResult {
    bool plotted = false;
    bool expired = false;
    // Exact AX word passed to cs:014A by this tick, if any (0x700D or 0x000E).
    std::optional<std::uint16_t> sound_ax;
};

// The last plotted frame. Only tick() replaces it: starting or appending text
// changes the raw list, never what is currently shown.
struct Ep1DmdShown {
    std::vector<std::uint16_t> dots;
    std::uint8_t grey = 0; // VGA DAC index 255, 6-bit.
    bool visible = false;

    bool operator==(const Ep1DmdShown&) const = default;
};

// Production EP1 dot-matrix kernel for dmd_message cs:15DE..1677, the primary
// and append font routines cs:584B..5A33 and render_frame effects AL=1
// (cs:3E3F), AL=2 (cs:3EDC), AL=3 (cs:3F60), AL=5 (cs:406B), AL=6 (cs:4117), AL=7 (EP6 cs:3903),
// AL=8 (cs:41C2), AL=9 (cs:4229), AL=10 (EP6 cs:3A3C) and AL=11 (cs:4313), plus AL=0 and AL=100 which no test in
// cs:3E3F..431A matches and which are therefore plotted unchanged forever,
// sharing ONE raw list, delay buffer, scratch, counter, step, fade and DAC grey
// exactly as the original does. Other effects are refused. No sound device, renderer or DS access here.
//
// The object is copyable on purpose: a caller preflights a multi-routine action
// on a copy and commits by assignment, so every refusal is atomic. Each mutating
// call is itself also atomic on refusal.
class Ep1DmdKernel {
public:
    static constexpr std::size_t guard_words = Ep1StrictDmdCapacity::original_guard_word_count;
    // Conservative PORT policy (total words including guards), not an original limit.
    static constexpr std::size_t max_storage_words = Ep1StrictDmdCapacity::port_max_raw_storage_words;
    static constexpr std::size_t delay_words = Ep1StrictDmdCapacity::delay_word_count;
    static constexpr std::uint16_t append_font8_routine = 0x5926;
    static constexpr std::uint16_t append_font5_routine = 0x59ac;

    Ep1DmdKernel() = default;
    explicit Ep1DmdKernel(const Ep1DmdKernelData& data);

    bool available() const noexcept { return data_ != nullptr; }
    static bool supported_effect(std::uint8_t effect) noexcept;

    // dmd_message(BX=text without terminator, AX, DI). Raw state only.
    Ep1DmdRefusal start(std::span<const std::uint8_t> text, std::uint16_t ax, std::uint16_t di);
    // cs:5926 (font8) or cs:59AC (font5).
    Ep1DmdRefusal append(std::span<const std::uint8_t> text, std::uint16_t routine, std::uint16_t di);
    // One render_frame call. A stopped kernel does nothing.
    Ep1DmdTickResult tick();
    // An external writer cleared the live counter: stop and blank.
    void stop() noexcept;
    // cs:04C1 writes the live counter of the message it has just started.
    void set_counter(std::uint16_t value) noexcept;
    // Some tables change the effect of the running message (EP2 DS 0x0A1F).
    void set_effect(std::uint8_t effect) noexcept;
    // cs:0C19..0C46 restores the whole DAC, index 255 included.
    void set_grey(std::uint8_t value) noexcept {
        grey_ = value;
        fading_ = true;
    }

    bool running() const noexcept { return counter_ != 0; }
    std::uint16_t counter() const noexcept { return counter_; }
    std::uint16_t step() const noexcept { return step_; }
    std::uint16_t scratch() const noexcept { return scratch_; }
    std::uint8_t effect() const noexcept { return effect_; }
    std::uint8_t fade() const noexcept { return fade_; }
    // -1 for AL=0, 3, 7 and 100, which have no natural expiry.
    std::int32_t frames_remaining() const noexcept;
    // Complete raw storage including the three guards; empty before any start.
    std::span<const std::uint16_t> raw_words() const noexcept { return list_; }
    const Ep1DmdShown& shown() const noexcept { return shown_; }
    // The grey of the last plotted frame came from the fading, not from a new message.
    bool shown_fading() const noexcept { return shown_fading_; }

private:
    Ep1DmdRefusal rasterize(std::span<const std::uint8_t> text, bool font8, std::uint16_t di,
                            std::vector<std::uint16_t>& dots) const;
    void move_scatter();
    void move_chain(std::span<const std::int16_t> table, std::uint16_t restart);
    void move_wave(std::size_t group);
    void move_fountain();
    void move_left();
    void move_right();
    void move_up();
    void plot();

    std::shared_ptr<const Ep1DmdKernelData> data_;
    std::vector<std::uint16_t> list_;
    std::vector<std::uint16_t> delay_;
    std::uint16_t scratch_ = 0;
    std::uint16_t counter_ = 0;
    std::uint16_t step_ = 0;
    std::uint8_t effect_ = 0;
    std::uint8_t fade_ = 0;
    std::uint16_t fall_ = 0; // AL=10: the weight of the dots.
    std::uint8_t grey_ = 0;
    bool fading_ = false;
    bool shown_fading_ = false;
    Ep1DmdShown shown_;
};

} // namespace epic::game
