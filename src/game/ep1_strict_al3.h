#pragma once

#include "game/ep1_strict_dmd_capacity.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace epic::game {

enum class Ep1StrictAl3Error : std::uint8_t {
    none,
    invalid_config,
    invalid_counter,
    invalid_step,
    invalid_effect,
    invalid_table,
    invalid_capacity,
    invalid_list,
    inactive,
    allocation_failure,
};

// Native inputs for the reviewed EP1 AL=3 path (cs:3F60..3FF0). The verified
// real configuration uses scratch 0x7D64, step 0, counter 1 and effect 3.
// initial_scratch is consumed only by the first successful start; replacement
// preserves the current raw scratch because the original start does not clear
// DS 0x10C0. A nonzero initial step is accepted through 34 for directed tests.
struct Ep1StrictAl3Config {
    // Port-only capacities in uint16_t words. raw_storage_capacity includes all
    // three original zero guard words. delay_capacity must be exactly 0x546.
    std::size_t raw_storage_capacity = 0;
    std::size_t delay_capacity = 0;

    // Exactly 35 signed little-endian words (70 bytes), with no truncation.
    std::vector<std::uint8_t> wave_table;

    std::uint16_t initial_scratch = 0;
    std::uint16_t initial_counter = 0;
    std::uint16_t initial_step = 0;
    std::uint8_t initial_effect = 0;
};

// Mutable raw message state. raw_words is complete original-style storage,
// including all guard words; movement never resizes it. delay_words is the
// complete DS 0x4586 buffer, not a per-dot array. This state is distinct from
// the last-plot metadata below.
struct Ep1StrictAl3State {
    std::vector<std::uint16_t> raw_words;
    std::vector<std::uint16_t> delay_words;
    std::uint16_t scratch = 0;
    std::uint16_t counter = 0;
    std::uint16_t step = 0;
    std::uint8_t effect = 0;
    std::uint64_t render_frames = 0;
    std::int32_t frames_remaining = -1;
    bool running = false;

    bool operator==(const Ep1StrictAl3State&) const = default;
};

// Last plotted/shown snapshot. start() and append_dots() deliberately leave
// this structure untouched until an accepted tick plots. AL=3 has no natural
// expiry, fade, sound, DAC or coordinate-kill metadata.
struct Ep1StrictAl3ShownState {
    std::vector<std::uint16_t> dots;
    std::uint16_t scratch = 0;
    std::uint16_t counter = 0;
    std::uint16_t step = 0;
    std::uint8_t effect = 0;
    std::uint64_t render_frames = 0;
    std::int32_t frames_remaining = -1;
    bool visible = false;

    bool operator==(const Ep1StrictAl3ShownState&) const = default;
};

struct Ep1StrictAl3Snapshot {
    Ep1StrictAl3State raw;
    Ep1StrictAl3ShownState shown;

    bool operator==(const Ep1StrictAl3Snapshot&) const = default;
};

// Decoded private runtime inputs are exposed read-only for atomic replacement
// and table/capacity verification.
struct Ep1StrictAl3RuntimeConfig {
    std::array<std::int16_t, 35> waves{};
    std::size_t raw_storage_capacity = 0;
    std::size_t delay_capacity = 0;
    bool configured = false;

    bool operator==(const Ep1StrictAl3RuntimeConfig&) const = default;
};

struct Ep1StrictAl3TickResult {
    Ep1StrictAl3Error error = Ep1StrictAl3Error::none;
    bool plotted = false;
    // Always false: AL=3 has no natural counter expiry.
    bool expired = false;
    std::uint16_t selected_wave = 0;
    // Semantic visit counts only, not a hardware or ordered instruction trace.
    std::size_t visited_groups = 0;
    std::size_t visited_dots = 0;

    bool operator==(const Ep1StrictAl3TickResult&) const = default;
};

// Test-only native semantic runner; no F5, award, hint, timer, emulator, audio
// device or production-presentation dependency. start() updates raw state at
// counter 1 without plotting; the first accepted tick plots with AL=3 metadata.
// Replacement and append preserve the previous shown snapshot until that tick.
//
// Storage uses three zero guards, including empty {0,0,0}, leading-zero and
// ordinary nonempty lists. New/externally supplied storage is classified from
// word 1: the first subsequent zero is the terminator, exactly three zero words
// must remain, and nonzero trailing data or missing lookahead is rejected.
// Movement checks every position, including word 0, for zero before addition;
// movement and append therefore treat word 1 as live. The original shared plot
// (cs:43EE..4427) consumes word 0 even when it is zero, skips EVERY word 1
// (including word zero), and terminates only on a subsequent zero. AL=3 has no
// coordinate kill that creates word 1, but that shared plot filter still applies.
// Later words and guards remain raw. An early zero produced by uint16 addition
// is therefore retained with its later raw words. Append refuses an early
// subsequent zero with non-canonical trailing data rather than inserting behind
// it; leading word zero retains the shared plot/append behavior.
//
// Delay-only arithmetic (not a shared capacity grant): group g accesses delay at
// 14*g BEFORE dots 7*g. Group 192 uses 0xA80 and covers dots 1344..1350; group
// 193 would use 0xA8E outside the 0xA8C-byte buffer. Thus delay alone permits
// 1350 words before the terminator +3 guards =1353 total, first delay overflow
// 1354. The common plot restore writer is more restrictive: 4 bytes/changed
// record +6 tail bytes conditionally limits total storage to 1351 words. Since
// region ownership/workload bounds are unproven, this runner uses the SAME
// conservative shared policy as AL=1: at most 1350 TOTAL raw words including
// guards, first policy refusal 1351. See ep1_strict_dmd_capacity.h; no original
// capacity check is claimed.
class Ep1StrictAl3Runner {
public:
    static constexpr std::size_t wave_word_count = 35;
    static constexpr std::size_t wave_byte_count = wave_word_count * 2U;
    static constexpr std::size_t original_guard_word_count =
        Ep1StrictDmdCapacity::original_guard_word_count;
    static constexpr std::size_t dots_per_group = 7;
    static constexpr std::size_t delay_group_byte_stride = 14;

    static constexpr std::uint32_t wave_address = 0x0bf6;
    static constexpr std::uint32_t scratch_address = 0x10c0;
    static constexpr std::uint32_t list_address = Ep1StrictDmdCapacity::raw_list_address;
    static constexpr std::uint32_t delay_address = Ep1StrictDmdCapacity::delay_address;
    static constexpr std::size_t delay_word_count = Ep1StrictDmdCapacity::delay_word_count;
    static constexpr std::size_t delay_byte_count = delay_word_count * 2U;
    static constexpr std::uint32_t delay_end = Ep1StrictDmdCapacity::delay_end;

    static constexpr std::size_t last_delay_group = 192;
    static constexpr std::size_t last_delay_group_byte_offset = 0x0a80;
    static constexpr std::size_t first_overflow_delay_group = 193;
    static constexpr std::size_t first_overflow_delay_byte_offset = 0x0a8e;
    static constexpr std::size_t delay_only_max_words_before_terminator =
        Ep1StrictDmdCapacity::delay_only_max_words_before_terminator;
    static constexpr std::size_t delay_only_max_raw_storage_words =
        Ep1StrictDmdCapacity::delay_only_max_raw_storage_words;
    static constexpr std::size_t delay_only_first_refused_words =
        Ep1StrictDmdCapacity::delay_only_first_refused_words;
    static constexpr std::size_t port_max_raw_storage_words =
        Ep1StrictDmdCapacity::port_max_raw_storage_words;
    static constexpr std::size_t port_first_refused_raw_storage_words =
        Ep1StrictDmdCapacity::port_first_refused_raw_storage_words;

    // Every failure is atomic, including private runtime/layout state and the
    // previous shown snapshot. All fallible work precedes each commit.
    Ep1StrictAl3Error start(const Ep1StrictAl3Config& config,
                            std::span<const std::uint16_t> raw_words);

    // Bounded raw-storage append only. Zero append words are refused; word 1 is
    // allowed. Delay, scratch, step, counter, render_frames and shown do not change.
    Ep1StrictAl3Error append_dots(std::span<const std::uint16_t> dots);

    // Selects with the OLD step, advances/wraps step, updates scratch and the
    // delay/list recurrence, then plots. Counter stays 1 and render_frames grows.
    Ep1StrictAl3TickResult tick();

    const Ep1StrictAl3State& raw_state() const noexcept { return raw_; }
    const Ep1StrictAl3ShownState& shown_state() const noexcept { return shown_; }
    const Ep1StrictAl3RuntimeConfig& runtime_config() const noexcept { return runtime_; }

    // Owning, repeatable reads. render() consumes only last-plot shown metadata.
    Ep1StrictAl3Snapshot snapshot() const;
    std::optional<Ep1StrictAl3ShownState> render() const;

private:
    struct RawLayout {
        std::size_t terminator_index = 0;
        std::size_t guard_start = 0;
        std::size_t storage_words = 0;

        bool operator==(const RawLayout&) const = default;
    };
    struct MovementResult {
        Ep1StrictAl3Error error = Ep1StrictAl3Error::none;
        std::size_t visited_groups = 0;
        std::size_t visited_dots = 0;
    };

    bool valid_configuration(const Ep1StrictAl3Config& config,
                             Ep1StrictAl3Error& error) const noexcept;
    std::optional<RawLayout> classify_new_storage(
        std::span<const std::uint16_t> words) const noexcept;
    bool valid_current_storage() const noexcept;
    bool canonical_append_storage() const noexcept;
    Ep1StrictAl3Error validate_active_state() const noexcept;
    MovementResult move_dots(Ep1StrictAl3State& raw, std::uint16_t selected_wave) const noexcept;
    Ep1StrictAl3ShownState plot(const Ep1StrictAl3State& raw);

    Ep1StrictAl3RuntimeConfig runtime_{};
    RawLayout layout_{};
    Ep1StrictAl3State raw_{};
    Ep1StrictAl3ShownState shown_{};
};

static_assert(Ep1StrictAl3Runner::wave_word_count == 35);
static_assert(Ep1StrictAl3Runner::wave_byte_count == 70);
static_assert(Ep1StrictAl3Runner::delay_word_count == 1350);
static_assert(Ep1StrictAl3Runner::delay_byte_count == 0x0a8c);
static_assert(Ep1StrictAl3Runner::delay_address + Ep1StrictAl3Runner::delay_byte_count ==
              Ep1StrictAl3Runner::delay_end);
static_assert(Ep1StrictAl3Runner::delay_end == 0x5012);
static_assert(Ep1StrictAl3Runner::last_delay_group * Ep1StrictAl3Runner::delay_group_byte_stride ==
              Ep1StrictAl3Runner::last_delay_group_byte_offset);
static_assert(Ep1StrictAl3Runner::last_delay_group_byte_offset + 2U <=
              Ep1StrictAl3Runner::delay_byte_count);
static_assert(Ep1StrictAl3Runner::first_overflow_delay_group *
                  Ep1StrictAl3Runner::delay_group_byte_stride ==
              Ep1StrictAl3Runner::first_overflow_delay_byte_offset);
static_assert(Ep1StrictAl3Runner::first_overflow_delay_byte_offset + 2U >
              Ep1StrictAl3Runner::delay_byte_count);
static_assert(Ep1StrictAl3Runner::last_delay_group * Ep1StrictAl3Runner::dots_per_group == 1344);
static_assert(Ep1StrictAl3Runner::delay_only_max_words_before_terminator ==
              Ep1StrictAl3Runner::last_delay_group * Ep1StrictAl3Runner::dots_per_group +
                  Ep1StrictAl3Runner::dots_per_group - 1U);
static_assert(Ep1StrictAl3Runner::delay_only_max_raw_storage_words == 1353);
static_assert(Ep1StrictAl3Runner::delay_only_first_refused_words == 1354);
static_assert(Ep1StrictAl3Runner::port_max_raw_storage_words == 1350);
static_assert(Ep1StrictAl3Runner::port_first_refused_raw_storage_words == 1351);
static_assert(Ep1StrictAl3Runner::port_max_raw_storage_words ==
              Ep1StrictDmdCapacity::port_max_raw_storage_words);
static_assert(Ep1StrictAl3Runner::port_max_raw_storage_words >
              Ep1StrictAl3Runner::original_guard_word_count);

} // namespace epic::game
