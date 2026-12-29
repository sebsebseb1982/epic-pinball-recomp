#include "game/ep1_strict_al1.h"

#include <bit>
#include <new>
#include <utility>

namespace epic::game {
namespace {

constexpr std::uint16_t first_movement_counter = 200;
constexpr std::uint16_t last_plotted_counter = 260;
constexpr std::uint16_t expiry_counter = 261;
constexpr std::uint16_t line_width = 320;
constexpr std::uint8_t fade_start = 0x3e;
constexpr std::uint8_t dac_index = 0xff;
constexpr std::uint8_t start_dac_grey = 0x3f;
constexpr std::uint8_t dac_channel_max = 0x3f;
constexpr std::uint16_t dead_word = 1;

class AllocationReset {
public:
    explicit AllocationReset(std::size_t& countdown) : countdown_(countdown) {}
    ~AllocationReset() {
        countdown_ = Ep1StrictAl1Runner::allocation_injection_disabled;
    }

private:
    std::size_t& countdown_;
};

Ep1StrictAl1TickResult tick_error(const Ep1StrictAl1Error error) {
    Ep1StrictAl1TickResult result;
    result.error = error;
    return result;
}

} // namespace

bool Ep1StrictAl1Runner::valid_configuration(const Ep1StrictAl1Config& config,
                                              Ep1StrictAl1Error& error) const noexcept {
    if (config.raw_storage_capacity < original_guard_word_count ||
        config.raw_storage_capacity > port_max_raw_storage_words ||
        config.text_history_capacity > port_max_text_history) {
        error = Ep1StrictAl1Error::invalid_capacity;
        return false;
    }
    if (config.velocity_table.size() != velocity_byte_count) {
        error = Ep1StrictAl1Error::invalid_table;
        return false;
    }
    if (config.initial_counter != 1U) {
        error = Ep1StrictAl1Error::invalid_counter;
        return false;
    }
    if (config.initial_step != 0U) {
        error = Ep1StrictAl1Error::invalid_step;
        return false;
    }
    if (config.initial_effect != 1U) {
        error = Ep1StrictAl1Error::invalid_effect;
        return false;
    }
    if (config.initial_dac_index != dac_index || config.initial_dac_grey != start_dac_grey ||
        config.initial_fade > dac_channel_max) {
        error = Ep1StrictAl1Error::invalid_config;
        return false;
    }
    error = Ep1StrictAl1Error::none;
    return true;
}

std::optional<Ep1StrictAl1Runner::RawLayout> Ep1StrictAl1Runner::classify_new_storage(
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
    // Empty original storage is exactly {0,0,0}. Word zero is processed before
    // the loop stops at word one, so only two zeros follow the terminator.
    if (words[0] == 0U && terminator == 1U && words.size() == original_guard_word_count) {
        return RawLayout{terminator, 0, words.size()};
    }
    return std::nullopt; // Missing or extra guards are not silently accepted.
}

bool Ep1StrictAl1Runner::valid_current_storage() const noexcept {
    if (!runtime_.configured || raw_.raw_words.size() != layout_.storage_words ||
        raw_.raw_words.size() < original_guard_word_count ||
        raw_.raw_words.size() > runtime_.raw_storage_capacity ||
        raw_.raw_words.size() > port_max_raw_storage_words ||
        layout_.terminator_index >= raw_.raw_words.size() ||
        raw_.raw_words[layout_.terminator_index] != 0U) {
        return false;
    }
    const bool normal_layout = layout_.guard_start == layout_.terminator_index;
    const bool empty_layout = layout_.guard_start == 0U && layout_.terminator_index == 1U &&
                              layout_.storage_words == original_guard_word_count;
    if (!normal_layout && !empty_layout) {
        return false;
    }
    for (std::size_t index = 1; index < layout_.terminator_index; ++index) {
        if (raw_.raw_words[index] == 0U) {
            return false;
        }
    }
    for (std::size_t index = layout_.terminator_index; index < raw_.raw_words.size(); ++index) {
        if (raw_.raw_words[index] != 0U) {
            return false;
        }
    }
    return true;
}

Ep1StrictAl1Error Ep1StrictAl1Runner::start(
    const Ep1StrictAl1Config& config, const std::span<const std::uint16_t> raw_words,
    const std::span<const std::string> text_history) {
    AllocationReset reset(allocation_countdown_);
    try {
        Ep1StrictAl1Error error = Ep1StrictAl1Error::none;
        if (!valid_configuration(config, error)) {
            return error;
        }
        if (raw_words.size() > config.raw_storage_capacity ||
            text_history.size() > config.text_history_capacity) {
            return Ep1StrictAl1Error::invalid_capacity;
        }
        const auto next_layout = classify_new_storage(raw_words);
        if (!next_layout) {
            return Ep1StrictAl1Error::invalid_list;
        }

        std::array<std::int16_t, velocity_word_count> next_velocities{};
        for (std::size_t index = 0; index < velocity_word_count; ++index) {
            const std::size_t byte_index = index * 2U;
            const std::uint16_t word = static_cast<std::uint16_t>(
                static_cast<std::uint16_t>(config.velocity_table[byte_index]) |
                (static_cast<std::uint16_t>(config.velocity_table[byte_index + 1U]) << 8U));
            next_velocities[index] = std::bit_cast<std::int16_t>(word);
        }

        Ep1StrictAl1State next_raw;
        allocation_point();
        next_raw.raw_words.assign(raw_words.begin(), raw_words.end());
        std::vector<std::string> next_text;
        allocation_point();
        next_text.assign(text_history.begin(), text_history.end());

        next_raw.scratch = runtime_.configured ? raw_.scratch : config.initial_scratch;
        next_raw.fade = runtime_.configured ? raw_.fade : config.initial_fade;
        next_raw.counter = config.initial_counter;
        next_raw.step = config.initial_step;
        next_raw.effect = config.initial_effect;
        next_raw.dac_index = config.initial_dac_index;
        next_raw.dac_grey = config.initial_dac_grey;
        next_raw.running = true;

        Ep1StrictAl1RuntimeConfig next_runtime = runtime_;
        next_runtime.velocities = next_velocities;
        next_runtime.raw_storage_capacity = config.raw_storage_capacity;
        next_runtime.text_history_capacity = config.text_history_capacity;
        next_runtime.message_fade_baseline = next_raw.fade;
        next_runtime.configured = true;

        // No shown copy or plot occurs here. All fallible work precedes commit.
        runtime_ = next_runtime;
        layout_ = *next_layout;
        raw_ = std::move(next_raw);
        current_text_history_ = std::move(next_text);
        return Ep1StrictAl1Error::none;
    } catch (const std::bad_alloc&) {
        return Ep1StrictAl1Error::allocation_failure;
    } catch (...) {
        return Ep1StrictAl1Error::invalid_config;
    }
}

Ep1StrictAl1Error Ep1StrictAl1Runner::append_dots(
    const std::span<const std::uint16_t> dots,
    const std::span<const std::string> added_text) {
    AllocationReset reset(allocation_countdown_);
    try {
        if (!runtime_.configured || !raw_.running) {
            return Ep1StrictAl1Error::inactive;
        }
        if (!valid_current_storage()) {
            return Ep1StrictAl1Error::invalid_list;
        }
        for (const std::uint16_t word : dots) {
            if (word == 0U || word == dead_word) {
                return Ep1StrictAl1Error::invalid_list;
            }
        }
        if (dots.size() > std::numeric_limits<std::size_t>::max() - raw_.raw_words.size() ||
            raw_.raw_words.size() + dots.size() > runtime_.raw_storage_capacity ||
            added_text.size() >
                std::numeric_limits<std::size_t>::max() - current_text_history_.size() ||
            current_text_history_.size() + added_text.size() > runtime_.text_history_capacity) {
            return Ep1StrictAl1Error::invalid_capacity;
        }

        Ep1StrictAl1State next_raw;
        allocation_point();
        next_raw = raw_;

        std::vector<std::uint16_t> new_words;
        allocation_point();
        if (!dots.empty()) {
            new_words.reserve(raw_.raw_words.size() + dots.size());
            const auto prefix_end = raw_.raw_words.begin() + layout_.guard_start;
            new_words.insert(new_words.end(), raw_.raw_words.begin(), prefix_end);
            new_words.insert(new_words.end(), dots.begin(), dots.end());
            new_words.insert(new_words.end(), original_guard_word_count, 0U);
            next_raw.raw_words = std::move(new_words);
        }

        std::vector<std::string> next_text;
        allocation_point();
        next_text = current_text_history_;
        allocation_point();
        next_text.reserve(current_text_history_.size() + added_text.size());
        next_text.insert(next_text.end(), added_text.begin(), added_text.end());

        std::optional<RawLayout> next_layout;
        if (!dots.empty()) {
            next_layout = classify_new_storage(next_raw.raw_words);
            if (!next_layout) {
                return Ep1StrictAl1Error::invalid_list;
            }
        }

        raw_ = std::move(next_raw);
        current_text_history_ = std::move(next_text);
        if (next_layout) {
            layout_ = *next_layout;
        }
        return Ep1StrictAl1Error::none;
    } catch (const std::bad_alloc&) {
        return Ep1StrictAl1Error::allocation_failure;
    } catch (...) {
        return Ep1StrictAl1Error::invalid_config;
    }
}

bool Ep1StrictAl1Runner::valid_active_state() const noexcept {
    if (!runtime_.configured || !raw_.running || raw_.counter == 0U ||
        raw_.counter > last_plotted_counter || raw_.step != 0U || raw_.effect != 1U ||
        raw_.dac_index != dac_index || raw_.fade > dac_channel_max ||
        raw_.dac_grey > dac_channel_max || !valid_current_storage()) {
        return false;
    }

    if (raw_.counter < first_movement_counter) {
        return raw_.fade == runtime_.message_fade_baseline &&
               raw_.dac_grey == start_dac_grey;
    }
    const auto expected_fade = static_cast<std::uint8_t>(expiry_counter - raw_.counter);
    const auto expected_grey = static_cast<std::uint8_t>(expiry_counter + 1U - raw_.counter);
    return raw_.fade == expected_fade && raw_.dac_grey == expected_grey;
}

Ep1StrictAl1Runner::MovementResult Ep1StrictAl1Runner::move_dots(
    std::vector<std::uint16_t>& words) const noexcept {
    std::size_t di = 0;
    std::size_t si = 0;
    std::size_t visits = 0;
    for (;;) {
        const std::size_t dot_index = di / 2U;
        if ((di & 1U) != 0U || dot_index >= words.size() || (si & 1U) != 0U ||
            si >= velocity_byte_count || visits >= words.size()) {
            return MovementResult{false, static_cast<std::uint16_t>(visits)};
        }
        ++visits;

        const std::uint16_t current = words[dot_index];
        if (current != dead_word) {
            const std::uint16_t velocity =
                std::bit_cast<std::uint16_t>(runtime_.velocities[si / 2U]);
            // The 8086 ADD writes a word before DIV. Conversion to uint16_t is
            // intentionally modulo 65536 before unsigned division by 320.
            const std::uint16_t moved = static_cast<std::uint16_t>(
                static_cast<std::uint32_t>(current) + static_cast<std::uint32_t>(velocity));
            const std::uint32_t wide = moved;
            const std::uint32_t y = wide / line_width;
            const std::uint32_t x = wide % line_width;
            words[dot_index] = x >= 7U && x <= 313U && y >= 7U && y <= 195U
                                   ? moved
                                   : dead_word;
        }

        // DI advances by two per raw word. SI also advances for a dead word,
        // then wraps after exactly 100 velocity-table bytes.
        di += 2U;
        si += 2U;
        if (si == velocity_byte_count) {
            si = 0;
        }
        const std::size_t next_dot_index = di / 2U;
        if (next_dot_index >= words.size()) {
            return MovementResult{false, static_cast<std::uint16_t>(visits)};
        }
        // The first subsequent zero terminates only after both index advances.
        // All later original guard words remain in the vector.
        if (words[next_dot_index] == 0U) {
            return MovementResult{true, static_cast<std::uint16_t>(visits)};
        }
    }
}

Ep1StrictAl1ShownState Ep1StrictAl1Runner::plot(
    const Ep1StrictAl1State& raw, const std::span<const std::string> text_history) {
    Ep1StrictAl1ShownState result;
    result.counter = raw.counter;
    result.dac_index = raw.dac_index;
    result.grey = raw.dac_grey;
    result.visible = true;

    allocation_point();
    result.text_history.assign(text_history.begin(), text_history.end());

    std::size_t dot_count = 0;
    for (std::size_t index = 0; index < raw.raw_words.size(); ++index) {
        const std::uint16_t word = raw.raw_words[index];
        if (index != 0U && word == 0U) {
            break;
        }
        if (word != dead_word) {
            ++dot_count;
        }
    }
    allocation_point();
    result.dots.reserve(dot_count);
    for (std::size_t index = 0; index < raw.raw_words.size(); ++index) {
        const std::uint16_t word = raw.raw_words[index];
        // cs:43EE..4427 processes word zero before its initial zero check.
        if (index != 0U && word == 0U) {
            break;
        }
        if (word != dead_word) {
            result.dots.push_back(word);
        }
    }
    return result;
}

void Ep1StrictAl1Runner::record(Ep1StrictAl1EventTrace& trace,
                                const Ep1StrictAl1EventKind kind,
                                const std::uint16_t counter, const std::uint16_t value,
                                const std::uint16_t live_rate_hz) noexcept {
    if (trace.size >= trace.entries.size()) {
        return;
    }
    trace.entries[trace.size] = Ep1StrictAl1Event{kind, counter, value, live_rate_hz};
    ++trace.size;
}

Ep1StrictAl1TickResult Ep1StrictAl1Runner::tick(const std::uint16_t live_rate_hz) {
    AllocationReset reset(allocation_countdown_);
    if (!runtime_.configured || !raw_.running) {
        return tick_error(Ep1StrictAl1Error::inactive);
    }
    if (!valid_active_state()) {
        return tick_error(Ep1StrictAl1Error::invalid_config);
    }
    if (raw_.counter + 1U == first_movement_counter && live_rate_hz == 0U) {
        return tick_error(Ep1StrictAl1Error::invalid_rate);
    }

    try {
        Ep1StrictAl1State next_raw;
        allocation_point();
        next_raw = raw_;

        Ep1StrictAl1TickResult result;
        const std::uint16_t next_counter = static_cast<std::uint16_t>(raw_.counter + 1U);
        next_raw.counter = next_counter;
        record(result.trace, Ep1StrictAl1EventKind::counter_increment, next_counter,
               next_counter);

        if (next_counter >= first_movement_counter) {
            if (next_counter == first_movement_counter) {
                next_raw.fade = fade_start;
                record(result.trace, Ep1StrictAl1EventKind::fade_initialize, next_counter,
                       next_raw.fade);
                Ep1StrictAl1Sound sound;
                sound.full_ax = sound_full_ax;
                sound.live_rate_hz = live_rate_hz;
                sound.sample = static_cast<std::uint8_t>(sound_full_ax & 0x00ffU);
                sound.pan = static_cast<std::uint8_t>((sound_full_ax >> 12U) & 0x0fU);
                result.sound = sound;
                record(result.trace, Ep1StrictAl1EventKind::sound, next_counter,
                       sound.full_ax, sound.live_rate_hz);
            }

            // One semantic DAC event abstracts the index and three colour OUTs.
            next_raw.dac_index = dac_index;
            next_raw.dac_grey = next_raw.fade;
            record(result.trace, Ep1StrictAl1EventKind::dac_write, next_counter,
                   next_raw.dac_grey);
            next_raw.fade = static_cast<std::uint8_t>(next_raw.fade - 1U);
            record(result.trace, Ep1StrictAl1EventKind::fade_decrement, next_counter,
                   next_raw.fade);
            if (next_raw.dac_grey <= 1U) {
                next_raw.counter = 0xffffU;
                record(result.trace, Ep1StrictAl1EventKind::expiry_mark, next_raw.counter,
                       next_raw.counter);
            }

            const auto movement = move_dots(next_raw.raw_words);
            if (!movement.ok) {
                return tick_error(Ep1StrictAl1Error::invalid_list);
            }
            record(result.trace, Ep1StrictAl1EventKind::movement, next_raw.counter,
                   movement.visited_words);
        }

        Ep1StrictAl1ShownState next_shown;
        if (next_raw.counter == 0xffffU) {
            // The tail stores zero and plots nothing after movement. This default
            // resets dots, text, counter, both DAC fields and visibility together.
            next_raw.counter = 0;
            next_raw.running = false;
            result.expired = true;
            result.plotted = false;
            record(result.trace, Ep1StrictAl1EventKind::expiry, 0, 0);
        } else {
            next_shown = plot(next_raw, current_text_history_);
            result.plotted = true;
            result.expired = false;
            record(result.trace, Ep1StrictAl1EventKind::plot, next_raw.counter,
                   static_cast<std::uint16_t>(next_shown.dots.size()));
        }

        raw_ = std::move(next_raw);
        shown_ = std::move(next_shown);
        if (result.expired) {
            current_text_history_.clear();
        }
        return result;
    } catch (const std::bad_alloc&) {
        return tick_error(Ep1StrictAl1Error::allocation_failure);
    } catch (...) {
        return tick_error(Ep1StrictAl1Error::invalid_config);
    }
}

void Ep1StrictAl1Runner::allocation_point() {
    if (allocation_countdown_ == allocation_injection_disabled) {
        return;
    }
    if (allocation_countdown_ == 0U) {
        throw std::bad_alloc();
    }
    --allocation_countdown_;
}

Ep1StrictAl1Snapshot Ep1StrictAl1Runner::snapshot() const {
    return Ep1StrictAl1Snapshot{raw_, shown_, current_text_history_};
}

std::optional<Ep1StrictAl1ShownState> Ep1StrictAl1Runner::render() const {
    if (!shown_.visible) {
        return std::nullopt;
    }
    return shown_;
}

} // namespace epic::game
