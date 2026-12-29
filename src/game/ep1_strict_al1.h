#pragma once

#include "game/ep1_strict_dmd_capacity.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace epic::game {

enum class Ep1StrictAl1Error : std::uint8_t {
    none,
    invalid_config,
    invalid_counter,
    invalid_step,
    invalid_effect,
    invalid_table,
    invalid_capacity,
    invalid_list,
    invalid_rate,
    inactive,
    allocation_failure,
};

// Native inputs for the reviewed EP1 AL=1 path (cs:3E3F..3EDB). Counter 1,
// step 0, effect 1 and start DAC FF/3F are the only supported start controls.
// initial_scratch and initial_fade are consumed only by the first successful
// start; replacements preserve the current raw values, as the original start
// does not clear DS 0x10C0 or DS 0x0B3F.
struct Ep1StrictAl1Config {
    // Port-only capacity in uint16_t storage words, including all three original
    // zero guard words. It is not a dot-only count and not an original limit.
    std::size_t raw_storage_capacity = 0;
    std::size_t text_history_capacity = 0;

    // Exactly 50 signed little-endian words (100 bytes), with no truncation.
    std::vector<std::uint8_t> velocity_table;

    std::uint16_t initial_scratch = 0;
    std::uint16_t initial_counter = 0;
    std::uint16_t initial_step = 0;
    std::uint8_t initial_effect = 0;
    std::uint8_t initial_fade = 0;
    std::uint8_t initial_dac_index = 0;
    std::uint8_t initial_dac_grey = 0; // Required to be exactly 0x3F.
};

// Mutable raw message state. raw_words is complete original-style storage,
// including all guard words; movement never resizes it. dac_index/dac_grey are
// the CURRENT raw DAC state, not necessarily the DAC used by the last plot.
// Expiry retains this raw inactive state and does not claim to clear original
// DS or object memory.
struct Ep1StrictAl1State {
    std::vector<std::uint16_t> raw_words;
    std::uint16_t scratch = 0;
    std::uint16_t counter = 0;
    std::uint16_t step = 0;
    std::uint8_t effect = 0;
    std::uint8_t fade = 0;
    std::uint8_t dac_index = 0;
    std::uint8_t dac_grey = 0;
    bool running = false;

    bool operator==(const Ep1StrictAl1State&) const = default;
};

// Last plotted/shown snapshot. A renderer consumes THIS metadata and these
// dots, never the newer raw list/current DAC or pending message text. start()
// and append_dots() deliberately leave this structure untouched until an
// accepted tick plots. Expiry resets every field, including counter and DAC.
struct Ep1StrictAl1ShownState {
    std::vector<std::uint16_t> dots;
    std::vector<std::string> text_history;
    std::uint16_t counter = 0;
    std::uint8_t dac_index = 0;
    std::uint8_t grey = 0;
    bool visible = false;

    bool operator==(const Ep1StrictAl1ShownState&) const = default;
};

struct Ep1StrictAl1Snapshot {
    Ep1StrictAl1State raw;
    Ep1StrictAl1ShownState shown;
    // Pending/raw port text metadata. It is not consumed by render() until a
    // successful plot copies it into shown.text_history.
    std::vector<std::string> message_text_history;

    bool operator==(const Ep1StrictAl1Snapshot&) const = default;
};

// Decoded private runtime inputs are exposed read-only so integration and
// failure-injection tests can verify atomic replacement of velocities,
// capacities and the per-message pre-200 fade baseline.
struct Ep1StrictAl1RuntimeConfig {
    std::array<std::int16_t, 50> velocities{};
    std::size_t raw_storage_capacity = 0;
    std::size_t text_history_capacity = 0;
    std::uint8_t message_fade_baseline = 0;
    bool configured = false;

    bool operator==(const Ep1StrictAl1RuntimeConfig&) const = default;
};

struct Ep1StrictAl1Sound {
    // Exact AX word to preserve at the later audio-conversion boundary.
    std::uint16_t full_ax = 0;
    std::uint16_t live_rate_hz = 0;
    std::uint8_t sample = 0;
    std::uint8_t pan = 0;

    bool operator==(const Ep1StrictAl1Sound&) const = default;
};

enum class Ep1StrictAl1EventKind : std::uint8_t {
    counter_increment,
    fade_initialize,
    sound,
    dac_write,
    fade_decrement,
    expiry_mark,
    movement,
    plot,
    expiry,
};

struct Ep1StrictAl1Event {
    Ep1StrictAl1EventKind kind = Ep1StrictAl1EventKind::counter_increment;
    std::uint16_t counter = 0;
    std::uint16_t value = 0;
    std::uint16_t live_rate_hz = 0;

    bool operator==(const Ep1StrictAl1Event&) const = default;
};

// Fixed-capacity to keep tick results allocation-free. DAC is one semantic
// event for the index plus three colour OUTs; individual hardware OUT cycles
// and per-dot stores are intentionally not claimed as a hardware trace.
struct Ep1StrictAl1EventTrace {
    static constexpr std::size_t capacity = 8;
    std::array<Ep1StrictAl1Event, capacity> entries{};
    std::size_t size = 0;

    std::span<const Ep1StrictAl1Event> span() const noexcept {
        return std::span<const Ep1StrictAl1Event>(entries.data(), size);
    }
    bool operator==(const Ep1StrictAl1EventTrace&) const = default;
};

struct Ep1StrictAl1TickResult {
    Ep1StrictAl1Error error = Ep1StrictAl1Error::none;
    bool plotted = false;
    bool expired = false;
    std::optional<Ep1StrictAl1Sound> sound;
    Ep1StrictAl1EventTrace trace;

    bool operator==(const Ep1StrictAl1TickResult&) const = default;
};

// Test-only native semantic runner; no F5, AL=3, award, hint, timer, emulator,
// audio device or production-presentation dependency. render() consumes only
// the last plotted shown state. start() updates raw state at counter 1 but does
// NOT plot it; the first accepted tick increments to 2 and plots. Replacement
// A->B therefore keeps A shown until B's first accepted tick. Start after
// expiry likewise remains invisible until that tick.
//
// Capacity is a conservative SHARED port policy, not an original limit. Raw-list,
// AL=3-delay and common-plot restore arithmetic is kept separate in
// ep1_strict_dmd_capacity.h. The restore writer emits 4 bytes/changed record plus
// 6 tail bytes; conditional region arithmetic permits 1351 total words, but region
// ownership/workload bounds are not proven. AL=1 and AL=3 therefore both refuse
// raw storage above 1350 TOTAL uint16 words INCLUDING the three guards (first
// policy refusal 1351). The 0x546 constants below describe delay evidence only.
//
// New starts use original-storage spelling: three zero guards are retained.
// Movement/plot process word zero, then stop at the first subsequent zero;
// later guards remain in raw_words. Empty {0,0,0}, leading-zero dots and normal
// nonempty lists are accepted. Nonzero trailing data, extra/missing guards and
// missing lookahead are rejected atomically. Internal layout metadata permits
// the original first guard to be modified by movement without reclassifying an
// empty list as malformed on the next tick.
//
// append_dots() is only a bounded raw-storage adapter, not a font routine. It
// inserts dots before the guards and appends pending port text without changing
// shown state. It refuses inactive messages and words 0/1. No F5 call site is
// enabled. Expiry resets the entire shown struct and pending port text while
// retaining raw inactive words/controls.
class Ep1StrictAl1Runner {
public:
    static constexpr std::size_t velocity_word_count = 50;
    static constexpr std::size_t velocity_byte_count = velocity_word_count * 2U;
    static constexpr std::size_t original_guard_word_count =
        Ep1StrictDmdCapacity::original_guard_word_count;
    static constexpr std::uint32_t derived_shared_storage_address =
        Ep1StrictDmdCapacity::delay_address;
    static constexpr std::uint32_t derived_shared_storage_end = Ep1StrictDmdCapacity::delay_end;
    static constexpr std::size_t derived_shared_word_count = Ep1StrictDmdCapacity::delay_word_count;
    static constexpr std::size_t port_max_raw_storage_words =
        Ep1StrictDmdCapacity::port_max_raw_storage_words;
    static constexpr std::size_t port_first_refused_raw_storage_words =
        Ep1StrictDmdCapacity::port_first_refused_raw_storage_words;
    static constexpr std::size_t port_max_text_history = 16;
    static constexpr std::uint16_t sound_full_ax = 0x700d;

    static constexpr std::size_t start_allocation_checkpoints = 2;
    static constexpr std::size_t append_allocation_checkpoints = 4;
    static constexpr std::size_t tick_allocation_checkpoints = 3; // Expiry uses one.
    static constexpr std::size_t allocation_injection_disabled =
        std::numeric_limits<std::size_t>::max();

    // Every failure is atomic, including private runtime/layout state and the
    // previous shown snapshot. text_history is pending port metadata, not an
    // original font/object routine.
    Ep1StrictAl1Error start(const Ep1StrictAl1Config& config,
                            std::span<const std::uint16_t> raw_words,
                            std::span<const std::string> text_history = {});

    // Bounded raw-storage append only; shown state and counter do not change.
    Ep1StrictAl1Error append_dots(std::span<const std::uint16_t> dots,
                                  std::span<const std::string> added_text = {});

    // Counter increments first. The fixed trace records semantic order:
    // counter/fade init/sound/DAC/fade decrement/expiry mark/movement/plot or
    // expiry. live_rate_hz is read only by the sound event entering counter 200.
    Ep1StrictAl1TickResult tick(std::uint16_t live_rate_hz);

    const Ep1StrictAl1State& raw_state() const noexcept { return raw_; }
    const Ep1StrictAl1ShownState& shown_state() const noexcept { return shown_; }
    const Ep1StrictAl1RuntimeConfig& runtime_config() const noexcept { return runtime_; }
    const std::vector<std::string>& message_text_history() const noexcept {
        return current_text_history_;
    }

    // Owning, repeatable reads. render() returns only last-plot shown metadata;
    // it never substitutes raw current DAC/list/pending text.
    Ep1StrictAl1Snapshot snapshot() const;
    std::optional<Ep1StrictAl1ShownState> render() const;

    // Deterministic test-only allocation checkpoints. The countdown applies to
    // the next start/append/tick only and is then automatically disarmed.
    void set_allocation_countdown_for_testing(std::size_t countdown) noexcept {
        allocation_countdown_ = countdown;
    }
    void disable_allocation_failure_injection_for_testing() noexcept {
        allocation_countdown_ = allocation_injection_disabled;
    }

private:
    struct RawLayout {
        std::size_t terminator_index = 0;
        std::size_t guard_start = 0;
        std::size_t storage_words = 0;
    };
    struct MovementResult {
        bool ok = false;
        std::uint16_t visited_words = 0;
    };

    bool valid_configuration(const Ep1StrictAl1Config& config,
                             Ep1StrictAl1Error& error) const noexcept;
    std::optional<RawLayout> classify_new_storage(
        std::span<const std::uint16_t> words) const noexcept;
    bool valid_current_storage() const noexcept;
    bool valid_active_state() const noexcept;
    MovementResult move_dots(std::vector<std::uint16_t>& words) const noexcept;
    Ep1StrictAl1ShownState plot(const Ep1StrictAl1State& raw,
                                std::span<const std::string> text_history);
    void allocation_point();
    static void record(Ep1StrictAl1EventTrace& trace, Ep1StrictAl1EventKind kind,
                       std::uint16_t counter, std::uint16_t value,
                       std::uint16_t live_rate_hz = 0) noexcept;

    Ep1StrictAl1RuntimeConfig runtime_{};
    RawLayout layout_{};
    std::size_t allocation_countdown_ = allocation_injection_disabled;
    Ep1StrictAl1State raw_;
    Ep1StrictAl1ShownState shown_;
    std::vector<std::string> current_text_history_;
};

static_assert(Ep1StrictAl1Runner::derived_shared_word_count == 1350);
static_assert(Ep1StrictAl1Runner::derived_shared_storage_address +
                  Ep1StrictAl1Runner::derived_shared_word_count * 2U ==
              Ep1StrictAl1Runner::derived_shared_storage_end);
static_assert(Ep1StrictAl1Runner::port_max_raw_storage_words == 1350);
static_assert(Ep1StrictAl1Runner::port_first_refused_raw_storage_words == 1351);
static_assert(Ep1StrictAl1Runner::port_max_raw_storage_words ==
              Ep1StrictDmdCapacity::port_max_raw_storage_words);
static_assert(Ep1StrictAl1Runner::port_max_raw_storage_words >
              Ep1StrictAl1Runner::original_guard_word_count);

} // namespace epic::game
