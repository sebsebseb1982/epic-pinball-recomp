#include "game/ep1_strict_al3.h"

#include <bit>
#include <limits>
#include <new>
#include <utility>

namespace epic::game {
namespace {

constexpr std::uint16_t al3_counter = 1;
constexpr std::uint16_t last_step = 34;
constexpr std::uint8_t al3_effect = 3;
constexpr std::uint16_t shared_plot_dead_word = 1;

Ep1StrictAl3TickResult tick_error(const Ep1StrictAl3Error error) {
    Ep1StrictAl3TickResult result;
    result.error = error;
    return result;
}

} // namespace

bool Ep1StrictAl3Runner::valid_configuration(const Ep1StrictAl3Config& config,
                                              Ep1StrictAl3Error& error) const noexcept {
    if (config.raw_storage_capacity < original_guard_word_count ||
        config.raw_storage_capacity > port_max_raw_storage_words ||
        config.delay_capacity != delay_word_count) {
        error = Ep1StrictAl3Error::invalid_capacity;
        return false;
    }
    if (config.wave_table.size() != wave_byte_count) {
        error = Ep1StrictAl3Error::invalid_table;
        return false;
    }
    if (config.initial_counter != al3_counter) {
        error = Ep1StrictAl3Error::invalid_counter;
        return false;
    }
    if (config.initial_step > last_step) {
        // In particular, reject 0xFFFF before increment or any state mutation.
        error = Ep1StrictAl3Error::invalid_step;
        return false;
    }
    if (config.initial_effect != al3_effect) {
        error = Ep1StrictAl3Error::invalid_effect;
        return false;
    }
    error = Ep1StrictAl3Error::none;
    return true;
}

std::optional<Ep1StrictAl3Runner::RawLayout> Ep1StrictAl3Runner::classify_new_storage(
    const std::span<const std::uint16_t> words) const noexcept {
    if (words.size() < original_guard_word_count) {
        return std::nullopt;
    }

    std::size_t terminator = 1;
    while (terminator < words.size() && words[terminator] != 0U) {
        ++terminator;
    }
    if (terminator == words.size()) {
        return std::nullopt; // Missing subsequent-zero lookahead/terminator.
    }
    for (std::size_t index = terminator; index < words.size(); ++index) {
        if (words[index] != 0U) {
            return std::nullopt; // Nonzero data after the first subsequent zero.
        }
    }

    const std::size_t trailing_words = words.size() - terminator;
    if (trailing_words == original_guard_word_count) {
        return RawLayout{terminator, terminator, words.size()};
    }
    // Empty original storage is exactly {0,0,0}. Its append insertion point is
    // word zero, while its plot lookahead still stops at word index 1.
    if (words[0] == 0U && terminator == 1U && words.size() == original_guard_word_count) {
        return RawLayout{terminator, 0, words.size()};
    }
    return std::nullopt; // Missing or extra guards are not silently accepted.
}

bool Ep1StrictAl3Runner::valid_current_storage() const noexcept {
    if (!runtime_.configured || raw_.raw_words.size() != layout_.storage_words ||
        raw_.raw_words.size() < original_guard_word_count ||
        raw_.raw_words.size() > runtime_.raw_storage_capacity ||
        raw_.raw_words.size() > port_max_raw_storage_words ||
        layout_.terminator_index >= raw_.raw_words.size() ||
        raw_.raw_words[layout_.terminator_index] != 0U) {
        return false;
    }
    const bool normal_layout = layout_.guard_start == layout_.terminator_index &&
                               layout_.guard_start <= raw_.raw_words.size() &&
                               raw_.raw_words.size() - layout_.guard_start ==
                                   original_guard_word_count;
    const bool empty_layout = layout_.guard_start == 0U && layout_.terminator_index == 1U &&
                              layout_.storage_words == original_guard_word_count;
    if (!normal_layout && !empty_layout) {
        return false;
    }

    // The original terminator/guards are never written by AL=3. Earlier words
    // may legitimately become zero through modulo addition; those raw later
    // words are retained and dynamically terminate subsequent movement/plot.
    for (std::size_t index = layout_.guard_start; index < raw_.raw_words.size(); ++index) {
        if (raw_.raw_words[index] != 0U) {
            return false;
        }
    }
    return true;
}

bool Ep1StrictAl3Runner::canonical_append_storage() const noexcept {
    if (!valid_current_storage()) {
        return false;
    }
    // Word zero follows the shared leading-zero/plot rules. An early SUBSEQUENT
    // zero with later raw data is not canonical and is refused rather than
    // silently appending behind that terminator.
    const auto classified = classify_new_storage(raw_.raw_words);
    return classified && *classified == layout_;
}

Ep1StrictAl3Error Ep1StrictAl3Runner::start(
    const Ep1StrictAl3Config& config, const std::span<const std::uint16_t> raw_words) {
    try {
        Ep1StrictAl3Error error = Ep1StrictAl3Error::none;
        if (!valid_configuration(config, error)) {
            return error;
        }
        if (raw_words.size() > config.raw_storage_capacity) {
            return Ep1StrictAl3Error::invalid_capacity;
        }
        const auto next_layout = classify_new_storage(raw_words);
        if (!next_layout) {
            return Ep1StrictAl3Error::invalid_list;
        }

        std::array<std::int16_t, wave_word_count> next_waves{};
        for (std::size_t index = 0; index < wave_word_count; ++index) {
            const std::size_t byte_index = index * 2U;
            const std::uint16_t word = static_cast<std::uint16_t>(
                static_cast<std::uint16_t>(config.wave_table[byte_index]) |
                (static_cast<std::uint16_t>(config.wave_table[byte_index + 1U]) << 8U));
            next_waves[index] = std::bit_cast<std::int16_t>(word);
        }

        Ep1StrictAl3State next_raw;
        next_raw.raw_words.assign(raw_words.begin(), raw_words.end());
        // The original start clears exactly 0x546 words on every accepted start,
        // including replacement. No other delay size is silently substituted.
        next_raw.delay_words.assign(delay_word_count, 0U);
        next_raw.scratch = runtime_.configured ? raw_.scratch : config.initial_scratch;
        next_raw.counter = config.initial_counter;
        next_raw.step = config.initial_step;
        next_raw.effect = config.initial_effect;
        next_raw.render_frames = 0;
        next_raw.frames_remaining = -1;
        next_raw.running = true;

        Ep1StrictAl3RuntimeConfig next_runtime = runtime_;
        next_runtime.waves = next_waves;
        next_runtime.raw_storage_capacity = config.raw_storage_capacity;
        next_runtime.delay_capacity = config.delay_capacity;
        next_runtime.configured = true;

        // No shown copy or plot occurs here. All fallible work precedes commit.
        runtime_ = next_runtime;
        layout_ = *next_layout;
        raw_ = std::move(next_raw);
        return Ep1StrictAl3Error::none;
    } catch (const std::bad_alloc&) {
        return Ep1StrictAl3Error::allocation_failure;
    } catch (...) {
        return Ep1StrictAl3Error::invalid_config;
    }
}

Ep1StrictAl3Error Ep1StrictAl3Runner::append_dots(const std::span<const std::uint16_t> dots) {
    try {
        if (!runtime_.configured || !raw_.running) {
            return Ep1StrictAl3Error::inactive;
        }
        if (!valid_current_storage() || !canonical_append_storage()) {
            return Ep1StrictAl3Error::invalid_list;
        }
        for (const std::uint16_t word : dots) {
            if (word == 0U) {
                return Ep1StrictAl3Error::invalid_list;
            }
        }
        if (dots.size() > std::numeric_limits<std::size_t>::max() - raw_.raw_words.size() ||
            raw_.raw_words.size() + dots.size() > runtime_.raw_storage_capacity ||
            raw_.raw_words.size() + dots.size() > port_max_raw_storage_words) {
            return Ep1StrictAl3Error::invalid_capacity;
        }
        if (dots.empty()) {
            return Ep1StrictAl3Error::none;
        }

        std::vector<std::uint16_t> new_words;
        new_words.reserve(raw_.raw_words.size() + dots.size());
        const auto prefix_end = raw_.raw_words.begin() + layout_.guard_start;
        new_words.insert(new_words.end(), raw_.raw_words.begin(), prefix_end);
        new_words.insert(new_words.end(), dots.begin(), dots.end());
        new_words.insert(new_words.end(), original_guard_word_count, 0U);

        const auto next_layout = classify_new_storage(new_words);
        if (!next_layout) {
            return Ep1StrictAl3Error::invalid_list;
        }

        // Delay and every control/metadata field remain untouched. The new list
        // participates on the next accepted tick, not at this append call.
        raw_.raw_words = std::move(new_words);
        layout_ = *next_layout;
        return Ep1StrictAl3Error::none;
    } catch (const std::bad_alloc&) {
        return Ep1StrictAl3Error::allocation_failure;
    } catch (...) {
        return Ep1StrictAl3Error::invalid_config;
    }
}

Ep1StrictAl3Error Ep1StrictAl3Runner::validate_active_state() const noexcept {
    if (!runtime_.configured || !raw_.running) {
        return Ep1StrictAl3Error::inactive;
    }
    if (raw_.counter != al3_counter) {
        return Ep1StrictAl3Error::invalid_counter;
    }
    if (raw_.step > last_step) {
        return Ep1StrictAl3Error::invalid_step;
    }
    if (raw_.effect != al3_effect) {
        return Ep1StrictAl3Error::invalid_effect;
    }
    if (runtime_.raw_storage_capacity < original_guard_word_count ||
        runtime_.raw_storage_capacity > port_max_raw_storage_words ||
        runtime_.delay_capacity != delay_word_count ||
        raw_.delay_words.size() != delay_word_count) {
        return Ep1StrictAl3Error::invalid_capacity;
    }
    if (raw_.frames_remaining != -1 ||
        raw_.render_frames == std::numeric_limits<std::uint64_t>::max()) {
        return Ep1StrictAl3Error::invalid_config;
    }
    if (!valid_current_storage()) {
        return Ep1StrictAl3Error::invalid_list;
    }
    return Ep1StrictAl3Error::none;
}

Ep1StrictAl3Runner::MovementResult Ep1StrictAl3Runner::move_dots(
    Ep1StrictAl3State& raw, const std::uint16_t selected_wave) const noexcept {
    MovementResult result;
    std::uint16_t ax = selected_wave;
    std::size_t group = 0;
    for (;;) {
        // The delay access deliberately precedes the group's first dot check.
        if (group > std::numeric_limits<std::size_t>::max() / delay_group_byte_stride) {
            result.error = Ep1StrictAl3Error::invalid_capacity;
            return result;
        }
        const std::size_t delay_offset = group * delay_group_byte_stride;
        if (delay_offset > delay_byte_count || delay_byte_count - delay_offset < 2U) {
            result.error = Ep1StrictAl3Error::invalid_capacity;
            return result;
        }
        const std::size_t delay_index = delay_offset / 2U;
        if (delay_index >= raw.delay_words.size()) {
            result.error = Ep1StrictAl3Error::invalid_capacity;
            return result;
        }
        const std::uint16_t old_cx = raw.delay_words[delay_index];
        raw.delay_words[delay_index] = ax;
        ++result.visited_groups;

        if (group > std::numeric_limits<std::size_t>::max() / dots_per_group) {
            result.error = Ep1StrictAl3Error::invalid_list;
            return result;
        }
        const std::size_t first_dot = group * dots_per_group;
        for (std::size_t position = 0; position < dots_per_group; ++position) {
            if (first_dot >= raw.raw_words.size() ||
                position >= raw.raw_words.size() - first_dot) {
                result.error = Ep1StrictAl3Error::invalid_list;
                return result;
            }
            const std::size_t dot_index = first_dot + position;
            if (raw.raw_words[dot_index] == 0U) {
                // Stop the entire loop before adding to the terminator. Earlier
                // words in this group and this group's delay store are retained;
                // the zero, later words, later guards and later groups stay raw.
                return result;
            }
            raw.raw_words[dot_index] = static_cast<std::uint16_t>(
                static_cast<std::uint32_t>(raw.raw_words[dot_index]) +
                static_cast<std::uint32_t>(old_cx));
            ++result.visited_dots;
        }
        ax = old_cx;
        ++group;
    }
}

Ep1StrictAl3ShownState Ep1StrictAl3Runner::plot(const Ep1StrictAl3State& raw) {
    Ep1StrictAl3ShownState result;
    result.scratch = raw.scratch;
    result.counter = raw.counter;
    result.step = raw.step;
    result.effect = raw.effect;
    result.render_frames = raw.render_frames;
    result.frames_remaining = -1;
    result.visible = true;

    std::size_t dot_count = 0;
    for (std::size_t index = 0; index < raw.raw_words.size(); ++index) {
        const std::uint16_t word = raw.raw_words[index];
        if (index != 0U && word == 0U) {
            break;
        }
        if (word != shared_plot_dead_word) {
            ++dot_count;
        }
    }
    result.dots.reserve(dot_count);
    for (std::size_t index = 0; index < raw.raw_words.size(); ++index) {
        const std::uint16_t word = raw.raw_words[index];
        // cs:43EE..4427 consumes word zero even when it is zero, skips every
        // word 1 (including word zero), and terminates only on a subsequent zero.
        if (index != 0U && word == 0U) {
            break;
        }
        if (word != shared_plot_dead_word) {
            result.dots.push_back(word);
        }
    }
    return result;
}

Ep1StrictAl3TickResult Ep1StrictAl3Runner::tick() {
    const Ep1StrictAl3Error state_error = validate_active_state();
    if (state_error != Ep1StrictAl3Error::none) {
        return tick_error(state_error);
    }

    try {
        Ep1StrictAl3State next_raw = raw_;
        const std::uint16_t old_step = raw_.step;
        std::size_t wave_index = old_step;
        std::uint16_t next_step = static_cast<std::uint16_t>(old_step + 1U);
        if (next_step > last_step) {
            next_step = 0;
            wave_index = 0;
        }
        const std::uint16_t selected_wave =
            std::bit_cast<std::uint16_t>(runtime_.waves[wave_index]);
        next_raw.step = next_step;
        next_raw.scratch = static_cast<std::uint16_t>(
            static_cast<std::uint32_t>(next_raw.scratch) +
            static_cast<std::uint32_t>(selected_wave));
        ++next_raw.render_frames;
        next_raw.frames_remaining = -1;

        const MovementResult movement = move_dots(next_raw, selected_wave);
        if (movement.error != Ep1StrictAl3Error::none) {
            return tick_error(movement.error);
        }
        Ep1StrictAl3ShownState next_shown = plot(next_raw);

        Ep1StrictAl3TickResult result;
        result.plotted = true;
        result.expired = false;
        result.selected_wave = selected_wave;
        result.visited_groups = movement.visited_groups;
        result.visited_dots = movement.visited_dots;

        // Counter/effect/running are intentionally unchanged. Commit only after
        // movement and shown allocation have both succeeded.
        raw_ = std::move(next_raw);
        shown_ = std::move(next_shown);
        return result;
    } catch (const std::bad_alloc&) {
        return tick_error(Ep1StrictAl3Error::allocation_failure);
    } catch (...) {
        return tick_error(Ep1StrictAl3Error::invalid_config);
    }
}

Ep1StrictAl3Snapshot Ep1StrictAl3Runner::snapshot() const {
    return Ep1StrictAl3Snapshot{raw_, shown_};
}

std::optional<Ep1StrictAl3ShownState> Ep1StrictAl3Runner::render() const {
    if (!shown_.visible) {
        return std::nullopt;
    }
    return shown_;
}

} // namespace epic::game
