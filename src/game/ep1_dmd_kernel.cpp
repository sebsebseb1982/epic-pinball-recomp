#include "game/ep1_dmd_kernel.h"

#include "core/format_error.h"
#include "core/mz_image.h"

#include <algorithm>
#include <bit>
#include <initializer_list>
#include <utility>

namespace epic::game {
namespace {

constexpr std::uint16_t window_width = 320;
constexpr std::uint16_t row_advance = 0x280; // Two window rows per glyph row.
constexpr std::uint16_t dead_word = 1;
constexpr std::uint8_t dac_white = 0x3f;

std::uint16_t add16(const std::uint16_t left, const std::uint16_t right) noexcept {
    return static_cast<std::uint16_t>(static_cast<std::uint32_t>(left) + right);
}

bool matches(const core::MzImage& executable, const std::uint16_t ip,
             const std::initializer_list<std::uint8_t> expected) {
    const auto actual = executable.bytes(executable.entry_cs(), ip, expected.size());
    return std::equal(expected.begin(), expected.end(), actual.begin(),
                      [](const std::uint8_t left, const std::byte right) {
                          return left == std::to_integer<std::uint8_t>(right);
                      });
}

} // namespace

std::optional<Ep1DmdKernelData> Ep1DmdKernelData::decode(const core::MzImage& executable,
                                                         const Ep1DmdDataLayout& layout) {
    try {
        // Primary cs:584B (font8) and cs:58B8 (font5) operands. The immediate
        // object segment is relocated by DOS, hence compared with the layout.
        const auto object = layout.append_object_segment;
        const auto low = static_cast<std::uint8_t>(object & 0xffU);
        const auto high = static_cast<std::uint8_t>(object >> 8U);
        if (layout.append_font8 != 0xbc26 || layout.append_font5 != 0xbe5e ||
            layout.append_object_line_pointer != 0x050c ||
            layout.append_font8_stride != font8_stride || layout.append_font5_stride != font5_stride ||
            !matches(executable, 0x5859, {0xb9, low, high}) ||
            !matches(executable, 0x586d, {0x8a, 0x87, 0x26, 0xbc}) ||
            !matches(executable, 0x5894, {0x89, 0x36, 0x0c, 0x05}) ||
            !matches(executable, 0x58c6, {0xb9, low, high}) ||
            !matches(executable, 0x58dc, {0x8a, 0x87, 0x5e, 0xbe}) ||
            !matches(executable, 0x5901, {0x89, 0x36, 0x0c, 0x05}) ||
            !matches(executable, 0x3f04, {0x83, 0x3e, 0x3b, 0x0b, 0x24}) ||
            !matches(executable, 0x3f16, {0x8b, 0x85, 0xa6, 0x0b}) ||
            !matches(executable, 0x40b8, {0x81, 0x3e, 0x3b, 0x0b, 0xb2, 0x00}) ||
            !matches(executable, 0x40cb, {0x8b, 0x85, 0x5c, 0x0c})) {
            return std::nullopt;
        }

        Ep1DmdKernelData result;
        result.velocity = layout.velocity_values;
        result.wave = layout.wave_values;
        const auto read_words = [&](const std::uint16_t address, const std::span<std::int16_t> words) {
            const auto bytes = executable.bytes(executable.data_segment(), address, words.size() * 2U);
            for (std::size_t index = 0; index < words.size(); ++index) {
                const auto low_byte = std::to_integer<unsigned>(bytes[index * 2U]);
                const auto high_byte = std::to_integer<unsigned>(bytes[index * 2U + 1U]);
                words[index] = std::bit_cast<std::int16_t>(static_cast<std::uint16_t>(low_byte | (high_byte << 8U)));
            }
        };
        read_words(0x0ba6, result.shake);
        read_words(0x0c5c, result.sway);
        result.initial_scratch = layout.initial_scratch;
        result.initial_fade = layout.initial_fade;
        const auto font8 = executable.bytes(object, layout.append_font8, result.font8.size());
        const auto font5 = executable.bytes(object, layout.append_font5, result.font5.size());
        const auto to_u8 = [](const std::byte value) { return std::to_integer<std::uint8_t>(value); };
        std::transform(font8.begin(), font8.end(), result.font8.begin(), to_u8);
        std::transform(font5.begin(), font5.end(), result.font5.begin(), to_u8);
        return result;
    } catch (const core::FormatError&) {
        return std::nullopt;
    }
}

Ep1DmdKernel::Ep1DmdKernel(const Ep1DmdKernelData& data)
    : data_(std::make_shared<const Ep1DmdKernelData>(data)), delay_(delay_words, 0),
      scratch_(data.initial_scratch), fade_(data.initial_fade) {}

bool Ep1DmdKernel::supported_effect(const std::uint8_t effect) noexcept {
    return effect <= 3 || (effect >= 5 && effect <= 11) || effect == 100;
}

Ep1DmdRefusal Ep1DmdKernel::rasterize(const std::span<const std::uint8_t> text, const bool font8,
                                      std::uint16_t di, std::vector<std::uint16_t>& dots) const {
    if (text.empty()) {
        return Ep1DmdRefusal::empty;
    }
    // font8: 7 rows by 7 columns, advance 14+2. font5: 5 by 5, advance 10+1.
    const std::size_t stride = font8 ? Ep1DmdKernelData::font8_stride : Ep1DmdKernelData::font5_stride;
    const std::size_t cells = font8 ? 7U : 5U;
    const std::uint16_t advance = font8 ? 16U : 11U;
    for (const std::uint8_t raw : text) {
        const std::uint8_t folded = raw > 0x60U ? static_cast<std::uint8_t>(raw - 0x20U) : raw;
        if (folded < 0x20U ||
            static_cast<std::size_t>(folded - 0x20U) >= Ep1DmdKernelData::glyph_count) {
            return Ep1DmdRefusal::glyph;
        }
        const std::size_t glyph = static_cast<std::size_t>(folded - 0x20U) * stride;
        for (std::size_t column = 0; column < cells; ++column) {
            for (std::size_t row = 0; row < cells; ++row) {
                const std::uint8_t bits = font8 ? data_->font8[glyph + row] : data_->font5[glyph + row];
                if (((bits >> (7U - column)) & 1U) == 0U) {
                    continue;
                }
                const std::uint16_t dot =
                    add16(di, static_cast<std::uint16_t>(column * 2U + row * row_advance));
                if (dot <= dead_word) {
                    return Ep1DmdRefusal::dot;
                }
                if (dots.size() >= max_storage_words - guard_words) {
                    return Ep1DmdRefusal::capacity;
                }
                dots.push_back(dot);
            }
        }
        di = add16(di, advance);
    }
    return Ep1DmdRefusal::none;
}

Ep1DmdRefusal Ep1DmdKernel::start(const std::span<const std::uint8_t> text, const std::uint16_t ax,
                                  std::uint16_t di) {
    if (!available()) {
        return Ep1DmdRefusal::unavailable;
    }
    const auto effect = static_cast<std::uint8_t>(ax & 0xffU);
    if (!supported_effect(effect)) {
        return Ep1DmdRefusal::effect;
    }
    const auto ah = static_cast<std::uint8_t>(ax >> 8U);
    if (ah != 0 && ah != 1 && ah != 3 && ah != 4) {
        return Ep1DmdRefusal::font;
    }
    const bool font8 = ah == 1 || ah == 4;
    if (ah <= 1) {
        // cs:15EB..1623: at most 30 characters, then centring in 320 pixels.
        if (text.size() > 0x1eU) {
            return Ep1DmdRefusal::length;
        }
        const std::size_t width = text.size() * (font8 ? 16U : 11U);
        if (width > window_width) {
            return Ep1DmdRefusal::width;
        }
        di = add16(di, static_cast<std::uint16_t>((window_width - width) / 2U + 1U));
    }

    std::vector<std::uint16_t> next;
    const auto refusal = rasterize(text, font8, di, next);
    if (refusal != Ep1DmdRefusal::none) {
        return refusal;
    }
    next.insert(next.end(), guard_words, 0);
    list_ = std::move(next);
    std::fill(delay_.begin(), delay_.end(), std::uint16_t{0});
    step_ = 0;
    effect_ = effect;
    counter_ = 1;
    grey_ = dac_white;
    fading_ = false;
    // scratch and fade deliberately survive, and shown_ waits for the next tick.
    return Ep1DmdRefusal::none;
}

Ep1DmdRefusal Ep1DmdKernel::append(const std::span<const std::uint8_t> text,
                                   const std::uint16_t routine, const std::uint16_t di) {
    if (!available()) {
        return Ep1DmdRefusal::unavailable;
    }
    if (routine != append_font8_routine && routine != append_font5_routine) {
        return Ep1DmdRefusal::font;
    }
    if (!running()) {
        return Ep1DmdRefusal::inactive;
    }
    const auto text_end = list_.end() - static_cast<std::ptrdiff_t>(guard_words);
    if (std::find(list_.begin(), text_end, std::uint16_t{0}) != text_end) {
        return Ep1DmdRefusal::list;
    }
    std::vector<std::uint16_t> next(list_.begin(), text_end);
    const auto refusal = rasterize(text, routine == append_font8_routine, di, next);
    if (refusal != Ep1DmdRefusal::none) {
        return refusal;
    }
    next.insert(next.end(), guard_words, 0);
    list_ = std::move(next);
    return Ep1DmdRefusal::none;
}

void Ep1DmdKernel::set_counter(const std::uint16_t value) noexcept {
    if (running() && value != 0) {
        counter_ = value;
    }
}

void Ep1DmdKernel::set_effect(const std::uint8_t effect) noexcept {
    if (running() && supported_effect(effect)) {
        effect_ = effect;
    }
}

void Ep1DmdKernel::stop() noexcept {
    counter_ = 0;
    shown_ = Ep1DmdShown{};
}

std::int32_t Ep1DmdKernel::frames_remaining() const noexcept {
    // Ticks until expiry: AL=1 fades 62 levels and AL=6 63 levels from their timing,
    // AL=5 62 levels from 350, AL=10 63 levels from 150, AL=2 ends after 800, AL=8/9 after 180,
    // AL=11 after 150.
    if (!running()) {
        return 0;
    }
    switch (effect_) {
        case 1: return data_->timing.scatter_from + 61 - counter_;
        case 2: return 801 - counter_;
        case 5: return 411 - counter_;
        case 6: return data_->timing.fade_from + 62 - counter_;
        case 8:
        case 9: return 181 - counter_;
        case 10: return 212 - counter_;
        case 11: return 151 - counter_;
        default: return -1;
    }
}

// cs:3E8B..3ED7. A do-while over the list: word zero is always processed, and a
// dead dot still consumes its velocity entry.
void Ep1DmdKernel::move_scatter() {
    std::size_t velocity = 0;
    std::size_t index = 0;
    do {
        auto& word = list_[index];
        if (word != dead_word) {
            word = add16(word, std::bit_cast<std::uint16_t>(data_->velocity[velocity]));
            const unsigned x = word % window_width;
            const unsigned y = word / window_width;
            if (x < 7U || x > 313U || y < 7U || y >= 196U) {
                word = dead_word;
            }
        }
        ++index;
        velocity = (velocity + 1U) % data_->velocity.size();
    } while (list_[index] != 0);
}

// cs:3EFC..3F5B and cs:40B0..4112. Every dot takes the displacement its predecessor had
// one frame earlier. A dead dot still passes the displacement on. Past the table the
// first word is used once and the step restarts at `restart` (1 for AL=2, 0 for AL=5).
void Ep1DmdKernel::move_chain(const std::span<const std::int16_t> table, const std::uint16_t restart) {
    std::size_t index = step_;
    step_ = add16(step_, 1);
    if (step_ > table.size()) {
        step_ = restart;
        index = 0;
    }
    std::uint16_t carried = std::bit_cast<std::uint16_t>(table[index]);
    scratch_ = add16(scratch_, carried);
    for (std::size_t dot = 0; list_[dot] != 0; ++dot) {
        const std::uint16_t offset = std::exchange(delay_[dot], carried);
        if (list_[dot] != dead_word) {
            list_[dot] = add16(list_[dot], offset);
            if (list_[dot] % window_width <= 10U) {
                list_[dot] = dead_word;
            }
        }
        carried = offset;
    }
}

// cs:3F6D..3FEC, and AL=7 with groups of four. Each group takes the displacement the previous
// group had one frame earlier; the delay store precedes the group's first test.
void Ep1DmdKernel::move_wave(const std::size_t group) {
    std::size_t wave = step_;
    step_ = add16(step_, 1);
    if (step_ >= data_->wave.size()) {
        step_ = 0;
        wave = 0;
    }
    std::uint16_t carried = std::bit_cast<std::uint16_t>(data_->wave[wave]);
    scratch_ = add16(scratch_, carried);
    for (std::size_t first = 0;; first += group) {
        // max_storage_words bounds first to 1344 < delay_words.
        const std::uint16_t offset = std::exchange(delay_[first], carried);
        for (std::size_t index = first; index < first + group; ++index) {
            if (list_[index] == 0) {
                return;
            }
            list_[index] = add16(list_[index], offset);
        }
        carried = offset;
    }
}

// EP6 cs:3A8E..3AB9. Dots take the first half of the scatter speeds, all upwards, and fall
// back faster and faster. Nothing dies on the edges.
void Ep1DmdKernel::move_fountain() {
    std::size_t velocity = 0;
    std::size_t index = 0;
    do {
        const auto speed = data_->velocity[velocity];
        const auto rise = static_cast<std::uint16_t>(speed > 0 ? -speed : speed);
        list_[index] = add16(list_[index], add16(rise, fall_));
        ++index;
        velocity = (velocity + 1U) % (data_->velocity.size() / 2U);
    } while (list_[index] != 0);
}

// cs:41F4..4224. The column test follows the subtraction, so a dot starting in
// columns 0..3 wraps to the end of the previous row instead of dying.
void Ep1DmdKernel::move_left() {
    for (std::size_t index = 0; list_[index] != 0; ++index) {
        if (list_[index] == dead_word) {
            continue;
        }
        list_[index] = static_cast<std::uint16_t>(list_[index] - 4U);
        if (list_[index] % window_width <= 5U) {
            list_[index] = dead_word;
        }
    }
}

// cs:425B..428C.
void Ep1DmdKernel::move_right() {
    for (std::size_t index = 0; list_[index] != 0; ++index) {
        if (list_[index] == dead_word) {
            continue;
        }
        list_[index] = add16(list_[index], 4);
        if (list_[index] % window_width >= 315U) {
            list_[index] = dead_word;
        }
    }
}

// cs:4345..436E: one row up; a dot reaching the first row dies.
void Ep1DmdKernel::move_up() {
    for (std::size_t index = 0; list_[index] != 0; ++index) {
        if (list_[index] == dead_word) {
            continue;
        }
        list_[index] = static_cast<std::uint16_t>(list_[index] - window_width);
        if (list_[index] <= window_width) {
            list_[index] = dead_word;
        }
    }
}

// cs:43EA..4425: word zero is consumed even when it is zero.
void Ep1DmdKernel::plot() {
    shown_.dots.clear();
    for (std::size_t index = 0; index == 0 || list_[index] != 0; ++index) {
        if (list_[index] != dead_word) {
            shown_.dots.push_back(list_[index]);
        }
    }
    shown_.grey = grey_;
    shown_fading_ = fading_;
    shown_.visible = true;
}

Ep1DmdTickResult Ep1DmdKernel::tick() {
    Ep1DmdTickResult result;
    if (!running()) {
        return result;
    }
    const auto& timing = data_->timing;
    const auto heard = [](const std::uint16_t ax) {
        return ax == 0 ? std::nullopt : std::optional<std::uint16_t>(ax);
    };
    bool expire = false;
    switch (effect_) {
        case 1:
            ++counter_;
            if (counter_ >= timing.scatter_from) {
                if (counter_ == timing.scatter_from) {
                    fade_ = 0x3e;
                    result.sound_ax = heard(timing.scatter_sound);
                }
                grey_ = fade_;
                fading_ = true;
                fade_ = static_cast<std::uint8_t>(fade_ - 1U);
                expire = grey_ <= 1U;
                move_scatter();
            }
            break;
        case 2:
            ++counter_;
            expire = counter_ > 800U;
            if (counter_ >= 100U) {
                move_chain(data_->shake, 1); // Also on the expiring tick.
            }
            break;
        case 3:
            move_wave(7); // The counter is never advanced: no natural expiry.
            break;
        case 5:
            ++counter_;
            if (counter_ >= 350U) {
                if (counter_ == 350U) {
                    fade_ = 0x3e;
                }
                grey_ = fade_;
                fading_ = true;
                fade_ = static_cast<std::uint8_t>(fade_ - 1U);
                expire = grey_ <= 1U;
            }
            if (counter_ >= 30U) {
                move_chain(data_->sway, 0); // Also on the expiring tick.
            }
            break;
        case 6:
            ++counter_;
            if (counter_ >= timing.fade_from) {
                if (counter_ == timing.fade_from) {
                    fade_ = dac_white;
                }
                grey_ = fade_;
                fading_ = true;
                fade_ = static_cast<std::uint8_t>(fade_ - 1U);
                expire = grey_ <= 1U;
            }
            break;
        case 7:
            move_wave(4); // No expiry either.
            break;
        case 10:
            ++counter_;
            if (counter_ >= 150U) {
                if (counter_ == 150U) {
                    fade_ = dac_white;
                    fall_ = 0;
                }
                if (counter_ % 8U == 0) {
                    fall_ = add16(fall_, window_width);
                }
                grey_ = fade_;
                fading_ = true;
                fade_ = static_cast<std::uint8_t>(fade_ - 1U);
                expire = grey_ <= 1U;
                move_fountain();
            }
            break;
        case 8:
        case 9:
            ++counter_;
            if (counter_ > 180U) {
                expire = true;
            } else if (counter_ >= 100U) {
                if (counter_ == 105U) {
                    result.sound_ax = heard(timing.slide_sound);
                }
                if (effect_ == 8) {
                    move_left();
                } else {
                    move_right();
                }
            }
            break;
        case 11:
            ++counter_;
            if (counter_ > 150U) {
                expire = true;
            } else if (counter_ >= 120U) {
                if (counter_ == 125U) {
                    result.sound_ax = heard(timing.slide_sound);
                }
                move_up();
            }
            break;
        default:
            break; // AL=0 and AL=100: static, and the counter stays put.
    }
    if (expire) {
        stop();
        result.expired = true;
        return result;
    }
    plot();
    result.plotted = true;
    return result;
}

} // namespace epic::game
