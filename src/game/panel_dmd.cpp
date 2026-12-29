#include "game/panel_dmd.h"

#include <algorithm>
#include <bit>
#include <utility>

namespace epic::game {
namespace {

constexpr std::uint16_t width = 320;
constexpr std::uint16_t two_rows = 0x280;
constexpr std::uint16_t dead = 1;
constexpr std::uint16_t over = 0xffff;

std::uint16_t moved(const std::uint16_t dot, const std::uint16_t by) noexcept {
    return static_cast<std::uint16_t>(std::uint32_t{dot} + by);
}

unsigned glyph_of(const std::uint8_t character) noexcept {
    return static_cast<std::uint8_t>((character > 0x60U ? character - 0x20U : character) - 0x20U);
}

} // namespace

PanelDmd::PanelDmd(const PanelDmdData& data) : data_(data) {}

PanelDmd::Refusal PanelDmd::check(const std::span<const std::uint8_t> text) const noexcept {
    const bool known = !text.empty() && std::all_of(text.begin(), text.end(), [](const std::uint8_t character) {
        return glyph_of(character) < Ep1DmdKernelData::glyph_count;
    });
    return known ? Refusal::none : Refusal::glyph;
}

PanelDmd::Refusal PanelDmd::rasterize(const std::span<const std::uint8_t> text, const PanelFont font,
                                      const unsigned columns, const unsigned advance, std::uint16_t di,
                                      const std::uint8_t color) {
    const unsigned rows = font == PanelFont::large ? 7U : 5U;
    const std::size_t stride = font == PanelFont::large ? Ep1DmdKernelData::font8_stride : Ep1DmdKernelData::font5_stride;
    const auto* glyphs = font == PanelFont::large    ? data_.common.font8.data()
                         : font == PanelFont::medium ? data_.common.font5.data()
                                                     : data_.font4.data();
    for (const auto character : text) {
        const auto* glyph = glyphs + glyph_of(character) * stride;
        for (unsigned column = 0; column < columns; ++column) {
            for (unsigned row = 0; row < rows; ++row) {
                if ((glyph[row] >> (7U - column) & 1U) == 0) {
                    continue;
                }
                if (end_ + 3U >= dots) {
                    return Refusal::capacity;
                }
                words_[end_] = moved(di, static_cast<std::uint16_t>(2U * column + two_rows * row));
                words_[dots + end_] = color;
                ++end_;
            }
        }
        di = moved(di, static_cast<std::uint16_t>(advance));
    }
    std::fill_n(words_.begin() + static_cast<std::ptrdiff_t>(end_), 3, std::uint16_t{0});
    return Refusal::none;
}

// AH 0 to 2 centres the text; 3 and more give the same fonts from di on, any other one being
// the large one.
PanelDmd::Refusal PanelDmd::start(const std::span<const std::uint8_t> text, const std::uint16_t ax, std::uint16_t di,
                                  const std::uint8_t color, State& state) {
    if (const auto refusal = check(text); refusal != Refusal::none) {
        return refusal;
    }
    shimmer_ = -8;
    auto kind = static_cast<std::uint8_t>(ax >> 8U);
    const bool centred = kind <= 2;
    kind = static_cast<std::uint8_t>(centred ? kind : kind - 3U);
    const auto font = kind == 0 ? PanelFont::medium : kind == 2 ? PanelFont::small : PanelFont::large;
    const unsigned advance = font == PanelFont::medium ? 11U : font == PanelFont::small ? 8U : 16U;
    if (centred) {
        if (text.size() > 30U || text.size() * advance > width) {
            return Refusal::too_wide;
        }
        di = moved(di, static_cast<std::uint16_t>((width - text.size() * advance) / 2U + 1U));
    }
    end_ = 0;
    const auto refusal =
        rasterize(text, font, font == PanelFont::large ? 7U : font == PanelFont::medium ? 5U : 4U, advance, di, color);
    if (refusal != Refusal::none) {
        return refusal;
    }
    delay_.fill(0);
    std::fill_n(words_.begin() + static_cast<std::ptrdiff_t>(dots), dots, std::uint16_t{color});
    state.effect = static_cast<std::uint8_t>(ax & 0xffU);
    state.step = 0;
    state.counter = 1;
    red_ = std::uint8_t{0x3f};
    return Refusal::none;
}

PanelDmd::Refusal PanelDmd::append(const std::span<const std::uint8_t> text, const PanelFont font,
                                   const std::uint16_t di, const std::uint8_t color) {
    if (end_ == 0) {
        return Refusal::none; // cs:4CA3: there is no message to follow.
    }
    if (const auto refusal = check(text); refusal != Refusal::none) {
        return refusal;
    }
    return rasterize(text, font, font == PanelFont::large ? 7U : font == PanelFont::medium ? 5U : 3U,
                     font == PanelFont::large ? 16U : font == PanelFont::medium ? 11U : 7U, di, color);
}

bool PanelDmd::fade(State& state) noexcept {
    red_ = state.fade;
    state.fade = static_cast<std::uint8_t>(state.fade - 1U);
    return *red_ <= 1U;
}

// cs:393C..3990.
void PanelDmd::scatter() {
    std::size_t speed = 0;
    std::size_t index = 0;
    do {
        auto& dot = words_[index];
        if (dot != dead) {
            dot = moved(dot, std::bit_cast<std::uint16_t>(data_.common.velocity[speed]));
            const unsigned x = dot % width;
            const unsigned y = dot / width;
            if (x < 7U || x > 313U || y == 0 || y > 30U) {
                dot = dead;
            }
        }
        ++index;
        speed = (speed + 1U) % data_.common.velocity.size();
    } while (index < dots && words_[index] != 0);
}

// cs:39B3, cs:3AC8 and cs:3B6C: each dot takes the displacement the one before had a frame
// earlier, dead ones too. AL=4 kills far below the panel, the others in the first columns.
void PanelDmd::chain(const std::span<const std::int16_t> table, const std::uint16_t restart, State& state,
                     const bool stairs) {
    std::size_t index = state.step++;
    if (state.step > table.size()) {
        state.step = restart;
        index = 0;
    }
    auto carried = std::bit_cast<std::uint16_t>(table[std::min(index, table.size() - 1U)]);
    for (std::size_t dot = 0; dot < dots && words_[dot] != 0; ++dot) {
        const auto offset = std::exchange(delay_[dot], carried);
        if (words_[dot] != dead) {
            words_[dot] = moved(words_[dot], offset);
            if (stairs ? words_[dot] >= 0xc1c0U : words_[dot] % width <= 10U) {
                words_[dot] = dead;
            }
        }
        carried = offset;
    }
}

// cs:3A24..3AA3: seven dots at a time.
void PanelDmd::wave(State& state) {
    const auto& table = data_.common.wave;
    std::size_t index = state.step++;
    if (state.step >= table.size()) {
        state.step = 0;
        index = 0;
    }
    auto carried = std::bit_cast<std::uint16_t>(table[std::min(index, table.size() - 1U)]);
    for (std::size_t first = 0; first + 7U <= dots; first += 7U) {
        const auto offset = std::exchange(delay_[first], carried);
        for (std::size_t dot = first; dot < first + 7U; ++dot) {
            if (words_[dot] == 0) {
                return;
            }
            words_[dot] = moved(words_[dot], offset);
        }
        carried = offset;
    }
}

// cs:3D94..3DC1.
void PanelDmd::fountain() {
    std::size_t speed = 0;
    std::size_t index = 0;
    do {
        const auto value = data_.common.velocity[speed];
        const auto rise = std::bit_cast<std::uint16_t>(static_cast<std::int16_t>(value > 0 ? -value : value));
        words_[index] = moved(words_[index], moved(rise, fall_));
        ++index;
        speed = (speed + 1U) % (data_.common.velocity.size() / 2U);
    } while (index < dots && words_[index] != 0);
}

// cs:3C9D (left), cs:3D04 (right) and cs:3DF7 (up).
void PanelDmd::slide(const int step) {
    for (std::size_t index = 0; index < dots && words_[index] != 0; ++index) {
        auto& dot = words_[index];
        if (dot == dead) {
            continue;
        }
        dot = moved(dot, static_cast<std::uint16_t>(step));
        const unsigned x = dot % width;
        if (step == -int{width} ? dot <= width : step < 0 ? x <= 5U : x >= 315U) {
            dot = dead;
        }
    }
}

// cs:3C24: every fourth dot takes its other colour, and the lights run along the text.
void PanelDmd::marquee(const std::uint16_t frames) {
    if (++marquee_clock_ <= frames) {
        return;
    }
    marquee_clock_ = 0;
    marquee_offset_ = marquee_offset_ >= 4U ? std::uint16_t{0} : static_cast<std::uint16_t>(marquee_offset_ + 1U);
    for (std::size_t light = 0; light < 150U; ++light) {
        words_[dots + marquee_offset_ + 4U * light] ^= 0x0fU;
    }
}

// cs:3E31..3ED9: five groups of six colours, 32 dots apart, go up and down as they travel.
void PanelDmd::shimmer() {
    shimmer_ = static_cast<std::int16_t>(shimmer_ + 2);
    if (shimmer_ > 0x488) {
        shimmer_ = -8;
    }
    constexpr std::array<std::uint8_t, 6> steps{6, 6, 0x0a, 0xf6, 0xfa, 0xfa};
    for (int group = 0; group < 5; ++group) {
        for (int place = 0; place < 6; ++place) {
            auto& word = words_[static_cast<std::size_t>(static_cast<int>(dots) + shimmer_ / 2 + 3 - place - 32 * group)];
            const auto low = static_cast<std::uint8_t>(word - steps[static_cast<std::size_t>(place)]);
            word = static_cast<std::uint16_t>((word & 0xff00U) | low);
        }
    }
}

PanelDmd::Tick PanelDmd::move(State& state, const std::uint16_t marquee_frames) {
    Tick result;
    if (state.counter == 0) {
        return result;
    }
    const auto after = [&state](const std::uint16_t frames) { return ++state.counter >= frames; };
    switch (state.effect) {
        case 1:
            if (after(150)) {
                if (state.counter == 150U) {
                    state.fade = 0x3e;
                    result.sound_ax = std::uint16_t{0x700d};
                }
                result.expired = fade(state);
                scatter();
            }
            break;
        case 2:
            if (after(100)) {
                result.expired = state.counter > 500U;
                chain(data_.common.shake, 1, state, false);
            }
            break;
        case 3:
            wave(state);
            break;
        case 4:
            if (after(50)) {
                result.expired = state.counter >= 650U;
                chain(data_.stairs, 0, state, true);
            }
            break;
        case 5:
            if (after(30)) {
                if (state.counter == 350U) {
                    state.fade = 0x3e;
                }
                result.expired = state.counter >= 350U && fade(state);
                chain(data_.common.sway, 0, state, false);
            }
            break;
        case 6:
            if (after(200)) {
                if (state.counter == 200U) {
                    state.fade = 0x3f;
                }
                result.expired = fade(state);
            }
            break;
        case 7:
            marquee(marquee_frames);
            break;
        case 8:
        case 9:
            if (after(100)) {
                result.expired = state.counter > 180U;
                if (!result.expired) {
                    if (state.counter == 105U) {
                        result.sound_ax = std::uint16_t{0x000e};
                    }
                    slide(state.effect == 8 ? -4 : 4);
                }
            }
            break;
        case 10:
            if (after(150)) {
                if (state.counter == 150U) {
                    state.fade = 0x3f;
                    fall_ = 0;
                }
                if (state.counter % 8U == 0) {
                    fall_ = moved(fall_, width);
                }
                result.expired = fade(state);
                fountain();
            }
            break;
        case 11: // Its sound belongs to frame 125, which is too early: it never plays.
            if (after(200)) {
                result.expired = state.counter > 230U;
                if (!result.expired) {
                    slide(-int{width});
                }
            }
            break;
        case 12:
            shimmer();
            break;
        default:
            break;
    }
    // A rule that asked for the end gets it whatever the effect.
    if (result.expired || state.counter == over) {
        state.counter = over;
        result.expired = true;
    }
    return result;
}

void PanelDmd::plot(std::vector<std::uint16_t>& output, std::vector<std::uint8_t>& colors) const {
    output.clear();
    colors.clear();
    for (std::size_t index = 0; index < dots && (index == 0 || words_[index] != 0); ++index) {
        if (words_[index] != dead && words_[index] <= last_dot) {
            output.push_back(words_[index]);
            colors.push_back(static_cast<std::uint8_t>(words_[dots + index] & 0xffU));
        }
    }
}

} // namespace epic::game
