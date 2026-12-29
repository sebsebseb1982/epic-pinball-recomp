#pragma once

#include "game/classic_physics.h"
#include "game/ep1_rules.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <utility>
#include <vector>

namespace epic::game {

// Narrow test-only access for rule states whose real producers are not yet
// implemented. This is deliberately not a public production mutator.
struct Ep1RulesTestAccess {
    static void set_kicker_lit(Ep1RulesRuntime& rules, const std::size_t player,
                               const std::uint8_t value) {
        rules.players_.at(player).kicker_lit = value;
    }

    static void set_bumper_value(Ep1RulesRuntime& rules, const std::size_t player,
                                 const std::uint32_t value) {
        rules.players_.at(player).bumper_value = value;
    }

    static void set_mode(Ep1RulesRuntime& rules, const std::uint16_t value) {
        rules.game_state_.mode = value;
    }

    static void set_mode_state(Ep1RulesRuntime& rules, const std::uint16_t mode,
                               const std::uint16_t seconds, const std::uint16_t frame) {
        rules.game_state_.mode = mode;
        rules.game_state_.mode_seconds = seconds;
        rules.game_state_.mode_frame = frame;
    }

    static void set_skill_lane_rng(Ep1RulesRuntime& rules, const std::uint8_t value) {
        rules.game_state_.skill_lane_rng = value;
    }

    static void set_game_running(Ep1RulesRuntime& rules, const std::uint16_t value) {
        rules.game_state_.game_running = value;
    }

    static void set_diverter_state(Ep1RulesRuntime& rules, const std::uint8_t value) {
        rules.current_state().diverter_state = value;
    }

    static void set_center_hole_timer(Ep1RulesRuntime& rules, const std::uint8_t value) {
        rules.center_hole_timer_ = value;
    }

    static void set_millions_count(Ep1RulesRuntime& rules, const std::uint16_t value) {
        rules.millions_count_ = value;
    }

    static void set_phys_level(Ep1RulesRuntime& rules, const std::size_t player,
                               const std::uint16_t value) {
        rules.players_.at(player).phys_level = value;
    }

    static void set_phys_armed(Ep1RulesRuntime& rules, const std::size_t player,
                               const std::uint8_t value) {
        rules.players_.at(player).phys_armed = value;
    }

    static void set_test_step(Ep1RulesRuntime& rules, const std::size_t player,
                              const std::uint16_t value) {
        rules.players_.at(player).test_step = value;
    }

    static void set_phys_complete(Ep1RulesRuntime& rules, const std::size_t player,
                                  const std::uint8_t value) {
        rules.players_.at(player).phys_complete = value;
    }

    static void set_android_level(Ep1RulesRuntime& rules, const std::size_t player,
                                  const std::uint8_t value) {
        rules.players_.at(player).android_level = value;
    }

    static void set_req_ai(Ep1RulesRuntime& rules, const std::size_t player,
                           const std::uint8_t value) {
        rules.players_.at(player).req_ai = value;
    }

    static void set_iq(Ep1RulesRuntime& rules, const std::size_t player, const std::uint16_t value) {
        rules.players_.at(player).iq = value;
    }

    static void set_req_ai2(Ep1RulesRuntime& rules, const std::size_t player,
                            const std::uint8_t value) {
        rules.players_.at(player).req_ai2 = value;
    }

    static void set_req_activate(Ep1RulesRuntime& rules, const std::size_t player,
                                 const std::uint8_t value) {
        rules.players_.at(player).req_activate = value;
    }

    static void set_req_database(Ep1RulesRuntime& rules, const std::size_t player,
                                 const std::uint8_t value) {
        rules.players_.at(player).req_database = value;
    }

    static void set_drop_targets(Ep1RulesRuntime& rules, const std::size_t player,
                                 const std::array<std::uint8_t, 3>& value) {
        rules.players_.at(player).drop_targets = value;
    }

    static void set_target_bank_count(Ep1RulesRuntime& rules, const std::size_t player,
                                      const std::uint16_t value) {
        rules.players_.at(player).target_bank_count = value;
    }

    static void set_right_hole_timer(Ep1RulesRuntime& rules, const std::uint8_t value) {
        rules.right_hole_timer_ = value;
    }

    static void set_right_hole_count(Ep1RulesRuntime& rules, const std::uint8_t value) {
        rules.right_hole_count_ = value;
    }

    static void set_bonus_phys_holes(Ep1RulesRuntime& rules, const std::uint16_t value) {
        rules.bonus_phys_holes_ = value;
    }

    static void set_test_hole_timer(Ep1RulesRuntime& rules, const std::uint8_t value) {
        rules.test_hole_timer_ = value;
    }

    static void set_test_hole_count(Ep1RulesRuntime& rules, const std::uint8_t value) {
        rules.test_hole_count_ = value;
    }

    static void set_gate0_open(Ep1RulesRuntime& rules, const std::size_t player, const std::uint8_t value) {
        rules.players_.at(player).gate0_open = value;
    }

    static void set_score(Ep1RulesRuntime& rules, const std::size_t player, const std::uint32_t value) {
        rules.players_.at(player).score = value;
    }

    static void set_bonus_multiplier(Ep1RulesRuntime& rules, const std::size_t player,
                                     const std::uint16_t value) {
        rules.players_.at(player).bonus_multiplier = value;
    }

    // In the order of the original bonus screen.
    static void set_bonus_counters(Ep1RulesRuntime& rules, const std::array<std::uint16_t, 5>& value) {
        rules.bonus_tests_ = value[0];
        rules.bonus_power_ups_ = value[1];
        rules.bonus_phys_holes_ = value[2];
        rules.bonus_ramps_ = value[3];
        rules.bonus_left_lanes_ = value[4];
    }

    static std::array<std::uint16_t, 5> bonus_counters(const Ep1RulesRuntime& rules) {
        return {rules.bonus_tests_, rules.bonus_power_ups_, rules.bonus_phys_holes_, rules.bonus_ramps_,
                rules.bonus_left_lanes_};
    }

    static void set_bonus_tests(Ep1RulesRuntime& rules, const std::uint16_t value) {
        rules.bonus_tests_ = value;
    }

    static void set_diverter_outside_available(Ep1RulesRuntime& rules, const bool value) {
        rules.diverter_outside_available_ = value;
    }

    static void set_diverter_outside(ClassicPhysics& physics, const std::uint8_t value) {
        physics.ep1_diverter_outside_ = value;
    }

    static void set_presentation_tilt(Ep1RulesRuntime& rules, const bool value) {
        rules.presentation_.tilted = value;
    }

    static void set_texts(Ep1RulesRuntime& rules, std::vector<TextRef> texts) {
        rules.presentation_.texts = std::move(texts);
    }

    static Ep1TextRefRejection append_text_ref(Ep1RulesRuntime& rules, const std::uint32_t ds,
                                                const std::uint32_t routine,
                                                const std::int32_t position) {
        return rules.append_text_ref(ds, routine, position);
    }

    static void set_message_timing(Ep1RulesRuntime& rules, const std::uint8_t effect,
                                   const Ep1MessageEffect& timing) {
        rules.presentation_data_.message_effects.at(effect) = timing;
    }

    static void set_data_segment_file_offset(Ep1RulesRuntime& rules, const std::size_t value) {
        rules.presentation_data_.data_segment_file_offset = value;
    }

    static std::size_t data_segment_file_offset(const Ep1RulesRuntime& rules) {
        return rules.presentation_data_.data_segment_file_offset;
    }

    static void set_cached_message_serial(Ep1RulesRuntime& rules, const std::uint64_t value) {
        rules.presentation_.message_serial = value;
    }

    static void set_cached_render_frames(Ep1RulesRuntime& rules, const std::uint64_t value) {
        rules.presentation_.message_render_frames = value;
    }

    static void set_cached_message_counter(Ep1RulesRuntime& rules, const std::uint16_t value) {
        rules.presentation_.message_counter = value;
    }

    static void set_render_frames(Ep1RulesRuntime& rules, const std::uint64_t value) {
        rules.presentation_.message_render_frames = value;
        if (rules.presentation_.message) {
            rules.presentation_.message->render_frames =
                value <= static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max())
                    ? static_cast<std::int64_t>(value)
                    : -1;
        }
    }

    static void set_message_ref_serial(Ep1RulesRuntime& rules, const std::int64_t value) {
        rules.presentation_.message.value().serial = value;
    }

    static void set_message_ref_render_frames(Ep1RulesRuntime& rules, const std::int64_t value) {
        rules.presentation_.message.value().render_frames = value;
    }

    static const std::optional<Ep1DmdDataLayout>& dmd_data_layout(const Ep1RulesRuntime& rules) {
        return rules.presentation_data_.dmd_data_layout;
    }

    static void enable_diverter_journal(ClassicPhysics& physics, const bool value) {
        physics.ep1_diverter_journal_enabled_ = value;
        physics.ep1_diverter_journal_count_ = 0;
        physics.ep1_diverter_journal_.fill({});
    }

    static std::size_t diverter_journal_count(const ClassicPhysics& physics) {
        return physics.ep1_diverter_journal_count_;
    }

    static std::vector<Ep1DiverterJournalEntry> diverter_journal(const ClassicPhysics& physics) {
        if (physics.ep1_diverter_journal_count_ > physics.ep1_diverter_journal_.size()) {
            return {};
        }
        return std::vector<Ep1DiverterJournalEntry>(
            physics.ep1_diverter_journal_.begin(),
            physics.ep1_diverter_journal_.begin() + physics.ep1_diverter_journal_count_);
    }

    static std::vector<std::uint8_t> read_ds(const Ep1RulesRuntime& rules,
                                             const std::uint32_t address,
                                             const std::size_t count) {
        if (address > rules.ds_.size() || count > rules.ds_.size() - address) {
            throw std::out_of_range("test DS read is out of range");
        }
        return std::vector<std::uint8_t>(rules.ds_.begin() + address,
                                         rules.ds_.begin() + address + count);
    }

    static void write_ds(Ep1RulesRuntime& rules, const std::uint32_t address,
                         const std::vector<std::uint8_t>& bytes) {
        if (address > rules.ds_.size() || bytes.size() > rules.ds_.size() - address) {
            throw std::out_of_range("test DS write is out of range");
        }
        std::copy(bytes.begin(), bytes.end(), rules.ds_.begin() + address);
    }
};

// Independent full-linear test literals for gates[0]. These are deliberately
// not computed with production's coordinate conversion: raw bottom-half rows
// 166..173 become full rows 366..373 via 64000 + raw_y * 320 + x.
inline constexpr std::array<std::uint32_t, 24> ep1_gate0_test_offsets{
    117142U, 117143U, 117463U, 117464U, 117465U, 117785U,
    117786U, 117787U, 118107U, 118108U, 118109U, 118429U,
    118430U, 118431U, 118432U, 118752U, 118753U, 118754U,
    119074U, 119075U, 119076U, 119396U, 119397U, 119398U,
};

// Independent full-linear literals for the 14 diverter playfield stores.
// The outside graphics store belongs after index 10, before index 11.
inline constexpr std::array<std::uint32_t, 14> ep1_diverter_test_offsets{
    65000U, 65001U, 65002U, 65320U, 65321U, 65322U, 65640U,
    65641U, 65642U, 64365U, 64046U, 64685U, 64366U, 64047U,
};
inline constexpr std::size_t ep1_diverter_outside_after = 11U;
inline constexpr std::uint32_t ep1_diverter_outside_half = 1U;
inline constexpr std::uint32_t ep1_diverter_outside_raw = 65263U;
inline constexpr std::uint32_t ep1_diverter_outside_linear_key = 129263U;
inline constexpr std::uint32_t ep1_diverter_raw_alias_sentinel = 65263U;
inline constexpr std::array<std::uint32_t, 14> ep1_diverter_test_sentinels{
    0U, 64999U, 65003U, 65319U, 65323U, 65639U, 65643U,
    64364U, 64045U, 64048U, 64684U, 64686U, 65263U, 65264U,
};

inline std::vector<Ep1DiverterJournalEntry> ep1_expected_diverter_journal() {
    std::vector<Ep1DiverterJournalEntry> expected;
    for (std::size_t index = 0; index < ep1_diverter_test_offsets.size(); ++index) {
        if (index == ep1_diverter_outside_after) {
            expected.push_back({ep1_diverter_outside_linear_key, true});
        }
        expected.push_back({ep1_diverter_test_offsets[index], false});
    }
    return expected;
}

} // namespace epic::game
