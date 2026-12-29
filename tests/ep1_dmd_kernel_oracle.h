// Differential checks of the production DMD kernel against three independent
// implementations: the test-only strict AL=1 and AL=3 runners and the legacy
// platform text/effect-9 code. Shared by the synthetic and real-data targets.
#pragma once

#include "game/ep1_dmd_kernel.h"
#include "game/ep1_strict_al1.h"
#include "game/ep1_strict_al3.h"
#include "platform/game_presentation.h"

#include <algorithm>
#include <bit>
#include <cstdint>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace epic::test {

struct DmdAppend {
    unsigned after_tick = 0;
    std::vector<std::uint8_t> text;
    std::uint16_t routine = 0;
    std::uint16_t di = 0;
};

inline void require(const bool condition, const std::string& message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

inline std::vector<std::uint8_t> dmd_text(const std::string_view text) {
    return {text.begin(), text.end()};
}

// Rebuilds engine fonts from the raw glyph bytes for the legacy rasterizer.
inline engine::SpriteSet dmd_fonts(const game::Ep1DmdKernelData& data) {
    engine::SpriteSet sprites;
    const auto add = [&](const engine::FontKind kind, const std::span<const std::uint8_t> bytes,
                         const std::uint32_t size) {
        sprites.fonts.push_back(engine::decode_font(
            std::as_bytes(bytes), 0, kind, game::Ep1DmdKernelData::glyph_count, size, size, size));
    };
    add(engine::FontKind::font8, data.font8, 8);
    add(engine::FontKind::font5, data.font5, 5);
    return sprites;
}

inline std::vector<std::uint16_t> narrow_dots(const platform::DotTextResult& result) {
    require(result.rejection == platform::DotTextRejection::none, "legacy rasterizer refused the text");
    std::vector<std::uint16_t> dots;
    for (const auto dot : result.dots) {
        dots.push_back(static_cast<std::uint16_t>(dot));
    }
    return dots;
}

inline std::vector<std::uint16_t> legacy_main(const engine::SpriteSet& fonts,
                                              const std::vector<std::uint8_t>& text,
                                              const std::uint16_t ax, const std::uint16_t di) {
    game::MessageRef message;
    message.bytes = text;
    message.mode_word = ax;
    message.position = di;
    return narrow_dots(platform::generate_dot_text(message, fonts));
}

inline std::vector<std::uint16_t> legacy_append(const engine::SpriteSet& fonts, const DmdAppend& append) {
    game::TextRef text;
    text.bytes = append.text;
    text.routine = append.routine;
    text.position = append.di;
    return narrow_dots(platform::generate_dot_line(text, fonts));
}

template <typename Word, std::size_t Size>
std::vector<std::uint8_t> little_endian(const std::array<Word, Size>& words) {
    std::vector<std::uint8_t> bytes;
    for (const auto word : words) {
        const auto value = std::bit_cast<std::uint16_t>(word);
        bytes.push_back(static_cast<std::uint8_t>(value & 0xffU));
        bytes.push_back(static_cast<std::uint8_t>(value >> 8U));
    }
    return bytes;
}

// Runs one message on the kernel and on the matching oracle, comparing raw list,
// controls and shown frame after every tick. Returns the ticks compared.
// Closed form for effect 8, independent of the kernel's per-frame loop. Columns
// 0..3 behave as 320..323 because the first subtraction crosses into the previous row.
inline std::vector<std::uint16_t> effect8_dots(const std::vector<platform::DotOffset>& dots,
                                               const std::int32_t counter, const std::int32_t start) {
    const std::int64_t moves = std::max<std::int64_t>(0, counter - std::max<std::int32_t>(100, start) + 1);
    std::vector<std::uint16_t> result;
    for (const auto dot : dots) {
        const std::int64_t column = dot % 320;
        const std::int64_t reach = column < 4 ? column + 320 : column;
        if (moves == 0 || reach - 4 * moves >= 6) {
            result.push_back(static_cast<std::uint16_t>(dot - 4 * moves));
        }
    }
    return result;
}

// Closed form for effect 11: one row per frame from counter 120, dead at offset 320 or less.
inline std::vector<std::uint16_t> effect11_dots(const std::vector<platform::DotOffset>& dots,
                                                const std::int32_t counter, const std::int32_t start) {
    const std::int64_t moves = std::max<std::int64_t>(0, counter - std::max<std::int32_t>(120, start) + 1);
    std::vector<std::uint16_t> result;
    for (const auto dot : dots) {
        if (moves == 0 || dot - 320 * moves > 320) {
            result.push_back(static_cast<std::uint16_t>(dot - 320 * moves));
        }
    }
    return result;
}

// Effect 2, one text line whose first dot is raw word `first_word` and which was present
// from move `first_move` on. A displacement enters at word 0 and reaches the next word one
// frame later, so dot k moves by table[n-1-k] at move n. Columns 0..10 kill at every move.
inline std::vector<std::uint16_t> effect2_dots(const std::vector<platform::DotOffset>& dots,
                                               const std::span<const std::int16_t> table,
                                               const std::int32_t counter, const std::size_t first_word,
                                               const std::int32_t first_move, const std::int32_t hold = 100,
                                               const std::size_t repeats = 0) {
    std::vector<std::uint16_t> result;
    for (std::size_t index = 0; index < dots.size(); ++index) {
        auto position = static_cast<std::uint16_t>(dots[index]);
        bool alive = true;
        for (std::int32_t move = first_move; move <= counter - hold; ++move) {
            const std::int64_t entered = std::int64_t{move} - 1 - static_cast<std::int64_t>(first_word + index);
            if (move - 1 - static_cast<std::int64_t>(index) >= first_move && entered >= 0) {
                // AL=5 uses its first word once more before starting over.
                const auto word = static_cast<std::size_t>(entered) % (table.size() + repeats);
                position = static_cast<std::uint16_t>(position + table[word % table.size()]);
            }
            alive = alive && position % 320U > 10U;
        }
        if (alive) {
            result.push_back(position);
        }
    }
    return result;
}

inline unsigned compare_dmd_message(game::Ep1DmdKernel& kernel, const game::Ep1DmdKernelData& data,
                                    const std::vector<std::uint8_t>& text, const std::uint16_t ax,
                                    const std::uint16_t di, const std::vector<DmdAppend>& appends,
                                    const unsigned ticks) {
    const auto effect = static_cast<std::uint8_t>(ax & 0xffU);
    const auto fonts = dmd_fonts(data);
    auto dots = legacy_main(fonts, text, ax, di);
    const auto scratch = kernel.scratch();
    const auto fade = kernel.fade();
    const auto before = kernel.shown();
    require(kernel.start(text, ax, di) == game::Ep1DmdRefusal::none, "kernel refused the message");
    require(kernel.shown() == before, "start changed the shown frame");
    require(kernel.scratch() == scratch && kernel.fade() == fade && kernel.counter() == 1 &&
                kernel.step() == 0,
            "start control state mismatch");

    auto raw = dots;
    raw.insert(raw.end(), 3, 0);
    game::Ep1StrictAl1Runner al1;
    game::Ep1StrictAl3Runner al3;
    if (effect == 1) {
        game::Ep1StrictAl1Config config;
        config.raw_storage_capacity = game::Ep1StrictAl1Runner::port_max_raw_storage_words;
        config.velocity_table = little_endian(data.velocity);
        config.initial_scratch = scratch;
        config.initial_counter = 1;
        config.initial_effect = 1;
        config.initial_fade = fade;
        config.initial_dac_index = 0xff;
        config.initial_dac_grey = 0x3f;
        require(al1.start(config, raw) == game::Ep1StrictAl1Error::none, "AL=1 oracle refused the list");
    } else if (effect == 3) {
        game::Ep1StrictAl3Config config;
        config.raw_storage_capacity = game::Ep1StrictAl3Runner::port_max_raw_storage_words;
        config.delay_capacity = game::Ep1StrictAl3Runner::delay_word_count;
        config.wave_table = little_endian(data.wave);
        config.initial_scratch = scratch;
        config.initial_counter = 1;
        config.initial_effect = 3;
        require(al3.start(config, raw) == game::Ep1StrictAl3Error::none, "AL=3 oracle refused the list");
    }
    // Effect 0/2/5/6/8/9/11/100 oracle: (initial dots, first moving counter) per text line.
    std::vector<std::pair<std::vector<platform::DotOffset>, std::int32_t>> lines;
    lines.push_back({{dots.begin(), dots.end()}, 0});

    for (unsigned tick = 0; tick < ticks; ++tick) {
        for (const auto& append : appends) {
            if (append.after_tick != tick) {
                continue;
            }
            const auto extra = legacy_append(fonts, append);
            const auto shown = kernel.shown();
            require(kernel.append(append.text, append.routine, append.di) == game::Ep1DmdRefusal::none,
                    "kernel refused the append");
            require(kernel.shown() == shown, "append changed the shown frame");
            if (effect == 1) {
                require(al1.append_dots(extra) == game::Ep1StrictAl1Error::none, "AL=1 append oracle");
            } else if (effect == 3) {
                require(al3.append_dots(extra) == game::Ep1StrictAl3Error::none, "AL=3 append oracle");
            }
            lines.push_back({{extra.begin(), extra.end()}, static_cast<std::int32_t>(tick) + 2});
        }

        const auto result = kernel.tick();
        const std::string where = " at effect " + std::to_string(effect) + " tick " + std::to_string(tick);
        std::vector<std::uint16_t> expected;
        std::uint8_t grey = 0x3f;
        bool expired = false;
        if (effect == 1) {
            const auto oracle = al1.tick(11000);
            require(oracle.error == game::Ep1StrictAl1Error::none, "AL=1 oracle error" + where);
            const auto& state = al1.raw_state();
            require(std::ranges::equal(state.raw_words, kernel.raw_words()) && state.fade == kernel.fade() &&
                        state.counter == kernel.counter(),
                    "AL=1 raw state mismatch" + where);
            require(result.sound_ax.has_value() == oracle.sound.has_value() &&
                        (!oracle.sound || *result.sound_ax == oracle.sound->full_ax),
                    "AL=1 sound mismatch" + where);
            expected = al1.shown_state().dots;
            grey = al1.shown_state().grey;
            expired = oracle.expired;
        } else if (effect == 3) {
            const auto oracle = al3.tick();
            require(oracle.error == game::Ep1StrictAl3Error::none, "AL=3 oracle error" + where);
            const auto& state = al3.raw_state();
            require(std::ranges::equal(state.raw_words, kernel.raw_words()) &&
                        state.scratch == kernel.scratch() && state.step == kernel.step() &&
                        kernel.counter() == 1 && kernel.frames_remaining() == -1 && !result.sound_ax,
                    "AL=3 raw state mismatch" + where);
            expected = al3.shown_state().dots;
        } else if (effect == 0 || effect == 100 || effect == 2 || effect == 5 || effect == 6) {
            const auto counter = static_cast<std::int32_t>(tick) + 2;
            std::size_t first_word = 0;
            for (const auto& [initial, first] : lines) {
                if (effect == 2) {
                    const auto moved =
                        effect2_dots(initial, data.shake, counter, first_word, std::max(0, first - 100));
                    expected.insert(expected.end(), moved.begin(), moved.end());
                } else if (effect == 5) {
                    const auto moved =
                        effect2_dots(initial, data.sway, counter, first_word, std::max(0, first - 30), 30, 1);
                    expected.insert(expected.end(), moved.begin(), moved.end());
                } else {
                    for (const auto dot : initial) {
                        expected.push_back(static_cast<std::uint16_t>(dot));
                    }
                }
                first_word += initial.size();
            }
            if (effect == 6 && counter >= 200) {
                grey = static_cast<std::uint8_t>(63 - (counter - 200));
            }
            if (effect == 5 && counter >= 350) {
                grey = static_cast<std::uint8_t>(62 - (counter - 350));
            }
            const std::int32_t end = effect == 2 ? 801 : effect == 5 ? 411 : 262;
            expired = effect != 0 && effect != 100 && counter >= end;
            const bool endless = effect == 0 || effect == 100;
            require(!result.sound_ax && (!endless || (kernel.counter() == 1 && kernel.frames_remaining() == -1)) &&
                        (endless || kernel.frames_remaining() == (expired ? 0 : end - counter)),
                    "effect 0/2/5/6/100 control mismatch" + where);
        } else {
            const auto counter = static_cast<std::int32_t>(tick) + 2;
            const std::int32_t last = effect == 11 ? 150 : 180;
            const std::int32_t chime = effect == 11 ? 125 : 105;
            expired = counter > last;
            for (const auto& [initial, first] : lines) {
                if (effect == 8) {
                    const auto moved = effect8_dots(initial, counter, first);
                    expected.insert(expected.end(), moved.begin(), moved.end());
                    continue;
                }
                if (effect == 11) {
                    const auto moved = effect11_dots(initial, counter, first);
                    expected.insert(expected.end(), moved.begin(), moved.end());
                    continue;
                }
                for (const auto dot :
                     platform::animate_effect9_dots(initial, counter, std::max<std::int32_t>(100, first))) {
                    expected.push_back(static_cast<std::uint16_t>(dot));
                }
            }
            require(result.sound_ax.has_value() == (counter == chime) &&
                        (counter != chime || *result.sound_ax == 0x000e),
                    "effect 8/9/11 sound mismatch" + where);
        }
        require(result.expired == expired && result.plotted == !expired &&
                    kernel.running() == !expired && kernel.shown().visible == !expired,
                "expiry mismatch" + where);
        if (expired) {
            require(kernel.shown() == game::Ep1DmdShown{} && kernel.frames_remaining() == 0,
                    "expiry did not blank the frame" + where);
            return tick + 1U;
        }
        require(kernel.shown().dots == expected && kernel.shown().grey == grey,
                "shown frame mismatch" + where);
    }
    return ticks;
}

} // namespace epic::test
