#include "game/ep1_rules.h"

#include "core/mz_image.h"
#include "engine/physics_data.h"
#include "game/classic_physics.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <utility>

namespace epic::game {
namespace {

// Provenance for this manually reconstructed M3a slice (static references only;
// no original executable is run and no lifted graph is embedded or interpreted):
// * engine.json sensors: F0 cs:206F, F1 cs:2082, FC cs:2F3C, FD cs:2F44 and
//   FE cs:2F83; scan box/lockout/cooldown and always_fires=0xFE.
// * rules.json hooks.kicker (L19C1): bumper_value at DS 0x5ACF starts at
//   10,000; y<200 scores that dword, otherwise the slingshot scores 5,000.
// * rules.json h2379 (F6 centre): 500,000 per power level and 10,000,000
//   when a level-10 award resets power_level.
// * rules.json h2869/L2658..L278E (F8 left): millions_count is capped at 9;
//   the timer-75 path awards count * 1,000,000 and refreshes once.
// * rules.json h1f31 (FA top lanes): 50,000 per new lane, 2,000,000 for a
//   completed set, and skill_value starts at 1,000,000 then increases by
//   1,000,000 before the new value is awarded.
// * rules.json vars: score=0, bonus multiplier=1, four top-lane bytes=2.
// * rules.json h20bd base path (phys_armed != 1): F2/F3/F4 drop targets,
//   10,000 per incomplete target and 1,000,000 per completed bank. The armed
//   physical-systems progression came with S3b, the F9 objective consumer with S5b.
// * rules.json L238b/L33b0: F6 entry sets req_database|4 and increments
//   bonus_power_ups; the latter is cleared only on the tilted ball-end path.
//   Bonus count/payout remain outside M3e.
// * rules.json L102e..L1080: M3f flipper_lane_change rotates
//   top_lanes left and re-lights skill_lane with state 3. The latch clears only
//   when both flippers are released. The default game enables it since S5d;
//   constructors leave it off, which preserves all older traces.
// * rules.json L24cc..L2637: M3h implemented the first two ordinary right-sink
//   entries. M3i adds L2500's third/later lamp61/gate0.open=1 sequence and the
//   24 gate pixels from gates[0]. The kicker award stays outside the slice;
//   effect-3 messages remain explicitly unsupported.
// * rules.json L279b/L27a6: M3j left-kickback entry writes the ball, lamps,
//   lamp_flash, sound/lockout, gate0 and gate_timer in graph order.
// * rules.json L06e2..L06ff: the shared extra-gravity/gate timer range closes
//   gate0 at zero after sink reset and lamp 61, before frameCounters.
// Legacy lamp/message/audio RuleEvents remain diagnostic. Optional M3b lamp and
// static-DMD state is additive and limited to the implemented handler ops.

constexpr std::uint8_t sensor_f0 = 0xf0;
constexpr std::uint8_t sensor_f1 = 0xf1;
constexpr std::uint8_t sensor_f5 = 0xf5;
constexpr std::uint8_t sensor_f2 = 0xf2;
constexpr std::uint8_t sensor_f3 = 0xf3;
constexpr std::uint8_t sensor_f4 = 0xf4;
constexpr std::uint8_t sensor_f6 = 0xf6;
constexpr std::uint8_t sensor_f7 = 0xf7;
constexpr std::uint8_t sensor_f8 = 0xf8;
constexpr std::uint8_t sensor_f9 = 0xf9;
constexpr std::uint8_t sensor_fa = 0xfa;
constexpr std::uint8_t sensor_fb = 0xfb;
constexpr std::uint8_t sensor_fc = 0xfc;
constexpr std::uint8_t sensor_fd = 0xfd;
constexpr std::uint8_t sensor_fe = 0xfe;

struct GatePixel {
    std::uint16_t x;
    std::uint16_t y;
};

// rules.json gates[0]: routine cs:4470, table cs:443e, bottom-half offsets.
// Coordinates below already include the bottom-half y+200 conversion; the
// runtime buffer is the full 320x400 linear collision buffer.
constexpr std::array<GatePixel, 24> gate0_pixels{{
    {22, 366}, {23, 366}, {23, 367}, {24, 367}, {25, 367}, {25, 368},
    {26, 368}, {27, 368}, {27, 369}, {28, 369}, {29, 369}, {29, 370},
    {30, 370}, {31, 370}, {32, 370}, {32, 371}, {33, 371}, {34, 371},
    {34, 372}, {35, 372}, {36, 372}, {36, 373}, {37, 373}, {38, 373},
}};

constexpr auto gate0_offsets = [] {
    std::array<std::uint32_t, gate0_pixels.size()> result{};
    for (std::size_t index = 0; index < result.size(); ++index) {
        const auto [x, y] = gate0_pixels[index];
        result[index] = static_cast<std::uint32_t>(y) * 320U + x;
    }
    return result;
}();

// cs:270D..274F and cs:281E..2860. The independent graphics store belongs
// after the first 11 of these 14 full-linear playfield offsets.
constexpr std::array<std::uint32_t, 14> diverter_offsets{
    65000U, 65001U, 65002U, 65320U, 65321U, 65322U, 65640U,
    65641U, 65642U, 64365U, 64046U, 64685U, 64366U, 64047U,
};
constexpr std::size_t diverter_outside_after = 11U;

std::uint8_t gate0_pixel_value(const std::uint8_t control) noexcept {
    return control == 0 ? 0xebU : 0x01U;
}

bool level_one_colour(const std::uint8_t value) noexcept {
    return value == sensor_f1 || value == sensor_f8 || value == sensor_f9;
}

enum class F8Route : std::uint8_t {
    none,
    right_hole,
    left_kickback,
    left_hole,
    diverter,
};

F8Route f8_route(const SensorContext& context) noexcept {
    if (context.value != sensor_f8) {
        return F8Route::none;
    }
    if (bits16(context.x) >= 145U) {
        return F8Route::right_hole;
    }
    if (context.x <= 50) {
        return context.y > 320 ? F8Route::left_kickback : F8Route::left_hole;
    }
    return F8Route::diverter;
}

std::string_view unsupported_name(const std::uint8_t value) noexcept {
    switch (value) {
        case 0xf5: return "EP1.test_hole";
        case sensor_f7: return "EP1.right_sink";
        case 0xfb: return "EP1.left_lane";
        default: return "EP1.unmapped_sensor";
    }
}

std::uint16_t wrapping_rate(const std::int16_t velocity, const std::uint16_t base) noexcept {
    const std::uint32_t product = static_cast<std::uint32_t>(bits16(velocity)) * 100U;
    return static_cast<std::uint16_t>(static_cast<std::uint16_t>(product) + base);
}

void validate_ep1_data(const engine::PhysicsData& data) {
    if (data.table != 1 || data.capabilities.level != engine::PhysicsValidationLevel::ep1_validated ||
        data.capabilities.validated_table != 1) {
        throw std::invalid_argument("EP1 M3a rules require table 1 with ep1_validated capabilities");
    }
    if (data.ball.width != 15 || data.ball.height != 14 || data.ball.pixels.size() != 15U * 14U) {
        throw std::invalid_argument("EP1 M3a rules require the documented 15x14 ball scan geometry");
    }
}

std::uint8_t byte_at(const std::span<const std::byte> bytes, const std::size_t offset) {
    if (offset >= bytes.size()) {
        throw std::out_of_range("EP1 EXE read is out of range");
    }
    return std::to_integer<std::uint8_t>(bytes[offset]);
}

std::uint16_t u16_at(const std::span<const std::byte> bytes, const std::size_t offset) {
    return static_cast<std::uint16_t>(byte_at(bytes, offset) |
                                     (static_cast<std::uint16_t>(byte_at(bytes, offset + 1U)) << 8U));
}

struct MessageStringInfo {
    std::size_t size = 0;
    bool terminated = false;
};

MessageStringInfo message_string_info(const std::span<const std::uint8_t> bytes) noexcept {
    const std::size_t limit = std::min<std::size_t>(64, bytes.size());
    for (std::size_t index = 0; index < limit; ++index) {
        if (bytes[index] == 0) {
            return {index, true};
        }
    }
    return {limit, false};
}

std::optional<std::uint32_t> checked_exe_offset(const std::size_t base,
                                                 const std::uint32_t ds) noexcept {
    constexpr auto maximum = std::numeric_limits<std::uint32_t>::max();
    if (base > maximum) {
        return std::nullopt;
    }
    const auto bounded_base = static_cast<std::uint32_t>(base);
    if (ds > maximum - bounded_base) {
        return std::nullopt;
    }
    return bounded_base + ds;
}

bool supported_message_effect(const std::uint8_t effect, const Ep1MessageEffect& timing) noexcept {
    if (effect == 1) {
        return timing.decoded && timing.end_count != 0;
    }
    return effect == 9 && timing.decoded && timing.end_count == 180 && timing.fade_frames == 0;
}

enum class MessageTextRejection : std::uint8_t {
    none,
    unterminated,
    length,
    width,
    font,
};

MessageTextRejection validate_message_text(const MessageStringInfo info,
                                           const std::uint16_t ax) noexcept {
    if (!info.terminated) {
        return MessageTextRejection::unterminated;
    }
    const auto ah = static_cast<std::uint8_t>(ax >> 8U);
    if (ah <= 2) {
        if (info.size > 0x1eU) {
            return MessageTextRejection::length;
        }
        const std::size_t character_width = ah == 2 ? 8U : (ah == 0 ? 11U : 16U);
        if (character_width * info.size > 0x140U) {
            return MessageTextRejection::width;
        }
    }
    const bool font_supported = ah == 0 || ah == 1 || ah == 3 || ah == 4;
    return font_supported ? MessageTextRejection::none : MessageTextRejection::font;
}

bool format_number_text_bytes(const std::span<std::uint8_t> bytes, const std::uint32_t buffer,
                              const std::uint32_t value) noexcept {
    if (buffer >= bytes.size() || bytes.size() - buffer < 13U) {
        return false;
    }
    std::uint32_t remaining = value;
    std::uint32_t power = 1000000000U;
    bool significant = false;
    for (std::uint32_t index = 0; index < 9U; ++index) {
        const std::uint32_t digit = remaining / power;
        remaining -= digit * power;
        if (digit != 0 || significant) {
            significant = true;
            bytes[buffer + 1U + index] = static_cast<std::uint8_t>(0x30U + digit);
        }
        power /= 10U;
    }
    bytes[buffer + 10U] = static_cast<std::uint8_t>(0x30U + remaining);
    bytes[buffer + 12U] = 0;
    return true;
}

} // namespace

Ep1PresentationData Ep1PresentationData::from_executable(const core::MzImage& executable) {
    Ep1PresentationData result;
    const auto ds = executable.bytes(executable.data_segment(), 0, data_segment_size);
    result.data_segment.reserve(ds.size());
    for (const auto value : ds) {
        result.data_segment.push_back(std::to_integer<std::uint8_t>(value));
    }
    result.data_segment_file_offset = executable.image_off(executable.data_segment());

    // EP1 lamp_update cs:480D..481B. Both the order-table address and phase
    // limit are operands in the user's EXE, not constants copied from JSON.
    const auto lamp_code = executable.bytes(executable.entry_cs(), 0x480d, 15);
    if (byte_at(lamp_code, 0) != 0x2e || byte_at(lamp_code, 1) != 0x8a ||
        byte_at(lamp_code, 2) != 0x8f || byte_at(lamp_code, 12) != 0x80 ||
        byte_at(lamp_code, 13) != 0x3c) {
        throw std::runtime_error("EP1 lamp_update order-table signature does not decode");
    }
    const std::uint16_t table = u16_at(lamp_code, 3);
    result.lamp_phase_limit = byte_at(lamp_code, 14);
    const auto order = executable.bytes(executable.entry_cs(), table, result.lamp_order.size());
    for (std::size_t index = 0; index < order.size(); ++index) {
        result.lamp_order[index] = std::to_integer<std::uint8_t>(order[index]);
    }
    if (result.lamp_phase_limit == 0 || result.data_segment[0x5a72 + lamp_count] != 0xff) {
        throw std::runtime_error("EP1 lamp phase limit or lamp sentinel is invalid");
    }
    for (std::size_t phase = 1; phase <= result.lamp_phase_limit; ++phase) {
        const auto slot = result.lamp_order[phase];
        if (slot == 0 || slot > lamp_count) {
            throw std::runtime_error("EP1 lamp order table contains an out-of-range slot");
        }
    }
    result.lamp_order_valid = true;

    // Static scan of render_frame's effect blocks (EP1 cs:3E35..4373), following
    // TableGlue.messageEffects. Only counter/fade timing is consumed here. Dot
    // animation and effect sounds are reconstructed separately; this scan does
    // not validate those implementations or grant strict-DMD capabilities.
    constexpr std::size_t effect_begin = 0x3e35;
    constexpr std::size_t effect_end = 0x4373;
    const auto code = executable.bytes(executable.entry_cs(), effect_begin, effect_end - effect_begin);
    std::optional<std::uint8_t> effect;
    std::optional<std::uint32_t> last_compare;
    Ep1MessageEffect current;
    bool ended = false;
    const auto close = [&]() {
        if (effect && !result.message_effects[*effect].decoded) {
            current.decoded = true;
            result.message_effects[*effect] = current;
        }
    };
    std::size_t ip = 0;
    while (ip + 6 < code.size()) {
        if (byte_at(code, ip) == 0x80 && byte_at(code, ip + 1U) == 0x3e &&
            u16_at(code, ip + 2U) == 0x0b3a) {
            close();
            effect = byte_at(code, ip + 4U);
            last_compare.reset();
            current = Ep1MessageEffect{};
            ended = false;
            ip += 5;
            continue;
        }
        if ((byte_at(code, ip) == 0x81 || byte_at(code, ip) == 0x83) &&
            byte_at(code, ip + 1U) == 0x3e && u16_at(code, ip + 2U) == 0x0b3d) {
            last_compare = byte_at(code, ip) == 0x81 ? u16_at(code, ip + 4U) : byte_at(code, ip + 4U);
            ip += byte_at(code, ip) == 0x81 ? 6U : 5U;
            continue;
        }
        if (byte_at(code, ip) == 0xc6 && byte_at(code, ip + 1U) == 0x06 &&
            u16_at(code, ip + 2U) == 0x0b3f) {
            current.fade_frames = byte_at(code, ip + 4U);
            ip += 5;
            continue;
        }
        if (byte_at(code, ip) == 0xc7 && byte_at(code, ip + 1U) == 0x06 &&
            u16_at(code, ip + 2U) == 0x0b3d && byte_at(code, ip + 4U) == 0xff &&
            byte_at(code, ip + 5U) == 0xff) {
            if (!ended && last_compare) {
                current.end_count = static_cast<std::uint16_t>(*last_compare);
                ended = true;
            }
            ip += 6;
            continue;
        }
        ++ip;
    }
    close();
    result.dmd_data_layout = decode_ep1_dmd_data_layout(executable, result.data_segment);
    if (result.dmd_data_layout) {
        result.dmd_kernel_data = Ep1DmdKernelData::decode(executable, *result.dmd_data_layout);
    }
    return result;
}

Ep1RulesRuntime::Ep1RulesRuntime(const engine::PhysicsData& data, const bool original_ball_cycle)
    : original_ball_cycle_(original_ball_cycle) {
    validate_ep1_data(data);
    reset();
}

Ep1RulesRuntime::Ep1RulesRuntime(const engine::PhysicsData& data, const core::MzImage& executable,
                                 const bool presentation_enabled, const bool flipper_lane_rotation_enabled,
                                 const bool original_ball_cycle, const bool strict_dmd)
    : original_ball_cycle_(original_ball_cycle),
      presentation_enabled_(presentation_enabled),
      flipper_lane_rotation_enabled_(flipper_lane_rotation_enabled), strict_dmd_(strict_dmd) {
    validate_ep1_data(data);
    if (strict_dmd_ && !presentation_enabled_) {
        throw std::invalid_argument("EP1 strict DMD requires the presentation path");
    }
    if (presentation_enabled_) {
        presentation_data_ = Ep1PresentationData::from_executable(executable);
    }
    reset();
}

Ep1RulesRuntime::Ep1RulesRuntime(const engine::PhysicsData& data, Ep1PresentationData presentation_data,
                                 const bool flipper_lane_rotation_enabled, const bool original_ball_cycle,
                                 const bool strict_dmd)
    : original_ball_cycle_(original_ball_cycle), presentation_enabled_(true),
      flipper_lane_rotation_enabled_(flipper_lane_rotation_enabled), strict_dmd_(strict_dmd),
      presentation_data_(std::move(presentation_data)) {
    validate_ep1_data(data);
    reset();
}

void Ep1RulesRuntime::reset() {
    RulesRuntime::reset();
    players_.fill(Ep1PlayerState{});
    game_state_.power_level = 0;
    game_state_.skill_lane = 0;
    current_player_ = 0;
    last_player_ = 0;
    scores_clock_ = 0;
    balls_remaining_ = static_cast<std::uint8_t>(options_.balls);
    game_over_ = false;
    score_refreshes_ = 0;
    score_dirty_ = false;
    bonus_power_ups_ = 0;
    right_sink_timer_ = 0;
    right_sink_count_ = 0;
    right_hole_timer_ = 0;
    right_hole_count_ = 0;
    test_hole_timer_ = 0;
    test_hole_count_ = 0;
    bonus_tests_ = 0;
    bonus_phys_holes_ = 0;
    bonus_ramps_ = 0;
    left_lane_msg_toggle_ = 0;
    gate_timer_ = 0;
    ball_start_score_ = 0;
    palette_dim_passes_ = 0;
    final_screen_ = FinalScreen::none;
    final_frames_ = 0;
    interruption_ = Interruption::none;
    interruption_frames_ = 0;
    resume_point_.reset();
    add_ball_ = false;
    left_game_ = false;
    sound_on_ = options_.sound;
    music_on_ = options_.music;
    key_delay_ = 20;
    scroll_ = 178;
    manual_scroll_ = 0;
    view_scroll_ = 178;
    lowest_row_ = 298;
    tracking_ = 2;
    panel_wanted_ = true;
    panel_motion_ = 0;
    split_line_ = 0x1b9;
    hint_ = 1;
    hint_frames_ = 121;
    demo_hold_ = 0;
    demo_still_ = 0;
    demo_x_.fill(0);
    demo_y_.fill(0);
    demo_flippers_ = 0;
    bonus_visible_ = false;
    continue_armed_ = false;
    flip_lane_latch_ = false;
    reset_per_ball_state();
    unsupported_reported_.clear();
    lamp_flash_slot_ = 0;
    lamp_flash_frames_ = 0;
    if (presentation_enabled_) {
        reset_presentation();
    }
}

void Ep1RulesRuntime::reset_per_ball_state() noexcept {
    center_hole_timer_ = 0;
    center_hole_count_ = 0;
    millions_count_ = 0;
    game_state_.power_level = 0;
    // The right-sink timer/count/toggle and gate timer have no ball-end clear
    // in the inspected graph. Right-hole/test-hole timers/counts and their bonus
    // counters are preserved here too. This function belongs to the simplified
    // cycle: the original one clears its counters in ball_end and plunger_released.
}

void Ep1RulesRuntime::new_game(ClassicPhysics& physics) {
    // reset_to_rest resets this runtime through ClassicPhysics::reset_to_power_on.
    physics.reset_to_rest();
    game_state_.game_running = wrap_add16(game_state_.game_running, 1);
    physics.set_serve_on_empty(false);
    physics.set_sensor_lockout(0);
    physics.set_sensor_cooldown(0);
    physics.set_kicker_cooldown(0);
    physics.set_extra_gravity(0);
    physics.set_tilted(false);
    for (std::size_t index = 0; index < physics.balls().size(); ++index) {
        physics.set_ball(index, BallState{});
    }
    if (original_ball_cycle_) {
        // The EXE starts with slot 0 already in the lane and serve_delay 0, so the
        // ball-end routine does not run before the first ball.
        BallState ball;
        ball.active = 1;
        ball.x = physics.data().serve.x;
        ball.y = physics.data().serve.y;
        physics.set_ball(0, ball);
        if (options_.gravity != 0) {
            auto parameters = physics.parameters();
            parameters[9] = static_cast<std::int16_t>(parameters[9] + options_.gravity); // cs:0073.
            physics.set_parameters(parameters);
        }
        if (!options_.demo) {
            redraw_status_panel(); // cs:03D2.
        }
        if (options_.intro) {
            interruption_ = Interruption::intro_fade;
            view_scroll_ = 0;
            presentation_.palette_rise_passes = std::uint8_t{0};
            if (presentation_enabled_) {
                ds_.at(0x5a2c) = 1;
            }
        } else {
            begin_play();
        }
        publish_view();
    } else {
        physics.serve_ball();
    }
    emit(RuleEventKind::new_game, "EP1.new_game", balls_remaining_);
    sync_presentation(physics);
}

void Ep1RulesRuntime::frame_start(ClassicPhysics& physics) {
    if (presentation_enabled_) {
        presentation_.audio_events.clear();
        // TextRef is persistent history for the active message serial. Producers
        // stamp its first eligible render; only replacement/expiry/reset clears it.
        presentation_.lamp_writes.clear();
    }
    const auto input = physics.input();
    if (game_over_ && (original_ball_cycle_ ? continue_pressed(physics)
                                            : input.contains(InputBit::plunger) || input.contains(InputBit::space))) {
        new_game(physics);
    }
    if (options_.players > 1 && palette_dim_passes_ != 0 && !game_over_ && !simulation_paused()) {
        // cs:04D2..06DF, before anything else in the frame, until the ball is launched.
        ++scores_clock_;
        if (scores_clock_ == 300) {
            show_scores("EP1.waiting_scores", false);
        } else if (scores_clock_ == 600) {
            scores_clock_ = 0;
            static_cast<void>(show_bonus("EP1.waiting_bonus"));
        }
    }
    sync_presentation(physics);
}

void Ep1RulesRuntime::begin_play() {
    constexpr std::string_view handler = "EP1.game_start";
    // cs:04B4..04D2. PRESS SPACE TO BEGIN starts 50 frames into its life.
    if (!options_.demo && begin_message(handler, 0x0571, 6, 0xc800)) {
        set_ds_u16(0x0b3d, 50);
        presentation_.message_counter = 50;
        dmd_.set_counter(50);
    }
    log_lamp(handler, 4, 3);
    game_state_.skill_lane = 2;
}

void Ep1RulesRuntime::show_next_hint() {
    if (hint_ == 0) {
        return;
    }
    ++hint_frames_;
    if (hint_frames_ <= 280) {
        return;
    }
    hint_frames_ = 0;
    if (presentation_enabled_) {
        // The two lines of a hint follow each other in the pointer table DS 0x39.
        const auto text = [&](const unsigned entry) { return std::uint32_t{ds_u16(0x39U + 2U * entry)}; };
        const auto second = text(hint_);
        if (begin_message("EP1.hint", text(hint_ - 1U), 6, 0x5f00) && ds_.at(second) != 0) {
            const auto length = static_cast<unsigned>(
                std::find(ds_.begin() + second, ds_.end(), std::uint8_t{0}) - (ds_.begin() + second));
            const unsigned centred = length <= 29 ? (320U - 11U * length) / 2U + 1U : 0U;
            append_line(second, Ep1DmdKernel::append_font5_routine, static_cast<std::uint16_t>(0x7800U + centred));
        }
    }
    hint_ = static_cast<std::uint16_t>(hint_ + 2U);
    if (hint_ > 32) {
        hint_ = 1;
    }
}

void Ep1RulesRuntime::frame_timers(ClassicPhysics& physics) {
    // cs:0813 comes just after the gate, cs:06E2..0711, and does not depend on it.
    if (original_ball_cycle_) {
        show_next_hint();
    }
    if (gate_timer_ == 0) {
        return;
    }
    gate_timer_ = static_cast<std::uint8_t>(gate_timer_ - 1U);
    if (gate_timer_ != 0) {
        return;
    }

    // L06ff order: sink reset, lamp, gate control, then gate pixels.
    auto& state = current_state();
    state.sink_count_for_gate = 0;
    constexpr std::string_view handler = "EP1.frame_timers.gate0";
    log_lamp(handler, 61, 1);
    state.gate0_open = 0;
    physics.write_ep1_collision_pixels(gate0_offsets, gate0_pixel_value(state.gate0_open));
}

void Ep1RulesRuntime::frame_counters(ClassicPhysics& physics) {
    // cs:0898..09D6 runs just before the lane RNG at cs:09DC, so sounds requested
    // by last frame's sensors, kickers and flippers start here.
    for (const auto& call : sound_.tick()) {
        play_now(call.ax, call.rate, physics);
    }
    game_state_.skill_lane_rng = static_cast<std::uint8_t>(game_state_.skill_lane_rng + 1U);
    if (game_state_.skill_lane_rng >= 4U) {
        game_state_.skill_lane_rng = 0;
    }
}

void Ep1RulesRuntime::clear_mode() noexcept {
    game_state_.mode_seconds = 0;
    game_state_.mode_frame = 0;
    game_state_.mode = 0;
}

void Ep1RulesRuntime::mode_timer(ClassicPhysics& physics) {
    static_cast<void>(physics);
    constexpr std::string_view handler = "EP1.mode_timer";
    // cs:0A0D: called only while a game runs. cs:3B6E..3C11.
    if (game_state_.game_running == 0U || game_over_ || game_state_.mode_seconds == 0U) {
        return;
    }
    game_state_.mode_frame = wrap_add16(game_state_.mode_frame, 1);
    if (game_state_.mode_frame != 60U) {
        return;
    }
    game_state_.mode_frame = 0;
    --game_state_.mode_seconds;
    if (game_state_.mode_seconds != 0U) {
        game_state_.mode_seconds = std::min<std::uint16_t>(game_state_.mode_seconds, 99U);
        show_mode_countdown(handler);
        return;
    }
    log_lamp(handler, 8, 1);
    if (game_state_.mode == 4U) {
        log_lamp(handler, 20, 1);
        log_lamp(handler, 19, 3);
    }
    if (game_state_.mode == 3U) {
        log_lamp(handler, 48, 2);
    }
    game_state_.mode = 0;
}

// cs:3BA1..3BE1: mode text, then the seconds appended in font8.
void Ep1RulesRuntime::show_mode_countdown(const std::string_view handler) {
    constexpr std::array<std::uint16_t, 5> initial_texts{1657, 1657, 1685, 1714, 1734};
    constexpr std::uint32_t seconds_ds = 0x0ac6;
    const std::uint16_t mode = game_state_.mode;
    std::uint16_t message_ds = 0;
    // Five text pointers exist; the mode words the game writes are 0..4.
    if (mode >= initial_texts.size() ||
        (presentation_enabled_ && !read_ds_word_checked(0x066fU + 2U * mode, message_ds))) {
        unsupported("EP1.mode_timer.mode", mode);
        return;
    }
    if (!presentation_enabled_) {
        message(handler, initial_texts[mode], 1, 0x0140);
        return;
    }
    const auto tens = static_cast<std::uint8_t>(game_state_.mode_seconds / 10U);
    ds_.at(seconds_ds) = tens == 0U ? std::uint8_t{' '} : static_cast<std::uint8_t>('0' + tens);
    ds_.at(seconds_ds + 1U) = static_cast<std::uint8_t>('0' + game_state_.mode_seconds % 10U);
    ds_.at(seconds_ds + 2U) = 0;
    if (begin_message(handler, message_ds, 1, 0x0140)) {
        append_line(seconds_ds, Ep1DmdKernel::append_font8_routine, 0x12c3);
    }
}

bool Ep1RulesRuntime::begin_message(const std::string_view handler, const std::uint32_t ds,
                                    const std::uint16_t ax, const std::int32_t di) {
    const auto serial = presentation_.message_serial;
    message(handler, ds, ax, di);
    return presentation_enabled_ && presentation_.message_serial != serial;
}

void Ep1RulesRuntime::append_line(const std::uint32_t ds, const std::uint16_t routine,
                                  const std::uint16_t di) {
    if (strict_dmd_) {
        bool terminated = false;
        const auto line = live_string(ds, terminated);
        if (!terminated || dmd_.append(line, routine, di) != Ep1DmdRefusal::none) {
            unsupported("EP1.message.append", ds, routine);
            return;
        }
    }
    if (append_text_ref(ds, routine, di) != Ep1TextRefRejection::none) {
        unsupported("EP1.message.append", ds, routine);
    }
}

void Ep1RulesRuntime::write_shared_number(const std::string_view handler, const std::uint32_t value) {
    constexpr std::uint32_t buffer = 0x5875;
    if (!presentation_enabled_) {
        RulesRuntime::log_number_text(handler, value, buffer);
        return;
    }
    std::fill_n(ds_.begin() + buffer, 10, std::uint8_t{0x20});
    write_number_text(handler, buffer, value);
}

void Ep1RulesRuntime::drain(ClassicPhysics& physics) {
    static_cast<void>(physics);
    if (game_state_.mode == 1) {
        // L0a4d..L0a5a: any drained ball ends the jackpot mode. Lamp 8 is untouched.
        clear_mode();
    }
}

void Ep1RulesRuntime::serve_drained(ClassicPhysics& physics) {
    if (!original_ball_cycle_) {
        ball_lost(physics);
        return;
    }
    // L0a72..L0a77: all five slots empty serves in the same frame. The end of the
    // ball waits for serve_delay==1.
    if (!game_over_) {
        physics.serve_ball();
    }
}

void Ep1RulesRuntime::serve_delay(ClassicPhysics& physics, const std::uint8_t remaining) {
    // Audible in both ball cycles; only the original one records the request.
    if (remaining == 2) {
        sound_.queue(5); // cs:0ACD.
    } else if (remaining == 1 && !original_ball_cycle_) {
        sound_.sweep_up(15, 0, 5000); // cs:35B9, which start_ball also runs.
    }
    if (remaining == 2) {
        // cs:0ACD: queue sound 5 when the serve countdown reaches two.
        if (original_ball_cycle_) {
            log_audio("EP1.serve2", 5);
        }
        return;
    }
    if (remaining != 1) {
        return;
    }

    // cs:0ADA..0AF7: lamp 20 then lamp 19, followed by
    // mode_seconds/mode_frame/mode clear.
    if (game_state_.mode == 4) {
        log_lamp("EP1.serve1", 20, 1);
        log_lamp("EP1.serve1", 19, 3);
    }
    clear_mode();
    if (original_ball_cycle_) {
        ball_end(physics);
    }
}

void Ep1RulesRuntime::flipper_lane_change(const std::uint8_t input_bits) {
    const bool left = (input_bits & static_cast<std::uint8_t>(InputBit::left)) != 0;
    const bool right = (input_bits & static_cast<std::uint8_t>(InputBit::right)) != 0;
    if (!left && !right) {
        flip_lane_latch_ = false;
        return;
    }
    if (flip_lane_latch_) {
        return;
    }
    flip_lane_latch_ = true;
    auto& state = current_state();
    const auto previous = state.top_lanes;
    state.top_lanes = {previous[1], previous[2], previous[3], previous[0]};
    constexpr std::string_view handler = "EP1.flipper_lane_change";
    for (std::size_t index = 0; index < state.top_lanes.size(); ++index) {
        log_lamp(handler, static_cast<std::uint32_t>(index + 2U), state.top_lanes[index]);
    }
    if (const auto slot = fa_skill_lamp_slot_for_rotation(game_state_.skill_lane)) {
        log_lamp(handler, *slot, 3);
    }
}

void Ep1RulesRuntime::before_gravity(ClassicPhysics& physics) {
    if (flipper_lane_rotation_enabled_) {
        flipper_lane_change(physics.input().bits);
    }
    if (presentation_enabled_) {
        // EP1 cs:10C2 lamp_update, then cs:10D0 lamp_flash, then scoreDirty.
        update_lamps(0x5a71);
        update_lamp_flash();
    }
    if (score_dirty_) {
        score_dirty_ = false;
        refresh_score("EP1.kicker.score_dirty");
    }
    announce_iq();
    sync_presentation(physics);
}

void Ep1RulesRuntime::after_gravity(ClassicPhysics& physics) {
    if (presentation_enabled_) {
        // EP1 cs:1236 render_frame follows gravityAndScan, so a message started
        // by a sensor in this frame receives its first render tick immediately.
        render_message_frame(physics);
    }
    sync_presentation(physics);
}

std::uint32_t Ep1RulesRuntime::score(const std::size_t player) const noexcept {
    return player < players_.size() ? players_[player].score : 0;
}

const Ep1PlayerState& Ep1RulesRuntime::player_state(const std::size_t player) const {
    return players_.at(player);
}

void Ep1RulesRuntime::add_score(const std::uint32_t points) noexcept {
    // The original score operation is a wrapping 32-bit add.
    current_state().score += points;
    if (presentation_enabled_) {
        presentation_.scores[current_player_] = current_state().score;
    }
}

void Ep1RulesRuntime::refresh_score(const std::string_view handler) {
    ++score_refreshes_;
    emit(RuleEventKind::score_refresh, handler, current_state().score,
         static_cast<std::uint32_t>(score_refreshes_));
}

void Ep1RulesRuntime::award_score(const std::uint32_t points, const std::string_view handler,
                                  const bool refresh) {
    add_score(points);
    if (refresh) {
        refresh_score(handler);
    } else {
        score_dirty_ = true;
    }
}

void Ep1RulesRuntime::unsupported(const std::string_view handler, const std::uint32_t value,
                                  const std::uint32_t detail) {
    if (unsupported_reported_.emplace(handler, value).second) {
        log_unsupported(handler, value, detail);
    }
}

RightSinkCapabilities Ep1RulesRuntime::right_sink_capabilities() const noexcept {
    RightSinkCapabilities result;
    if (!presentation_enabled_ || current_state().kicker_lit != 1) {
        return result;
    }
    result.effect9 = message_effect_supported(9);
    constexpr std::uint32_t message_ds = 2455;
    constexpr std::uint32_t number_buffer = 2471;
    constexpr std::size_t candidate_size = 64;
    if (ds_.size() < message_ds + candidate_size || ds_.size() <= 0x09b3U) {
        return result;
    }

    // Evaluate the exact post-award message without mutating live DS state.
    std::array<std::uint8_t, candidate_size> candidate{};
    std::copy_n(ds_.begin() + message_ds, candidate.size(), candidate.begin());
    for (std::uint32_t address = 0x09aaU; address <= 0x09afU; ++address) {
        candidate[address - message_ds] = 0x20;
    }
    result.number_text = format_number_text_bytes(candidate, number_buffer - message_ds,
                                                  current_state().bumper_value + 30000U);
    result.message = result.number_text &&
                     validate_message_text(message_string_info(candidate), 9) == MessageTextRejection::none;
    if (strict_dmd_ && result.message) {
        auto trial = dmd_;
        const std::span<const std::uint8_t> text(candidate.data(), message_string_info(candidate).size);
        result.message = trial.start(text, 9, 320) == Ep1DmdRefusal::none;
    }
    return result;
}

void Ep1RulesRuntime::write_number_text(const std::string_view handler, const std::uint32_t buffer,
                                        const std::uint32_t value) {
    if (!format_number_text_bytes(ds_, buffer, value)) {
        throw std::out_of_range("EP1 number_text buffer is out of range");
    }
    RulesRuntime::log_number_text(handler, value, buffer);
}

void Ep1RulesRuntime::log_audio(const std::string_view handler, const std::uint32_t id,
                                const std::uint32_t rate) {
    RulesRuntime::log_audio(handler, id, rate);
    if (rate == 0) {
        sound_.queue(static_cast<std::uint16_t>(id));
    } else {
        sound_.play_once(static_cast<std::uint16_t>(id), static_cast<std::uint16_t>(rate));
    }
    if (presentation_enabled_) {
        presentation_.audio_events.push_back({RuleEventKind::audio, handler, id, rate, 0});
    }
}

void Ep1RulesRuntime::log_audio_rate(const std::string_view handler, const std::uint32_t rate) {
    RulesRuntime::log_audio_rate(handler, rate);
    if (presentation_enabled_) {
        presentation_.audio_events.push_back({RuleEventKind::audio_rate, handler, rate, 0, 0});
    }
}

void Ep1RulesRuntime::log_audio_sweep(const std::string_view handler, const SweepDirection direction,
                                      const std::uint32_t step_id,
                                      const std::uint32_t end_id, const std::uint32_t rate) {
    RulesRuntime::log_audio_sweep(handler, step_id, end_id, rate);
    if (direction == SweepDirection::up) {
        sound_.sweep_up(static_cast<std::uint16_t>(step_id), static_cast<std::uint16_t>(end_id),
                        static_cast<std::uint16_t>(rate));
    } else if (direction == SweepDirection::down) {
        sound_.sweep_down(static_cast<std::uint16_t>(step_id), static_cast<std::uint16_t>(rate));
    } else {
        sound_.activation(static_cast<std::uint16_t>(rate)); // Its sound 18 is fixed.
    }
    if (presentation_enabled_) {
        presentation_.audio_events.push_back({RuleEventKind::audio_sweep, handler, step_id, end_id, rate});
    }
}

void Ep1RulesRuntime::play_now(const std::uint16_t ax, const std::uint16_t rate,
                               const ClassicPhysics& physics) {
    // cs:01F6..0215: AH's high nibble, else slot 0's unsigned x / 20, capped at 15.
    unsigned pan = ax >> 12U;
    if (pan == 0) {
        pan = std::min((bits16(physics.balls()[0].x) / 20U) & 0xffU, 15U);
    }
    if (!sound_on_) {
        return; // cs:0153.
    }
    play_sound({static_cast<std::uint8_t>(ax & 0xffU), static_cast<std::uint8_t>(pan), rate});
}

void Ep1RulesRuntime::log_effect_sound(const std::string_view handler, const std::uint16_t ax,
                                       const ClassicPhysics& physics) {
    RulesRuntime::log_audio(handler, ax);
    presentation_.audio_events.push_back({RuleEventKind::audio, handler, ax, 0, 0});
    play_now(ax, sound_.rate(), physics);
}

void Ep1RulesRuntime::flipper_leaves_rest(const bool left) {
    sound_.queue_without_delay(left ? 0x1004U : 0xf004U); // cs:3D1F, cs:3DBD.
}

void Ep1RulesRuntime::plunger_released(ClassicPhysics& physics) {
    if (!original_ball_cycle_) {
        sound_.queue(0xf006U); // cs:0BB4.
        return;
    }
    // cs:0B90..0C46, on every launch. cs:4470 gives the gate the state of the player who
    // launches; nothing else on the table follows a change of player.
    manual_scroll_ = 0;
    hint_ = 0;
    message("EP1.launch", 0x0323, 1, 0x12c0);
    physics.write_ep1_collision_pixels(gate0_offsets, gate0_pixel_value(current_state().gate0_open));
    sound_.queue(0xf006U);
    redraw_status_panel();
    if (palette_dim_passes_ != 0) {
        // The bonus counters live until the next ball leaves, not until they are paid.
        clear_bonus_counters();
        palette_dim_passes_ = 0;
        if (presentation_enabled_) {
            presentation_.palette_dim_passes = 0;
            presentation_.palette_rise_passes.reset(); // The full palette, for the first time.
            dmd_.set_grey(static_cast<std::uint8_t>(ds_[0x0dc0U + 255U * 3U] >> 2U));
        }
    }
}

void Ep1RulesRuntime::tilt_started() {
    if (!original_ball_cycle_) {
        return;
    }
    // cs:0E72..0E7F: only the seconds stop, the mode itself waits for the ball end.
    message("EP1.tilt", 0x0a3b, 0x0102, 0xc800);
    game_state_.mode_seconds = 0;
}

void Ep1RulesRuntime::wall_contact(const std::size_t hits, const std::int16_t vy) {
    // cs:18CC..18E2: a fast upward ball hitting with exactly nine probes.
    if (hits == 9U && vy < -500 && sound_.queue_empty()) {
        sound_.queue(3);
    }
}

void Ep1RulesRuntime::log_lamp(const std::string_view handler, const std::uint32_t slot,
                               const std::uint32_t state) {
    RulesRuntime::log_lamp(handler, slot, state);
    present_lamp(slot, state, handler);
}

void Ep1RulesRuntime::present_lamp(const std::uint32_t slot, const std::uint32_t state,
                                   const std::string_view handler) {
    if (!presentation_enabled_) {
        return;
    }
    if (slot >= Ep1PresentationData::lamp_count || state > 6) {
        throw std::out_of_range("EP1 presentation lamp slot/state is out of range");
    }
    ds_.at(0x5a72U + slot) = static_cast<std::uint8_t>(state);
    presentation_.lamp_states.at(slot) = static_cast<std::uint8_t>(state);
    if (!handler.empty()) {
        presentation_.lamp_writes.push_back({handler, slot, static_cast<std::uint8_t>(state)});
    }
}

bool Ep1RulesRuntime::read_ds_word_checked(const std::uint32_t address,
                                           std::uint16_t& value) const noexcept {
    if (address > ds_.size() || ds_.size() - address < 2U) {
        return false;
    }
    value = static_cast<std::uint16_t>(ds_[address] |
                                      (static_cast<std::uint16_t>(ds_[address + 1U]) << 8U));
    return true;
}

std::uint16_t Ep1RulesRuntime::ds_u16(const std::uint32_t address) const noexcept {
    if (static_cast<std::size_t>(address) + 1U >= ds_.size()) {
        return 0;
    }
    return static_cast<std::uint16_t>(ds_[address] |
                                     (static_cast<std::uint16_t>(ds_[address + 1U]) << 8U));
}

void Ep1RulesRuntime::set_ds_u16(const std::uint32_t address, const std::uint16_t value) noexcept {
    if (static_cast<std::size_t>(address) + 1U >= ds_.size()) {
        return;
    }
    ds_[address] = static_cast<std::uint8_t>(value & 0xffU);
    ds_[address + 1U] = static_cast<std::uint8_t>(value >> 8U);
}

std::vector<std::uint8_t> Ep1RulesRuntime::live_string(const std::uint32_t ds,
                                                        bool& terminated) const {
    if (ds >= ds_.size()) {
        terminated = false;
        return {};
    }
    const auto info = message_string_info(
        std::span<const std::uint8_t>(ds_.data() + ds, ds_.size() - ds));
    terminated = info.terminated;
    return std::vector<std::uint8_t>(ds_.begin() + ds, ds_.begin() + ds + info.size);
}

void Ep1RulesRuntime::patch_message_digit(const std::uint32_t ds, const std::uint8_t digit) {
    if (!presentation_enabled_) {
        return;
    }
    if (ds >= ds_.size() || digit > 9) {
        throw std::out_of_range("EP1 live message digit patch is out of range");
    }
    ds_[ds] = static_cast<std::uint8_t>('0' + digit);
    if (presentation_.message && presentation_.message->ds_offset == ds) {
        bool terminated = false;
        auto bytes = live_string(ds, terminated);
        if (terminated) {
            presentation_.message->bytes = std::move(bytes);
        }
    }
}

bool Ep1RulesRuntime::message_effect_supported(const std::uint8_t effect) const noexcept {
    return strict_dmd_ ? Ep1DmdKernel::supported_effect(effect)
                       : supported_message_effect(effect, presentation_data_.message_effects[effect]);
}

bool Ep1RulesRuntime::message_text_supported(const std::uint32_t ds, const std::uint16_t ax,
                                             const std::uint16_t di) const {
    if (!presentation_enabled_) {
        return true;
    }
    const auto effect = static_cast<std::uint8_t>(ax & 0xffU);
    if (!message_effect_supported(effect)) {
        return false;
    }
    bool terminated = false;
    const auto bytes = live_string(ds, terminated);
    if (strict_dmd_) {
        auto trial = dmd_;
        return terminated && trial.start(bytes, ax, di) == Ep1DmdRefusal::none;
    }
    return validate_message_text(MessageStringInfo{bytes.size(), terminated}, ax) ==
           MessageTextRejection::none;
}

void Ep1RulesRuntime::present_message(const std::uint32_t ds, const std::uint16_t ax,
                                      const std::int32_t di) {
    if (!presentation_enabled_) {
        return;
    }
    if (ds >= ds_.size()) {
        throw std::out_of_range("EP1 message DS offset is out of range");
    }
    const auto exe_offset = checked_exe_offset(presentation_data_.data_segment_file_offset, ds);
    if (!exe_offset) {
        unsupported("EP1.message.address", ds);
        return;
    }
    const auto effect = static_cast<std::uint8_t>(ax & 0xffU);
    const auto& timing = presentation_data_.message_effects[effect];
    // Effect 1 keeps the static dot list/timeout. Effect 9 uses separately
    // reconstructed counter/dot animation with timing scanned from EP1; that
    // animation is not validated by the scan. All other effects stay rejected.
    // The strict kernel instead implements its supported effects on its raw list.
    if (!message_effect_supported(effect)) {
        unsupported("EP1.message.effect", effect, ds);
        return;
    }

    bool terminated = false;
    auto bytes = live_string(ds, terminated);
    switch (validate_message_text(MessageStringInfo{bytes.size(), terminated}, ax)) {
        case MessageTextRejection::none:
            break;
        case MessageTextRejection::unterminated:
            unsupported("EP1.message.unterminated", ds, static_cast<std::uint32_t>(bytes.size()));
            return;
        case MessageTextRejection::length:
            unsupported("EP1.message.length", ds, static_cast<std::uint32_t>(bytes.size()));
            return;
        case MessageTextRejection::width:
            unsupported("EP1.message.width", ds, static_cast<std::uint32_t>(bytes.size()));
            return;
        case MessageTextRejection::font:
            // Rejection leaves the previous message and serial untouched.
            unsupported("EP1.message.font", static_cast<std::uint8_t>(ax >> 8U), ds);
            return;
    }

    if (strict_dmd_) {
        const auto refusal = dmd_.start(bytes, ax, static_cast<std::uint16_t>(di));
        if (refusal != Ep1DmdRefusal::none) {
            unsupported("EP1.message.strict_dmd", ds, static_cast<std::uint32_t>(refusal));
            return;
        }
    }

    // All rejection paths above preserve the previous message and its text history.
    // An accepted replacement starts a new serial with no lines from the old list.
    presentation_.texts.clear();
    ++presentation_.message_serial;
    presentation_.message_render_frames = 0;
    presentation_.message_counter = 1;
    presentation_.message_effect = effect;
    set_ds_u16(0x0b3d, 1);
    ds_[0x0b3a] = effect;
    set_ds_u16(0x0b3b, 0);

    MessageRef ref;
    ref.exe_offset = *exe_offset;
    ref.ds_offset = ds;
    ref.mode_word = ax;
    ref.mode = effect;
    ref.position = di;
    ref.bytes = std::move(bytes);
    ref.serial = static_cast<std::int64_t>(presentation_.message_serial);
    ref.render_frames = 0;
    ref.counter = 1;
    ref.effect_support = strict_dmd_ || effect == 9 ? MessageEffectSupport::animated
                                                    : MessageEffectSupport::static_only;
    const std::int32_t end = timing.fade_frames != 0
                                 ? static_cast<std::int32_t>(timing.end_count) + timing.fade_frames - 1
                                 : static_cast<std::int32_t>(timing.end_count) + 1;
    ref.frames_remaining = strict_dmd_ ? dmd_.frames_remaining() : std::max(0, end - ref.counter);
    presentation_.message = std::move(ref);
}

void Ep1RulesRuntime::message(const std::string_view handler, const std::uint32_t ds,
                              const std::uint16_t ax, const std::int32_t di) {
    RulesRuntime::log_message(handler, ds, ax);
    present_message(ds, ax, di);
}

void Ep1RulesRuntime::show_message(const std::uint32_t ds, const std::uint16_t ax,
                                   const std::int32_t di) {
    present_message(ds, ax, di);
}

void Ep1RulesRuntime::append_message_text(const std::uint32_t ds, const std::uint16_t routine,
                                          const std::uint16_t di) {
    bool terminated = false;
    const auto bytes = live_string(ds, terminated);
    if (!strict_dmd_ || !terminated || dmd_.append(bytes, routine, di) != Ep1DmdRefusal::none ||
        append_text_ref(ds, routine, di) != Ep1TextRefRejection::none) {
        throw std::logic_error("EP1 strict DMD append was not preflighted");
    }
}

Ep1TextRefRejection Ep1RulesRuntime::append_text_ref(const std::uint32_t ds,
                                                      const std::uint32_t routine,
                                                      const std::int32_t position) {
    if (!presentation_enabled_) {
        return Ep1TextRefRejection::no_presentation;
    }
    if (!presentation_.message || presentation_.message_counter == 0 ||
        ds_u16(0x0b3d) == 0) {
        return Ep1TextRefRejection::no_active_message;
    }
    if (routine != 0x5926U && routine != 0x59acU) {
        return Ep1TextRefRejection::invalid_routine;
    }
    // DI is a 16-bit input to the original append routines.
    if (position < 0 || position > 0xffff) {
        return Ep1TextRefRejection::invalid_position;
    }
    if (presentation_.texts.size() >= port_max_text_refs) {
        return Ep1TextRefRejection::list_capacity;
    }

    const auto& message = *presentation_.message;
    constexpr auto signed_max = std::numeric_limits<std::int64_t>::max();
    const auto live_counter = ds_u16(0x0b3d);
    if (message.serial < 0 || message.render_frames < 0 ||
        message.counter != presentation_.message_counter ||
        live_counter != presentation_.message_counter ||
        presentation_.message_serial > static_cast<std::uint64_t>(signed_max) ||
        presentation_.message_render_frames >= static_cast<std::uint64_t>(signed_max) ||
        message.serial != static_cast<std::int64_t>(presentation_.message_serial) ||
        message.render_frames != static_cast<std::int64_t>(presentation_.message_render_frames)) {
        return Ep1TextRefRejection::invalid_timeline;
    }

    const auto exe_offset = checked_exe_offset(presentation_data_.data_segment_file_offset, ds);
    if (ds >= ds_.size() || !exe_offset) {
        return Ep1TextRefRejection::invalid_address;
    }
    bool terminated = false;
    auto bytes = live_string(ds, terminated);
    // live_string's 64-byte scan is an explicit port safety bound, not an
    // original append-routine limit. Empty terminated strings remain valid calls.
    if (!terminated) {
        return Ep1TextRefRejection::invalid_string;
    }

    TextRef ref;
    ref.exe_offset = *exe_offset;
    ref.ds_offset = ds;
    ref.position = position;
    ref.routine = routine;
    ref.bytes = std::move(bytes);
    ref.message_serial = message.serial;
    // First eligible ordinal, not the call-time count: the current shown frame
    // remains unchanged and the next rules render tick makes this line eligible.
    ref.after_renders = message.render_frames + 1;
    presentation_.texts.push_back(std::move(ref));
    return Ep1TextRefRejection::none;
}

void Ep1RulesRuntime::reset_presentation() {
    if (presentation_data_.data_segment.size() != Ep1PresentationData::data_segment_size ||
        !presentation_data_.lamp_order_valid || presentation_data_.lamp_phase_limit == 0 ||
        presentation_data_.data_segment[0x5a72 + Ep1PresentationData::lamp_count] != 0xff) {
        throw std::invalid_argument("Invalid synthetic/real EP1 presentation data");
    }
    for (std::size_t phase = 1; phase <= presentation_data_.lamp_phase_limit; ++phase) {
        const auto slot = presentation_data_.lamp_order[phase];
        if (slot == 0 || slot > Ep1PresentationData::lamp_count) {
            throw std::invalid_argument("Invalid EP1 lamp order slot");
        }
    }
    if (strict_dmd_ && !presentation_data_.dmd_kernel_data) {
        throw std::runtime_error("EP1 strict DMD data does not decode from this executable (--legacy-dmd avoids it)");
    }
    ds_ = presentation_data_.data_segment;
    // The EXE's four blocks (table DS 0x6571) equal its live one at the start of a game.
    for (auto& block : player_blocks_) {
        std::copy_n(ds_.begin() + player_block_address, block.size(), block.begin());
    }
    presentation_ = PresentationState{};
    if (strict_dmd_) {
        dmd_ = Ep1DmdKernel(*presentation_data_.dmd_kernel_data);
        publish_strict_dmd();
    }
    for (std::size_t player = 0; player < players_.size(); ++player) {
        presentation_.scores[player] = players_[player].score;
    }
    presentation_.current_player = current_player_;
    presentation_.ball_number = 1;
    presentation_.game_over = game_over_;
    presentation_.lamp_states.assign(ds_.begin() + 0x5a72,
                                     ds_.begin() + 0x5a72 + Ep1PresentationData::lamp_count);
    presentation_.lamp_sprites.assign(Ep1PresentationData::lamp_count, std::uint8_t{0});
    presentation_.lamps.assign(Ep1PresentationData::lamp_count, false);
    presentation_.lamp_phase = ds_[0x5a71];
    presentation_.message_counter = ds_u16(0x0b3d);
    presentation_.message_effect = ds_[0x0b3a];
}

void Ep1RulesRuntime::sync_presentation(const ClassicPhysics& physics) {
    if (!presentation_enabled_) {
        return;
    }
    for (std::size_t player = 0; player < players_.size(); ++player) {
        presentation_.scores[player] = players_[player].score;
    }
    presentation_.current_player = current_player_;
    presentation_.player_count = options_.players;
    presentation_.ball_number = ball_number();
    presentation_.tilted = physics.tilted();
    presentation_.game_over = game_over_;
    presentation_.lamp_phase = ds_[0x5a71];
    std::copy_n(ds_.begin() + 0x5a72, Ep1PresentationData::lamp_count,
                presentation_.lamp_states.begin());
    for (std::size_t slot = 0; slot < presentation_.lamp_sprites.size(); ++slot) {
        presentation_.lamps[slot] = presentation_.lamp_sprites[slot] == 1;
    }
    presentation_.message_counter = ds_u16(0x0b3d);
    presentation_.message_effect = ds_[0x0b3a];
    if (presentation_.message_counter == 0) {
        clear_message();
    }
    if (presentation_.message) {
        auto& ref = *presentation_.message;
        bool terminated = false;
        auto bytes = live_string(ref.ds_offset, terminated);
        if (terminated) {
            ref.bytes = std::move(bytes);
        }
        ref.counter = presentation_.message_counter;
        ref.render_frames = static_cast<std::int64_t>(presentation_.message_render_frames);
        ref.serial = static_cast<std::int64_t>(presentation_.message_serial);
        ref.mode = presentation_.message_effect;
        const auto& timing = presentation_data_.message_effects[ref.mode];
        if (strict_dmd_) {
            ref.frames_remaining = dmd_.frames_remaining();
        } else if (timing.decoded && timing.end_count != 0) {
            const std::int32_t end = timing.fade_frames != 0
                                         ? static_cast<std::int32_t>(timing.end_count) + timing.fade_frames - 1
                                         : static_cast<std::int32_t>(timing.end_count) + 1;
            ref.frames_remaining = std::max(0, end - ref.counter);
        } else {
            ref.frames_remaining = -1;
            ref.effect_support = MessageEffectSupport::unsupported;
        }
    }
}

void Ep1RulesRuntime::update_lamps(const std::uint32_t phase_address) {
    ++presentation_.lamp_update_serial;
    presentation_.lamp_draws.clear();
    const auto settle = [&](const std::size_t slot, const std::uint8_t state) {
        ds_.at(phase_address + 1U + slot) = state;
    };
    const auto state_at = [&](const std::size_t relative) -> std::uint8_t {
        return ds_.at(phase_address + relative);
    };
    const auto drew = [this](const std::size_t slot, const std::uint8_t sprite) {
        if (slot >= presentation_.lamp_sprites.size()) {
            return;
        }
        presentation_.lamp_sprites[slot] = sprite;
        presentation_.lamps[slot] = sprite == 1;
        presentation_.lamp_draws.push_back(
            {static_cast<std::uint8_t>(slot), sprite});
    };

    // Exactly three visits. Pending one-shot draws are searched from slot zero
    // on every visit before the EXE phase/order table is consulted.
    for (unsigned visit = 0; visit < 3; ++visit) {
        std::size_t relative = 1;
        std::size_t cx = 1;
        bool found = false;
        while (cx <= 256) {
            const auto state = state_at(relative);
            if (state == 0xff) {
                break;
            }
            if (state == 1 || state == 2) {
                found = true;
                break;
            }
            ++cx;
            ++relative;
        }
        if (!found) {
            const auto phase = ds_[phase_address];
            const auto selected = presentation_data_.lamp_order[phase];
            const auto next = static_cast<std::uint8_t>(phase + 1U);
            ds_[phase_address] = next;
            if (next > presentation_data_.lamp_phase_limit) {
                ds_[phase_address] = 1;
                continue;
            }
            relative = selected;
            cx = selected;
        }
        const std::size_t slot = cx - 1U;
        const auto state = state_at(relative);
        if (state > 4) {
            if (state == 0xff) {
                ds_[phase_address] = 1;
            }
            continue;
        }
        if (slot >= Ep1PresentationData::lamp_count) {
            throw std::runtime_error("EP1 lamp update selected a slot beyond the sentinel");
        }
        switch (state) {
            case 0:
                continue;
            case 1:
                settle(slot, 5);
                drew(slot, 1);
                break;
            case 2:
                settle(slot, 6);
                drew(slot, 2);
                break;
            case 3:
                settle(slot, 4);
                drew(slot, 1);
                break;
            case 4:
                settle(slot, 3);
                drew(slot, 2);
                break;
            default:
                break;
        }
    }
    std::copy_n(ds_.begin() + 0x5a72, Ep1PresentationData::lamp_count,
                presentation_.lamp_states.begin());
}

void Ep1RulesRuntime::update_lamp_flash() {
    if (lamp_flash_slot_ == 0) {
        return;
    }
    if (lamp_flash_frames_ != 0) {
        --lamp_flash_frames_;
        return;
    }
    present_lamp(static_cast<std::uint32_t>(lamp_flash_slot_ - 1U), 1, "EP1.lamp_flash");
    lamp_flash_slot_ = 0;
}

void Ep1RulesRuntime::publish_strict_dmd() {
    const auto& shown = dmd_.shown();
    presentation_.strict_dmd = StrictDmdFrame{shown.dots, shown.grey, shown.visible};
}

void Ep1RulesRuntime::clear_message() {
    presentation_.message_counter = 0;
    presentation_.message.reset();
    presentation_.texts.clear();
    if (strict_dmd_ && (dmd_.running() || dmd_.shown().visible)) {
        dmd_.stop();
        publish_strict_dmd();
    }
}

void Ep1RulesRuntime::render_strict_message_frame(const ClassicPhysics& physics) {
    const auto tick = dmd_.tick();
    presentation_.message_counter = dmd_.counter();
    set_ds_u16(0x0b3d, dmd_.counter());
    set_ds_u16(0x0b3b, dmd_.step());
    if (tick.sound_ax) {
        log_effect_sound(dmd_.effect() == 1   ? "EP1.render_frame.effect1"
                         : dmd_.effect() == 8 ? "EP1.render_frame.effect8"
                         : dmd_.effect() == 9 ? "EP1.render_frame.effect9"
                                              : "EP1.render_frame.effect11",
                         *tick.sound_ax, physics);
    }
    if (tick.expired || !dmd_.running()) {
        clear_message();
    } else {
        auto& ref = *presentation_.message;
        ref.counter = presentation_.message_counter;
        ref.render_frames = static_cast<std::int64_t>(presentation_.message_render_frames);
        ref.frames_remaining = dmd_.frames_remaining();
    }
    publish_strict_dmd();
}

void Ep1RulesRuntime::render_message_frame(const ClassicPhysics& physics) {
    ++presentation_.message_render_frames;
    // A sensor/time writer may clear live DS after before_gravity synchronized the
    // cached state. Honor that expiry before any cached counter write can resurrect it.
    if (ds_u16(0x0b3d) == 0) {
        clear_message();
        return;
    }
    if (!presentation_.message || presentation_.message_counter == 0) {
        return;
    }
    if (strict_dmd_) {
        render_strict_message_frame(physics);
        return;
    }
    const auto effect = presentation_.message_effect;
    const auto& timing = presentation_data_.message_effects[effect];
    if (!timing.decoded || timing.end_count == 0) {
        unsupported("EP1.message.effect", effect, presentation_.message->ds_offset);
        presentation_.message.reset();
        presentation_.texts.clear();
        presentation_.message_counter = 0;
        set_ds_u16(0x0b3d, 0);
        return;
    }
    std::uint32_t counter = (static_cast<std::uint32_t>(presentation_.message_counter) + 1U) & 0xffffU;
    const bool done = timing.fade_frames != 0
                          ? counter >= static_cast<std::uint32_t>(timing.end_count) + timing.fade_frames - 1U
                          : counter > timing.end_count;
    if (done) {
        counter = 0xffffU;
    }
    presentation_.message_counter = static_cast<std::uint16_t>(counter == 0xffffU ? 0U : counter);
    set_ds_u16(0x0b3d, presentation_.message_counter);
    if (effect == 9 && presentation_.message_counter == 105) {
        log_effect_sound("EP1.render_frame.effect9", 14, physics);
    }
    if (presentation_.message_counter == 0) {
        presentation_.message.reset();
        presentation_.texts.clear();
        return;
    }
    auto& ref = *presentation_.message;
    ref.counter = presentation_.message_counter;
    ref.render_frames = static_cast<std::int64_t>(presentation_.message_render_frames);
    const std::int32_t end = timing.fade_frames != 0
                                 ? static_cast<std::int32_t>(timing.end_count) + timing.fade_frames - 1
                                 : static_cast<std::int32_t>(timing.end_count) + 1;
    ref.frames_remaining = std::max(0, end - ref.counter);
}

void Ep1RulesRuntime::hold_ball(SensorContext& context) noexcept {
    context.writeback = 1;
    context.vx = 0;
    context.vy = 0;
    context.lockout = 1;
}

void Ep1RulesRuntime::ramp_enter(SensorContext& context) {
    context.layer = 1;
    context.physics->set_extra_gravity(13);
    context.lockout = 1;
}

void Ep1RulesRuntime::ramp_exit(SensorContext& context) {
    if (context.layer != 1) {
        return;
    }
    context.physics->set_extra_gravity(0);
    context.layer = 0;
    context.lockout = 1;
    if (bits16(context.y) >= 200) {
        context.writeback = 1;
        context.vx = 0;
        context.vy = 0;
    }
}

bool Ep1RulesRuntime::drop_target_completing(const std::size_t target_index) const noexcept {
    const auto& state = current_state();
    if (target_index >= state.drop_targets.size() || state.drop_targets[target_index] == 1U) {
        return false;
    }
    for (std::size_t index = 0; index < state.drop_targets.size(); ++index) {
        if (index != target_index && state.drop_targets[index] == 0U) {
            return false;
        }
    }
    return true;
}

void Ep1RulesRuntime::drop_targets_base(SensorContext& context, const std::size_t target_index) {
    constexpr std::string_view handler = "EP1.drop_targets";
    auto& state = current_state();
    if (target_index >= state.drop_targets.size()) {
        throw std::out_of_range("EP1 drop-target index is out of range");
    }
    if (state.drop_targets[target_index] == 1) {
        context.lockout = 1;
        return;
    }

    log_lamp(handler, static_cast<std::uint32_t>(29U + target_index), 2);
    log_lamp(handler, static_cast<std::uint32_t>(26U + target_index), 2);
    state.drop_targets[target_index] = 1;

    const bool complete = std::all_of(state.drop_targets.begin(), state.drop_targets.end(),
                                      [](const std::uint8_t value) { return value != 0; });
    if (complete) {
        for (std::size_t index = 0; index < state.drop_targets.size(); ++index) {
            state.drop_targets[index] = 0;
            log_lamp(handler, static_cast<std::uint32_t>(29U + index), 1);
            log_lamp(handler, static_cast<std::uint32_t>(26U + index), 3);
        }
        add_score(1000000);
        state.target_bank_count = static_cast<std::uint16_t>(state.target_bank_count + 1U);
        const auto rate_count = std::min<std::uint32_t>(state.target_bank_count, 30U);
        log_audio_sweep(handler, SweepDirection::down, 9, 0, 3000U + rate_count * 1000U);
        state.req_activate = static_cast<std::uint8_t>(state.req_activate | 1U);
        state.req_ai = static_cast<std::uint8_t>(state.req_ai | 8U);
        // L214b..L2185: exactly armed==1 clears armed before the level test.
        // Old level>=7 stops here; new level>=7 resets step/test lamps but has
        // no physical lamp or AL=8 hint. Common refresh/sound follows below.
        if (state.phys_armed == 1U) {
            state.phys_armed = 0;
            if (state.phys_level < 7U) {
                state.phys_level = wrap_add16(state.phys_level, 1);
                state.test_step = 0;
                for (std::uint32_t lamp = 13; lamp <= 17; ++lamp) {
                    log_lamp(handler, lamp, 1);
                }
                if (state.phys_level < 7U) {
                    log_lamp(handler, 40U + state.phys_level, 3);
                    message(handler, 881, 8, 3840);
                }
            }
        }
    } else {
        // A non-completing hit takes the 10,000 path. A hit that completes the
        // bank never receives both awards in one dispatch.
        add_score(10000);
    }

    refresh_score(handler);
    log_audio(handler, 1);
    context.lockout = 15;
}

Ep1RulesRuntime::RightHolePlan Ep1RulesRuntime::right_hole_plan() const {
    const auto& state = current_state();
    const std::uint16_t level = state.phys_level;
    if (level == 0U) {
        return {RightHoleAction::level_zero, 1484U, 0U};
    }
    if (state.phys_complete == 1U) {
        return {RightHoleAction::complete, 2055U, level};
    }
    if (state.phys_armed != 0U) {
        return {RightHoleAction::armed, 1458U, level};
    }

    RightHolePlan plan;
    plan.detail = level;
    switch (level) {
        case 2U:
        case 4U:
        case 6U:
            plan.action = RightHoleAction::ordinary;
            break;
        case 3U:
        case 5U:
            plan.action = RightHoleAction::two_ball;
            break;
        case 7U:
            plan.action = RightHoleAction::three_ball;
            break;
        default:
            plan.action = RightHoleAction::invalid_state;
            return plan;
    }

    if (!presentation_enabled_) {
        // Initial-DS diagnostic constants only; this is not live-table validation.
        constexpr std::array<std::uint16_t, 6> initial_texts{1765, 1784, 1804, 1823, 1843, 1858};
        plan.message_ds = initial_texts[level - 2U];
        return plan;
    }
    const std::uint32_t pointer_address = 0x06d9U + 2U * (level - 2U);
    std::uint16_t message_ds = 0;
    if (!read_ds_word_checked(pointer_address, message_ds)) {
        return {RightHoleAction::invalid_message, 0U, pointer_address};
    }
    if (!message_text_supported(message_ds, 0x0101U, 3200U)) {
        return {RightHoleAction::invalid_message, message_ds, pointer_address};
    }
    plan.message_ds = message_ds;
    return plan;
}

// cs:29C7..2A2A and cs:2A39..2A93. The stores target fixed slots, whichever ball is
// in the hole, and leave sub-pixel accumulators and layers alone.
void Ep1RulesRuntime::start_two_ball(ClassicPhysics& physics) {
    auto first = physics.balls()[0];
    first.active = 1;
    first.x = 284;
    first.y = 318;
    first.vx = 0;
    first.vy = -400;
    physics.set_ball(0, first);
    auto second = physics.balls()[1];
    second.active = 1;
    second.x = 284;
    second.y = 336;
    second.vx = 0;
    second.vy = -380;
    physics.set_ball(1, second);
}

void Ep1RulesRuntime::start_three_ball(ClassicPhysics& physics) {
    auto first = physics.balls()[0];
    first.active = 1;
    first.x = 239;
    first.y = 236;
    physics.set_ball(0, first); // Its velocity is not written.
    auto second = physics.balls()[1];
    second.active = 1;
    second.x = 284;
    second.y = 336;
    second.vx = 0;
    second.vy = -400;
    physics.set_ball(1, second);
    auto third = physics.balls()[2];
    third.active = 1;
    third.x = 178;
    third.y = 150;
    third.vx = 0;
    third.vy = 0;
    physics.set_ball(2, third);
}

void Ep1RulesRuntime::start_mode(const std::uint16_t mode) noexcept {
    game_state_.mode_seconds = 30;
    game_state_.mode_frame = 0;
    game_state_.mode = mode;
}

bool Ep1RulesRuntime::right_hole(SensorContext& context) {
    constexpr std::string_view handler = "EP1.F8.right_hole";
    auto& state = current_state();
    if (right_hole_timer_ == 0U) {
        state.req_database = static_cast<std::uint8_t>(state.req_database | 1U);
        bonus_phys_holes_ = wrap_add16(bonus_phys_holes_, 1);
        log_audio(handler, 11);
        right_hole_count_ = static_cast<std::uint8_t>(right_hole_count_ + 1U);
        right_hole_timer_ = 50;
        log_lamp(handler, 55, 2);
    }

    while (true) {
        right_hole_timer_ = static_cast<std::uint8_t>(right_hole_timer_ - 1U);
        if (right_hole_timer_ == 45U) {
            const auto plan = right_hole_plan();
            switch (plan.action) {
                case RightHoleAction::level_zero:
                    state.phys_armed = 1;
                    log_lamp(handler, 10, 3);
                    state.phys_level = 1;
                    state.test_step = 0;
                    for (std::uint32_t lamp = 13; lamp <= 17; ++lamp) {
                        log_lamp(handler, lamp, 1);
                    }
                    message(handler, 1484, 9, 640);
                    log_audio(handler, 10);
                    break;
                case RightHoleAction::complete:
                    log_audio_sweep(handler, SweepDirection::down, 7, 0, 9000);
                    message(handler, 2055, 3, 3200);
                    break;
                case RightHoleAction::armed:
                    log_audio_sweep(handler, SweepDirection::down, 7, 0, 9000);
                    message(handler, 1458, 8, 3200);
                    break;
                case RightHoleAction::ordinary:
                case RightHoleAction::two_ball:
                case RightHoleAction::three_ball:
                    log_audio_sweep(handler, SweepDirection::down, 7, 0, 9000);
                    state.phys_armed = 1;
                    log_lamp(handler, 40U + state.phys_level, 2);
                    message(handler, plan.message_ds, 0x0101U, 3200);
                    add_score(5000000U);
                    refresh_score(handler);
                    if (plan.action == RightHoleAction::two_ball) {
                        start_two_ball(*context.physics);
                        log_audio(handler, 11);
                        log_lamp(handler, 55, 1);
                        context.lockout = 15;
                        right_hole_timer_ = 0;
                        start_mode(1);
                        log_lamp(handler, 8, 3);
                        // cs:2A2F leaves without object writeback, so the slot
                        // stores above are what the next step integrates.
                        return true;
                    }
                    if (plan.action == RightHoleAction::three_ball) {
                        start_mode(2);
                        start_three_ball(*context.physics);
                        log_audio_sweep(handler, SweepDirection::down, 16, 0, 16000);
                        state.phys_complete = 1;
                    }
                    break;
                case RightHoleAction::invalid_state:
                    unsupported("EP1.F8.right_hole.state", state.phys_level, plan.detail);
                    return false;
                case RightHoleAction::invalid_message:
                    unsupported("EP1.F8.right_hole.message_table", plan.message_ds, plan.detail);
                    return false;
            }
            continue;
        }
        if (right_hole_timer_ == 0U) {
            context.writeback = 1;
            context.x = 239;
            context.y = 236;
            context.vx = -190;
            context.vy = 90;
            log_audio(handler, 11);
            log_lamp(handler, 55, 1);
            context.lockout = 15;
            return true;
        }
        hold_ball(context);
        return true;
    }
}

bool Ep1RulesRuntime::dispatch_sensor(SensorContext& context) {
    if (context.physics == nullptr || context.value < 0xaa) {
        return false;
    }
    const auto route = f8_route(context);
    const bool right_sink_request =
        context.value == sensor_f7 ||
        (context.value == sensor_f6 && bits16(context.x) >= 220);
    const bool filter_refused =
        (context.layer == 1 && !level_one_colour(context.value)) ||
        (context.layer != 1 && context.tilted && context.value != sensor_f0 &&
         context.value != sensor_f6);
    bool write_presentation_tilt = !right_sink_request || filter_refused;
    if (right_sink_request && !filter_refused) {
        // right_sink repeats this pure preflight to emit its scoped diagnostic.
        // A refusal must not mutate even the cached presentation tilt.
        write_presentation_tilt = right_sink_refusal(current_state(), right_sink_timer_,
                                                     right_sink_capabilities()) == RightSinkRefusal::none;
    }

    std::optional<Ep1DiverterWritePlan> diverter_plan;
    bool diverter_refused = false;
    if (!filter_refused &&
        (route == F8Route::left_hole || route == F8Route::diverter)) {
        const bool state_supported = route != F8Route::diverter ||
                                     current_state().diverter_state <= 1U;
        const bool count_supported = route != F8Route::left_hole || millions_count_ <= 9U;
        if (state_supported && count_supported && diverter_outside_available_) {
            diverter_plan = Ep1DiverterWritePlan::make(
                *context.physics, diverter_offsets, diverter_outside_after,
                Ep1OutsideWriteTarget::graphics_bit_reverse_e6);
        }
        diverter_refused = !diverter_plan.has_value();
        if (diverter_refused) {
            // S2 refusal precedes even the additive cached presentation write.
            write_presentation_tilt = false;
        }
    }

    RightHolePlan right_hole_request;
    bool right_hole_refused = false;
    if (!filter_refused && route == F8Route::right_hole &&
        (right_hole_timer_ == 0U || right_hole_timer_ >= 46U)) {
        right_hole_request = right_hole_plan();
        right_hole_refused = right_hole_request.action == RightHoleAction::invalid_state ||
                             right_hole_request.action == RightHoleAction::invalid_message;
        if (right_hole_refused) {
            write_presentation_tilt = false;
        }
    }

    // S3b safety policy for corrupt physical state, not a claim about original
    // L214b behavior: refuse an armed completing level>7 hit before base mutation.
    bool drop_phys_refused = false;
    if (!filter_refused && context.value >= sensor_f2 && context.value <= sensor_f4) {
        const std::size_t target_index = static_cast<std::size_t>(context.value - sensor_f2);
        if (current_state().phys_armed == 1U && current_state().phys_level > 7U &&
            drop_target_completing(target_index)) {
            drop_phys_refused = true;
            write_presentation_tilt = false;
        }
    }

    // F5 boundary: only start-66, whose decrement reaches the timer-65 action, needs
    // a plan. Without strict DMD the plan is always refused, before decrement/tilt.
    // Earlier entry effects persist: this refusal is not transactional across frames.
    TestHolePlan test_hole_request;
    bool test_hole_refused = false;
    if (!filter_refused && context.value == sensor_f5 && test_hole_timer_ == 66U) {
        test_hole_request = test_hole_plan();
        test_hole_refused = test_hole_request.refusal != TestHoleRefusal::none;
        if (test_hole_refused) {
            write_presentation_tilt = false;
        }
    }

    // Preserve the legacy write/order for every other path, including filter
    // refusals. Post-filter capability refusals suppress this write explicitly.
    if (presentation_enabled_ && write_presentation_tilt) {
        presentation_.tilted = context.tilted;
    }
    if (filter_refused) {
        return false;
    }
    if (right_hole_refused) {
        switch (right_hole_request.action) {
            case RightHoleAction::invalid_state:
                unsupported("EP1.F8.right_hole.state", current_state().phys_level,
                            right_hole_request.detail);
                break;
            case RightHoleAction::invalid_message:
                unsupported("EP1.F8.right_hole.message_table", right_hole_request.message_ds,
                            right_hole_request.detail);
                break;
            case RightHoleAction::level_zero:
            case RightHoleAction::complete:
            case RightHoleAction::armed:
            case RightHoleAction::ordinary:
            case RightHoleAction::two_ball:
            case RightHoleAction::three_ball:
                break;
        }
        return false;
    }
    if (drop_phys_refused) {
        unsupported("EP1.drop_targets.phys_state", current_state().phys_level, context.value);
        return false;
    }
    if (test_hole_refused) {
        switch (test_hole_request.refusal) {
            case TestHoleRefusal::step:
                unsupported("EP1.test_hole.step", current_state().test_step, current_state().phys_level);
                break;
            case TestHoleRefusal::address:
                unsupported("EP1.test_hole.address", test_hole_request.message_ds,
                            current_state().phys_level);
                break;
            case TestHoleRefusal::text:
                unsupported("EP1.test_hole.text", test_hole_request.message_ds,
                            current_state().phys_level);
                break;
            case TestHoleRefusal::none:
            case TestHoleRefusal::dmd_strict:
                unsupported("EP1.test_hole.dmd_strict", sensor_f5, test_hole_timer_);
                break;
        }
        return false;
    }
    if (diverter_refused) {
        if (route == F8Route::left_hole) {
            unsupported("EP1.F8.left_hole.diverter_pixels", sensor_f8, 0x26e4);
        } else {
            unsupported("EP1.F8.diverter.pixels", sensor_f8, current_state().diverter_state);
        }
        return false;
    }

    switch (context.value) {
        case sensor_f0:
            ramp_enter(context);
            return true;
        case sensor_f1:
            ramp_exit(context);
            return true;
        case sensor_f2:
        case sensor_f3:
        case sensor_f4:
            drop_targets_base(context, static_cast<std::size_t>(context.value - sensor_f2));
            return true;
        case sensor_f5:
            return test_hole(context, test_hole_request);
        case sensor_f6:
            if (bits16(context.x) < 220) {
                center_hole(context);
                return true;
            }
            return right_sink(context);
        case sensor_f7:
            return right_sink(context);
        case sensor_f8:
            switch (route) {
                case F8Route::left_kickback:
                    left_kickback(context);
                    return true;
                case F8Route::left_hole:
                    return left_hole(context, *diverter_plan);
                case F8Route::diverter:
                    return diverter(context, *diverter_plan);
                case F8Route::right_hole:
                    return right_hole(context);
                case F8Route::none:
                    break;
            }
            unsupported("EP1.F8.other_branches", context.value, bits16(context.x));
            return false;
        case sensor_f9:
            ramp_award(context);
            return true;
        case sensor_fa:
            top_lanes(context);
            return true;
        case sensor_fb:
            left_lane(context);
            return true;
        case sensor_fc:
            context.lockout = 15;
            return true;
        case sensor_fd:
            one_way_gate(context, false);
            return true;
        case sensor_fe:
            one_way_gate(context, true);
            return true;
        default:
            unsupported(unsupported_name(context.value), context.value, context.layer);
            return false;
    }
}

Ep1RulesRuntime::TestHolePlan Ep1RulesRuntime::test_hole_plan() const {
    TestHolePlan plan;
    if (!strict_dmd_) {
        return plan;
    }
    auto trial = dmd_;
    const auto starts = [&](const std::span<const std::uint8_t> text, const std::uint16_t ax,
                            const std::uint16_t di) {
        return trial.start(text, ax, di) == Ep1DmdRefusal::none;
    };
    const auto live = [&](const std::uint32_t ds, std::vector<std::uint8_t>& bytes) {
        bool terminated = false;
        bytes = live_string(ds, terminated);
        return terminated && checked_exe_offset(presentation_data_.data_segment_file_offset, ds);
    };
    std::vector<std::uint8_t> bytes;

    // cs:226F: mode 2 wins over every level.
    if (game_state_.mode == 2U) {
        plan.action = TestHoleAction::double_jackpot;
        plan.message_ds = 0x0562;
        plan.award = 60000000;
        plan.refusal = live(plan.message_ds, bytes) && starts(bytes, 0x0103, 0x3e80)
                           ? TestHoleRefusal::none
                           : TestHoleRefusal::text;
        return plan;
    }
    const auto& state = current_state();
    if (state.phys_level == 0U) {
        plan.action = TestHoleAction::level_zero;
        plan.message_ds = 0x0941;
        std::vector<std::uint8_t> second;
        plan.refusal = live(plan.message_ds, bytes) && live(0x095e, second) &&
                               starts(bytes, 1, 0x0280) &&
                               trial.append(second, Ep1DmdKernel::append_font5_routine, 0x11c0) ==
                                   Ep1DmdRefusal::none
                           ? TestHoleRefusal::none
                           : TestHoleRefusal::text;
        return plan;
    }

    // cs:22D1..2376. The clamp is local; phys_level itself is never rewritten.
    plan.action = TestHoleAction::award;
    if (state.test_step > 16U || state.test_step % 4U != 0U) {
        plan.refusal = TestHoleRefusal::step;
        return plan;
    }
    const std::uint32_t row = std::min<std::uint32_t>(state.phys_level, 7U) - 1U;
    std::uint16_t message_ds = 0;
    std::uint16_t low = 0;
    std::uint16_t high = 0;
    const std::uint32_t cell = 0x0821U + 32U * row + state.test_step;
    if (!read_ds_word_checked(0x0752U + 2U * row, message_ds) || !read_ds_word_checked(cell, low) ||
        !read_ds_word_checked(cell + 2U, high)) {
        plan.refusal = TestHoleRefusal::address;
        return plan;
    }
    plan.message_ds = message_ds;
    // Awarded raw, as cs:230D..2319 does, including the odd-looking 0x0EE27840
    // (249,722,944) stored for levels 6/7 at step 16.
    plan.award = (static_cast<std::uint32_t>(high) << 16U) | low;

    // Evaluate both patched live texts exactly as test_hole_action will write them.
    constexpr std::size_t digit_index = 6;
    if (!live(plan.message_ds, bytes) || bytes.size() <= digit_index) {
        plan.refusal = TestHoleRefusal::text;
        return plan;
    }
    bytes[digit_index] = static_cast<std::uint8_t>('1' + state.test_step / 4U);
    std::array<std::uint8_t, 64> number{};
    if (ds_.size() < 0x5875U + number.size()) {
        plan.refusal = TestHoleRefusal::address;
        return plan;
    }
    std::copy_n(ds_.begin() + 0x5875, number.size(), number.begin());
    std::fill_n(number.begin(), 10, std::uint8_t{0x20});
    const bool formatted = format_number_text_bytes(number, 0, plan.award);
    const auto info = message_string_info(number);
    plan.refusal = formatted && info.terminated && starts(bytes, 1, 0x0f00) &&
                           trial.append(std::span<const std::uint8_t>(number.data(), info.size),
                                        Ep1DmdKernel::append_font8_routine, 0x1e28) ==
                               Ep1DmdRefusal::none
                       ? TestHoleRefusal::none
                       : TestHoleRefusal::text;
    return plan;
}

// cs:2258..2376, in original store/call order. Everything fallible was proven by
// test_hole_plan in the same dispatch.
void Ep1RulesRuntime::test_hole_action(const TestHolePlan& plan) {
    constexpr std::string_view handler = "EP1.test_hole";
    log_audio_sweep(handler, SweepDirection::down, 13, 0, 10000);
    auto& state = current_state();
    switch (plan.action) {
        case TestHoleAction::double_jackpot:
            message(handler, plan.message_ds, 0x0103, 0x3e80);
            add_score(plan.award);
            refresh_score(handler);
            clear_mode();
            return;
        case TestHoleAction::level_zero:
            message(handler, plan.message_ds, 1, 0x0280);
            append_message_text(0x095e, Ep1DmdKernel::append_font5_routine, 0x11c0);
            return;
        case TestHoleAction::award:
            break;
    }
    const std::uint32_t index = state.test_step / 4U;
    patch_message_digit(plan.message_ds + 6U, static_cast<std::uint8_t>(1U + index));
    message(handler, plan.message_ds, 1, 0x0f00);
    log_lamp(handler, 13U + index, 2);
    add_score(plan.award);
    write_shared_number(handler, plan.award);
    append_message_text(0x5875, Ep1DmdKernel::append_font8_routine, 0x1e28);
    refresh_score(handler);
    if (state.test_step < 16U) {
        state.test_step = static_cast<std::uint16_t>(state.test_step + 4U);
    }
}

bool Ep1RulesRuntime::test_hole(SensorContext& context, const TestHolePlan& plan) {
    constexpr std::string_view handler = "EP1.test_hole";
    if (test_hole_timer_ == 66U && plan.refusal != TestHoleRefusal::none) {
        // Defensive duplicate of dispatch preflight: no decrement or DMD action.
        unsupported("EP1.test_hole.dmd_strict", sensor_f5, test_hole_timer_);
        return false;
    }

    auto& state = current_state();
    if (test_hole_timer_ == 0U) {
        test_hole_count_ = static_cast<std::uint8_t>(test_hole_count_ + 1U);
        state.req_database = static_cast<std::uint8_t>(state.req_database | 8U);
        state.req_ai2 = static_cast<std::uint8_t>(state.req_ai2 | 8U);
        log_audio(handler, 11);
        bonus_tests_ = wrap_add16(bonus_tests_, 1);
        test_hole_timer_ = 70;
        log_lamp(handler, 52, 2);
    }

    while (true) {
        test_hole_timer_ = static_cast<std::uint8_t>(test_hole_timer_ - 1U);
        if (test_hole_timer_ == 35U) {
            log_lamp(handler, 52, 1);
            log_lamp(handler, 53, 2);
            log_audio(handler, 11);
            hold_ball(context);
            return true;
        }
        if (test_hole_timer_ == 0U) {
            context.writeback = 1;
            context.vy = 170;
            context.vx = -65;
            context.x = 178;
            context.y = 150;
            log_audio(handler, 11);
            log_lamp(handler, 53, 1);
            context.lockout = 15;
            return true;
        }
        if (test_hole_timer_ == 65U) {
            // Reached only from 66 with an accepted plan. The action rejoins cs:21E6,
            // so this same dispatch also decrements 65->64 and cannot award twice.
            test_hole_action(plan);
            continue;
        }
        hold_ball(context);
        return true;
    }
}

bool Ep1RulesRuntime::right_sink(SensorContext& context) {
    constexpr std::string_view handler = "EP1.right_sink";
    const auto refusal = right_sink_refusal(current_state(), right_sink_timer_,
                                            right_sink_capabilities());
    std::string_view refusal_handler;
    switch (refusal) {
        case RightSinkRefusal::none:
            break;
        case RightSinkRefusal::kicker_presentation:
            refusal_handler = "EP1.right_sink.kicker_presentation";
            break;
    }
    if (!refusal_handler.empty()) {
        // Fail closed before entry bits, counters, timer, score, ball writeback
        // or collision pixels change. Unsupported kicker states/capabilities are not partially run.
        unsupported(refusal_handler, context.value, bits16(context.x));
        return false;
    }

    auto& state = current_state();
    if (right_sink_timer_ == 0) {
        // L24d3 entry order, followed by L2500 on the third and later entries.
        state.req_basic_io = static_cast<std::uint8_t>(state.req_basic_io | 4U);
        state.req_ai = static_cast<std::uint8_t>(state.req_ai | 4U);
        state.req_ai2 = static_cast<std::uint8_t>(state.req_ai2 | 4U);
        state.req_database = static_cast<std::uint8_t>(state.req_database | 2U);
        log_audio(handler, 11);
        right_sink_count_ = static_cast<std::uint8_t>(right_sink_count_ + 1U);
        bonus_ramps_ = static_cast<std::uint16_t>(bonus_ramps_ + 1U);
        state.sink_count_for_gate = static_cast<std::uint8_t>(state.sink_count_for_gate + 1U);
        if (state.sink_count_for_gate >= 3U) {
            log_lamp(handler, 61, 2);
            state.gate0_open = 1;
            context.physics->write_ep1_collision_pixels(gate0_offsets,
                                                        gate0_pixel_value(state.gate0_open));
        }
        right_sink_timer_ = 80;
        log_lamp(handler, 54, 2);
    }

    // L2517..L2559. Both the ordinary award and the tilted bypass return to
    // L2517, so timer 75 decrements again to 74 in the same dispatch.
    while (true) {
        right_sink_timer_ = static_cast<std::uint8_t>(right_sink_timer_ - 1U);
        if (right_sink_timer_ == 40) {
            log_lamp(handler, 54, 1);
            log_lamp(handler, 55, 2);
            log_audio(handler, 11);
        }
        if (right_sink_timer_ == 75) {
            if (!context.tilted) {
                log_audio_sweep(handler, SweepDirection::up, 10, 0, 14000);
                if (state.kicker_lit == 1) {
                    // L25ae: no direct score or refresh; the next bumper uses the new value.
                    state.kicker_lit = 0;
                    log_lamp(handler, 7, 1);
                    state.bumper_value += 30000U;
                    for (std::uint32_t address = 0x09aaU; address <= 0x09afU; ++address) {
                        ds_.at(address) = 0x20;
                    }
                    write_number_text(handler, 2471, state.bumper_value);
                    message(handler, 2455, 9, 320);
                    log_audio_sweep(handler, SweepDirection::up, 13, 0, 18000);
                } else {
                    // L2618..L2637 ordinary path, unchanged by M3k.
                    left_lane_msg_toggle_ = static_cast<std::uint8_t>(left_lane_msg_toggle_ ^ 1U);
                    const auto ds = right_sink_message_ds(left_lane_msg_toggle_, state.gate0_open);
                    message(handler, ds, 3, 3200);
                    award_score(50000, handler);
                }
            }
            continue;
        }
        if (right_sink_timer_ == 0) {
            context.writeback = 1;
            context.x = 247;
            context.y = 232;
            context.vx = -120;
            context.vy = 90;
            log_audio(handler, 11);
            log_lamp(handler, 55, 1);
            context.lockout = 15;
            return true;
        }
        hold_ball(context);
        return true;
    }
}

void Ep1RulesRuntime::center_hole(SensorContext& context) {
    constexpr std::string_view handler = "EP1.F6.center_hole";
    if (center_hole_timer_ == 0) {
        center_hole_count_ = static_cast<std::uint8_t>(center_hole_count_ + 1U);
        current_state().req_database = static_cast<std::uint8_t>(current_state().req_database | 4U);
        log_audio(handler, 11);
        bonus_power_ups_ = static_cast<std::uint16_t>(bonus_power_ups_ + 1U);
        center_hole_timer_ = 50;
        log_lamp(handler, 53, 2);
    }

    // L23A8 is intentionally re-entered after the timer-45 award. Thus the
    // award path decrements twice in one dispatch and cannot award twice.
    while (true) {
        center_hole_timer_ = static_cast<std::uint8_t>(center_hole_timer_ - 1U);
        if (center_hole_timer_ == 45) {
            if (!context.tilted) {
                if (game_state_.power_level >= 10) {
                    game_state_.power_level = 0;
                    for (std::uint32_t slot = 32; slot <= 41; ++slot) {
                        log_lamp(handler, slot, 1);
                    }
                    message(handler, 1522, 257, 640);
                    award_score(10000000, handler);
                    log_audio_sweep(handler, SweepDirection::up, 13, 10, 4000);
                } else {
                    ++game_state_.power_level;
                    log_lamp(handler, static_cast<std::uint32_t>(game_state_.power_level + 31U), 3);
                    message(handler, 1513, 257, 640);
                    award_score(500000, handler);
                    log_audio(handler, 7, static_cast<std::uint32_t>(game_state_.power_level * 1000U + 4000U));
                }
            }
            continue;
        }
        if (center_hole_timer_ == 0) {
            context.writeback = 1;
            context.x = 178;
            context.y = 150;
            context.vx = -65;
            context.vy = 170;
            context.lockout = 15;
            log_audio(handler, 11);
            log_lamp(handler, 53, 1);
            return;
        }
        hold_ball(context);
        return;
    }
}

void Ep1RulesRuntime::left_kickback(SensorContext& context) {
    constexpr std::string_view handler = "EP1.F8.left_kickback";
    context.writeback = 1;
    context.vx = 0;
    context.vy = -300;
    log_lamp(handler, 59, 2);
    log_lamp(handler, 61, 1);
    if (presentation_enabled_) {
        lamp_flash_frames_ = 5;
        lamp_flash_slot_ = 60; // One-based flash slot for zero-based lamp 59.
    }
    log_audio(handler, 3);
    context.lockout = 15;
    auto& state = current_state();
    state.gate0_open = 1;
    context.physics->write_ep1_collision_pixels(gate0_offsets,
                                                gate0_pixel_value(state.gate0_open));
    gate_timer_ = 120;
}

bool Ep1RulesRuntime::diverter(SensorContext& context,
                               const Ep1DiverterWritePlan& write_plan) {
    constexpr std::string_view handler = "EP1.F8.diverter";
    auto& state = current_state();
    if (state.diverter_state > 1U) {
        return false;
    }

    // cs:27ED..2866: rate store, sound-now, XOR state, lamps 60/57,
    // lockout, then the preflighted 15 stores. The following audio event also
    // carries 22000 Hz so diagnostic rate and actual SFX rate do not diverge.
    log_audio_rate(handler, 22000);
    log_audio(handler, 10, 22000);
    state.diverter_state = static_cast<std::uint8_t>(state.diverter_state ^ 1U);
    const auto lamp_state = static_cast<std::uint32_t>(state.diverter_state) + 1U;
    log_lamp(handler, 60, lamp_state);
    log_lamp(handler, 57, lamp_state);
    context.lockout = 20;
    write_plan.commit(state.diverter_state == 0 ? 0xc0U : 0x01U);
    return true;
}

bool Ep1RulesRuntime::left_hole(SensorContext& context,
                                const Ep1DiverterWritePlan& write_plan) {
    constexpr std::string_view handler = "EP1.F8.left_hole";
    context.layer = 0;
    if (center_hole_timer_ == 0) {
        if (millions_count_ < 9) {
            ++millions_count_;
        }
        log_audio(handler, 11);
        center_hole_timer_ = 80;
        log_lamp(handler, 58, 2);
    }

    while (true) {
        center_hole_timer_ = static_cast<std::uint8_t>(center_hole_timer_ - 1U);
        if (center_hole_timer_ == 55) {
            log_audio(handler, 11);
            log_lamp(handler, 58, 1);
            log_lamp(handler, 53, 2);
            log_lamp(handler, 57, 2);
            log_lamp(handler, 60, 2);
            current_state().diverter_state = 1;
            write_plan.commit(0x00); // Normal scanned F8 enters with AH=0.
            continue;
        }
        if (center_hole_timer_ == 75) {
            if (!context.tilted) {
                const std::uint16_t count = millions_count_ == 0 ? 1U : millions_count_;
                patch_message_digit(0x04a8, static_cast<std::uint8_t>(count));
                message(handler, 1192, 1, 640);
                for (std::uint16_t index = 0; index < count; ++index) {
                    add_score(1000000);
                }
                refresh_score(handler);
            }
            // L278E returns to L267F, so this path also decrements twice.
            continue;
        }
        if (center_hole_timer_ == 0) {
            context.writeback = 1;
            context.vy = 170;
            context.vx = -65;
            context.x = 178;
            context.y = 150;
            log_audio(handler, 11);
            log_lamp(handler, 53, 1);
            context.lockout = 15;
            return true;
        }
        hold_ball(context);
        return true;
    }
}

void Ep1RulesRuntime::top_lanes(SensorContext& context) {
    constexpr std::string_view handler = "EP1.FA.top_lanes";
    auto& state = current_state();
    const std::uint16_t x = bits16(context.x);
    const std::size_t lane = x < 180 ? 0U : (x < 210 ? 1U : (x < 243 ? 2U : 3U));

    if (lane == game_state_.skill_lane) {
        state.skill_value += 1000000U;
        message(handler, 1076, 1, 1600);
        award_score(state.skill_value, handler);
    }
    game_state_.skill_lane = 0xffffU;
    context.lockout = 1;

    if (state.top_lanes[lane] == 1) {
        context.lockout = 15;
        // M3a logged only the touched lane. M3b additionally applies the two
        // exact states16 writes (slots 2..5) without changing that legacy log.
        RulesRuntime::log_lamp(handler, static_cast<std::uint32_t>(lane + 2U), state.top_lanes[lane]);
        if (presentation_enabled_) {
            for (std::size_t index = 0; index < state.top_lanes.size(); ++index) {
                present_lamp(static_cast<std::uint32_t>(index + 2U), state.top_lanes[index], handler);
            }
        }
        return;
    }

    log_audio(handler, 12);
    state.top_lanes[lane] = 1;
    const bool complete = std::all_of(state.top_lanes.begin(), state.top_lanes.end(),
                                      [](const std::uint8_t value) { return value != 2; });
    if (complete) {
        state.top_lanes.fill(2);
        for (std::uint32_t slot = 2; slot <= 5; ++slot) {
            log_lamp(handler, slot, 2);
        }
        if (state.bonus_multiplier < 5) {
            ++state.bonus_multiplier;
            patch_message_digit(0x0645, static_cast<std::uint8_t>(state.bonus_multiplier));
            message(handler, 1605, 257, 3200);
        }
        award_score(2000000, handler);
    }

    // Both the ordinary new-lane path and the completed-set path converge here.
    award_score(50000, handler);
    for (std::size_t index = 0; index < state.top_lanes.size(); ++index) {
        log_lamp(handler, static_cast<std::uint32_t>(index + 2U), state.top_lanes[index]);
    }
    context.lockout = 15;
}

void Ep1RulesRuntime::left_lane(SensorContext& context) {
    constexpr std::string_view handler = "EP1.FB.left_lane"; // cs:2EA2..2F39.
    auto& state = current_state();
    state.kicker_lit = 1;
    state.req_ai2 = static_cast<std::uint8_t>(state.req_ai2 | 0x10U);
    log_audio_sweep(handler, SweepDirection::up, 13, 10, 16000);
    bonus_left_lanes_ = static_cast<std::uint16_t>(bonus_left_lanes_ + 1U);
    log_lamp(handler, 7, 3);
    if (game_state_.mode == 1U) {
        log_lamp(handler, 8, 1);
        message(handler, 2487, 0x0103, 0x3e80);
        add_score(15000000);
        refresh_score(handler);
        clear_mode();
        log_audio_sweep(handler, SweepDirection::up, 10, 15, 12000); // Replaces the first one.
    } else {
        message(handler, 910, 1, 3840);
    }
    context.lockout = 15;
}

// cs:1134..119A: once the android is linked, every change of the I.Q. from 100 up.
void Ep1RulesRuntime::announce_iq() {
    auto& state = current_state();
    if (state.iq == state.iq_shown || state.iq < 100U) {
        return;
    }
    constexpr std::string_view handler = "EP1.iq";
    state.iq_shown = state.iq;
    const bool shown = begin_message(handler, 2043, 1, 0x0f38);
    write_shared_number(handler, state.iq);
    if (shown) {
        append_line(0x5875, Ep1DmdKernel::append_font8_routine, 0x1e3c);
    }
}

// cs:2B54..2D47. Each visit tests the current objective; a miss only shows its hint.
void Ep1RulesRuntime::left_ramp_objective(const std::string_view handler) {
    auto& state = current_state();
    const auto hint = [&](const std::uint32_t ds) { message(handler, ds, 1, 0x0640); };
    const auto installed = [&](const std::uint32_t ds, const std::uint32_t points) {
        add_score(points);
        message(handler, ds, 1, 0x0640);
        refresh_score(handler);
    };
    // The frame counter starts negative: the first second lasts 100 or 110 frames.
    const auto virus = [&](const std::uint16_t frame) {
        game_state_.mode_frame = frame;
        game_state_.mode_seconds = 10;
        game_state_.mode = 4;
        log_lamp(handler, 20, 3);
        log_lamp(handler, 19, 1);
    };
    switch (state.android_level) {
        case 0:
            if (begin_message(handler, 2498, 0x000b, 0x0280)) {
                append_line(2523, Ep1DmdKernel::append_font5_routine, 0x11de);
            }
            add_score(100000);
            refresh_score(handler);
            return;
        case 1:
            if (state.req_basic_io != 7U) {
                hint(1237);
                return;
            }
            state.req_ai = 0;
            state.android_level = 2;
            log_lamp(handler, 21, 2);
            log_lamp(handler, 22, 3);
            installed(1087, 5000000);
            return;
        case 2:
            if (state.req_ai != 0x0fU) {
                hint(1264);
                return;
            }
            state.req_ai2 = 0;
            state.android_level = 3;
            log_lamp(handler, 22, 2);
            log_lamp(handler, 23, 3);
            virus(0xffd8U);
            installed(1110, 10000000);
            return;
        case 3:
            if (state.req_ai2 != 0x1fU) {
                hint(1294);
                return;
            }
            state.req_database = 0;
            state.android_level = 4;
            log_lamp(handler, 23, 2);
            log_lamp(handler, 24, 3);
            installed(1128, 20000000);
            return;
        case 4:
            if (state.req_database != 0x0fU) {
                hint(1323);
                return;
            }
            state.req_activate = 0;
            state.android_level = 5;
            log_lamp(handler, 24, 2);
            log_lamp(handler, 25, 3);
            virus(0xffceU);
            installed(1147, 35000000);
            return;
        case 5:
            if (state.req_activate != 1U) {
                hint(1352);
                return;
            }
            state.android_level = 6;
            log_lamp(handler, 48, 1);
            game_state_.mode_seconds = 30;
            game_state_.mode_frame = 0xffe2U;
            game_state_.mode = 3;
            log_audio(handler, 11);
            for (std::uint32_t lamp = 25; lamp >= 21; --lamp) {
                log_lamp(handler, lamp, 1);
            }
            log_lamp(handler, 12, 2);
            log_lamp(handler, 11, 2);
            log_audio_sweep(handler, SweepDirection::activation, 18, 0, 8500);
            installed(1171, 0);
            return;
        default:
            return; // Activated: the ramp only counts for the bonus.
    }
}

void Ep1RulesRuntime::ramp_award(SensorContext& context) {
    constexpr std::string_view handler = "EP1.F9.ramps";
    auto& state = current_state();
    const auto x = bits16(context.x);
    const bool left = x < 75U;
    const bool right = x > 280U;
    const std::uint8_t bit = left ? 1U : right ? 2U : 4U;
    state.req_basic_io = static_cast<std::uint8_t>(state.req_basic_io | bit);
    state.req_ai = static_cast<std::uint8_t>(state.req_ai | bit);
    state.req_ai2 = static_cast<std::uint8_t>(state.req_ai2 | bit);
    if (left) {
        log_audio_sweep(handler, SweepDirection::up, 9, 8, 6000);
        if (game_state_.mode == 3U) {
            add_score(100000000);
            refresh_score(handler);
            if (begin_message(handler, 1217, 0x0101, 0x4b00)) {
                append_line(1232, Ep1DmdKernel::append_font8_routine, 0x6480);
            }
            context.lockout = 15;
            clear_mode();
            log_lamp(handler, 48, 2);
            log_audio_sweep(handler, SweepDirection::up, 7, 13, 3000);
            return; // cs:2B51 skips the ramp count and the longer lockout.
        }
        bonus_ramps_ = wrap_add16(bonus_ramps_, 1);
        left_ramp_objective(handler);
    } else if (right) {
        log_audio_sweep(handler, SweepDirection::up, 0, 8, 16000);
        bonus_ramps_ = wrap_add16(bonus_ramps_, 1);
        if (game_state_.mode == 4U) {
            log_lamp(handler, 20, 1);
            log_lamp(handler, 19, 3);
            clear_mode();
            message(handler, 2416, 0x000b, 0x0640);
            add_score(15000000);
            refresh_score(handler);
            log_audio_sweep(handler, SweepDirection::up, 16, 5, 16000);
        } else if (state.android_level == 0U) {
            state.android_level = 1;
            state.req_basic_io = 0;
            log_lamp(handler, 21, 3);
            log_lamp(handler, 18, 2);
            log_lamp(handler, 19, 3);
            state.iq = 99;
            message(handler, 1621, 8, 0x0c80);
        } else {
            const bool shown = begin_message(handler, 1608, 0x0109, 0x0f00);
            add_score(state.iq * 10000U);
            write_shared_number(handler, state.iq);
            if (shown) {
                append_line(0x5875, Ep1DmdKernel::append_font8_routine, 0x2310);
            }
            refresh_score(handler);
        }
    }
    context.lockout = 35;
}

void Ep1RulesRuntime::one_way_gate(SensorContext& context, const bool right) {
    const std::string_view handler = right ? std::string_view("EP1.FE.one_way_right")
                                           : std::string_view("EP1.FD.one_way_left");
    if ((!right && context.vx > 0) || (right && context.vx < 0)) {
        if (right) {
            context.cooldown = 2;
        } else {
            context.lockout = 2;
        }
        return;
    }

    context.writeback = 1;
    const std::int16_t old_vx = context.vx;
    const std::uint16_t base = right ? 6000U : 3000U;
    const std::uint16_t limit = right ? 15000U : 12000U;
    std::uint16_t rate = wrapping_rate(right ? old_vx : wrap_neg16(old_vx), base);
    if (rate >= limit) {
        rate = limit;
    }
    log_audio(handler, 17, rate);
    context.vx = wrap_neg16(old_vx);
    context.x = right ? wrap_sub16(context.x, 3) : wrap_add16(context.x, 3);
    if (right) {
        context.cooldown = 2;
    } else {
        context.lockout = 2;
    }
}

void Ep1RulesRuntime::kicker(ClassicPhysics& physics, const std::size_t ball_index,
                             const std::uint8_t contact) {
    static_cast<void>(contact); // EP1's hook does not branch on contact colour.
    if (physics.tilted() || ball_index >= physics.balls().size()) {
        return;
    }
    constexpr std::string_view handler = "EP1.kicker";
    const auto& ball = physics.balls()[ball_index];
    auto& state = current_state();
    if (bits16(ball.y) < 200) {
        log_audio(handler, 0);
        const std::uint32_t lamp = bits16(ball.x) < 203 ? 0U : 1U;
        log_lamp(handler, lamp, 2);
        if (presentation_enabled_) {
            lamp_flash_slot_ = static_cast<std::uint8_t>(lamp + 1U);
            lamp_flash_frames_ = 3;
        }
        award_score(state.bumper_value, handler, false);
        if (state.iq != 0) {
            state.iq = static_cast<std::uint16_t>(state.iq + 1U);
        }
    } else {
        log_audio(handler, 2);
        const std::uint32_t lamp = bits16(ball.x) < 145 ? 50U : 51U;
        log_lamp(handler, lamp, 2);
        if (presentation_enabled_) {
            lamp_flash_slot_ = static_cast<std::uint8_t>(lamp + 1U);
            lamp_flash_frames_ = 5;
        }
        award_score(5000, handler, false);
    }
}

void Ep1RulesRuntime::ball_lost(ClassicPhysics& physics) {
    if (game_over_) {
        sync_presentation(physics);
        return;
    }
    const bool clear_bonus_counters = physics.tilted();
    if (balls_remaining_ != 0) {
        --balls_remaining_;
    }
    reset_per_ball_state();
    if (clear_bonus_counters) {
        // cs:33C0 clears bonus_tests before the other L33a9..L33b0 counters.
        bonus_tests_ = 0;
        bonus_power_ups_ = 0;
        bonus_ramps_ = 0;
        bonus_left_lanes_ = 0;
        bonus_phys_holes_ = 0;
    }
    physics.set_tilted(false);
    physics.set_extra_gravity(0);
    physics.set_sensor_lockout(0);
    physics.set_sensor_cooldown(0);
    physics.set_kicker_cooldown(0);
    for (std::size_t index = 0; index < physics.balls().size(); ++index) {
        auto ball = physics.balls()[index];
        ball.layer = 0;
        physics.set_ball(index, ball);
    }
    emit(RuleEventKind::ball_lost, "EP1.ball_lost", balls_remaining_);
    if (balls_remaining_ == 0) {
        game_over_ = true;
        emit(RuleEventKind::game_over, "EP1.game_over", current_state().score);
        sync_presentation(physics);
        return;
    }

    physics.serve_ball();
    sync_presentation(physics);
}

void Ep1RulesRuntime::clear_bonus_counters() noexcept {
    bonus_tests_ = 0;
    bonus_power_ups_ = 0;
    millions_count_ = 0;
    bonus_ramps_ = 0;
    bonus_phys_holes_ = 0;
    bonus_left_lanes_ = 0;
}

void Ep1RulesRuntime::redraw_status_panel() {
    if (!presentation_enabled_) {
        return;
    }
    if (options_.demo) {
        message("EP1.demo", 0x6c5b, 0x0100, 0xe100); // cs:3B06, instead of the panel.
        return;
    }
    // cs:3B26..3B5A. A tilted ball keeps the previous panel in the original, whose
    // digits cannot have changed meanwhile.
    ds_.at(0x0a0f) = static_cast<std::uint8_t>('0' + std::min(ball_number(), 9));
    ds_.at(0x0a1b) = static_cast<std::uint8_t>('1' + current_player_);
    bool terminated = false;
    StatusPanel panel;
    panel.ball = live_string(0x0a09, terminated);
    panel.player = live_string(0x0a13, terminated);
    presentation_.status_panel = std::move(panel);
}

std::uint32_t Ep1RulesRuntime::show_bonus(const std::string_view handler) {
    struct Line {
        std::uint16_t* count;
        std::uint32_t points;
        std::uint32_t text_ds;
        std::uint32_t digits_ds;
        std::uint16_t position;
    };
    const std::array<Line, 5> lines{{
        {&bonus_tests_, 400000, 0x03ad, 0x03c5, 0x3e94},
        {&bonus_power_ups_, 100000, 0x03c8, 0x03e0, 0x5294},
        {&bonus_phys_holes_, 200000, 0x03e3, 0x03fb, 0x6694},
        {&bonus_ramps_, 60000, 0x03fe, 0x0416, 0x7a94},
        {&bonus_left_lanes_, 300000, 0x0419, 0x0431, 0x8e94},
    }};
    constexpr auto font5 = Ep1DmdKernel::append_font5_routine;
    std::uint32_t bonus = 0;
    // Effect 100 matches no animation: the screen stays until the next message.
    bonus_visible_ = begin_message(handler, 0x031d, 0x0064, 0x2584);
    for (const auto& line : lines) {
        if (*line.count == 0) {
            continue;
        }
        *line.count = std::min<std::uint16_t>(*line.count, 99);
        bonus += *line.count * line.points;
        if (bonus_visible_) {
            const auto tens = *line.count / 10U;
            ds_.at(line.digits_ds) = tens == 0U ? std::uint8_t{' '} : static_cast<std::uint8_t>('0' + tens);
            ds_.at(line.digits_ds + 1U) = static_cast<std::uint8_t>('0' + *line.count % 10U);
            append_line(line.text_ds, font5, line.position);
        }
    }
    if (bonus == 0) {
        bonus_visible_ = begin_message(handler, 0x0abd, 0x0100, 0x7080);
        return 0;
    }
    if (bonus_visible_) {
        ds_.at(0x0abb) = static_cast<std::uint8_t>('0' + current_state().bonus_multiplier % 10U);
        append_line(0x0ab4, font5, 0xaa7a);
    }
    write_shared_number(handler, bonus);
    if (bonus_visible_) {
        append_line(0x5875, font5, 0xc354);
    }
    return bonus;
}

void Ep1RulesRuntime::start_ball(const std::string_view handler) {
    redraw_status_panel();
    ball_start_score_ = current_state().score;
    game_state_.skill_lane = std::min<std::uint16_t>(game_state_.skill_lane_rng, 3);
    log_lamp(handler, game_state_.skill_lane + 2U, 3);
    log_audio_sweep(handler, SweepDirection::up, 15, 0, 5000);
}

void Ep1RulesRuntime::ball_end(ClassicPhysics& physics) {
    if (game_over_) {
        return;
    }
    constexpr std::string_view handler = "EP1.ball_end";
    scores_clock_ = 150;
    palette_dim_passes_ = static_cast<std::uint8_t>(std::min(palette_dim_passes_ + 3, 255));
    if (presentation_enabled_) {
        presentation_.palette_dim_passes = palette_dim_passes_;
    }
    game_state_.power_level = 0;
    for (std::uint32_t slot = 32; slot <= 41; ++slot) {
        log_lamp(handler, slot, 1);
    }
    // ClassicPhysics clears the tilt and both layers once this hook returns.
    auto& state = current_state();
    if (!physics.tilted() && state.score == ball_start_score_) {
        message(handler, 0x09ff, 0x0108, 0x9600); // TRY AGAIN: same ball, nothing counted.
        start_ball(handler);
        return;
    }
    if (physics.tilted()) {
        clear_bonus_counters();
    }
    const std::uint32_t bonus = show_bonus(handler);
    auto payments = std::max<std::uint16_t>(state.bonus_multiplier, 1);
    do {
        add_score(bonus);
        refresh_score(handler);
    } while (--payments != 0);
    state.bonus_multiplier = 1;
    // cs:3413 would replay the ball with SHOOT AGAIN, but no EP1 code ever sets its
    // flag DS 0x5885 to one: every store found writes zero.

    // cs:3436..344E: the ball number moves on once every player has played it.
    last_player_ = current_player_;
    const bool round_over = current_player_ + 1U >= options_.players;
    if (round_over && balls_remaining_ != 0) {
        --balls_remaining_;
    }
    emit(RuleEventKind::ball_lost, "EP1.ball_lost", balls_remaining_);
    if (balls_remaining_ == 0) {
        final_screen_ = FinalScreen::prompt; // The simulation stops here; see paused_frame.
        final_frames_ = 1;
        continue_armed_ = false;
        view_scroll_ = static_cast<std::uint16_t>(lowest_row_ - 120U); // cs:3494.
        publish_view();
        return;
    }
    switch_player(round_over ? 0U : current_player_ + 1U);
    start_ball(handler);
}

void Ep1RulesRuntime::set_options(const GameOptions& options) {
    if (options.players == 0 || options.players > players_.size()) {
        throw std::invalid_argument("EP1 takes one to four players");
    }
    if (options.balls == 0 || options.balls > 9 || options.gravity < -1 || options.gravity > 1) {
        throw std::invalid_argument("EP1 takes one to nine balls and a gravity change of -1, 0 or 1");
    }
    if (!original_ball_cycle_ &&
        (options.players > 1 || options.balls != 3 || options.gravity != 0 || options.demo || options.intro)) {
        throw std::invalid_argument("EP1 game options require the original ball cycle");
    }
    if (options.demo && options.players != 1) {
        throw std::invalid_argument("The EP1 demo has one player");
    }
    options_ = options;
}

void Ep1RulesRuntime::set_player_count(const std::size_t count) {
    auto options = options_;
    options.players = count;
    set_options(options);
}

int Ep1RulesRuntime::ball_number() const noexcept {
    const unsigned total = options_.balls;
    const unsigned remaining = balls_remaining_;
    return static_cast<int>(remaining == 0 ? total : remaining <= total ? total + 1U - remaining : 0U);
}

void Ep1RulesRuntime::switch_player(const std::size_t player) {
    if (presentation_enabled_) {
        const auto live = ds_.begin() + player_block_address;
        std::copy_n(live, player_block_size, player_blocks_[current_player_].begin());
        std::copy_n(player_blocks_[player].begin(), player_block_size, live);
        // cs:356B..358C: pending draws replace drawn steady states, so every lamp is
        // redrawn. The scan starts one byte early, on the phase counter.
        for (std::size_t address = 0x5a71; address < 0x5a72U + Ep1PresentationData::lamp_count; ++address) {
            if (ds_[address] == 5 || ds_[address] == 6) {
                ds_[address] = static_cast<std::uint8_t>(ds_[address] - 4U);
            }
        }
    }
    current_player_ = player;
}

void Ep1RulesRuntime::show_scores(const std::string_view handler, const bool final) {
    constexpr std::array<std::uint16_t, 4> names{0x0341, 0x034a, 0x0353, 0x035c};
    constexpr auto font5 = Ep1DmdKernel::append_font5_routine;
    const bool visible = begin_message(handler, 0x033a, 0x0100, final ? 0x5780 : 0x3200);
    for (std::size_t player = 0; player < options_.players; ++player) {
        const auto row = static_cast<std::uint16_t>(player * 0x1900U); // Twenty scan lines.
        const auto line = [&](const std::uint32_t ds, const std::uint16_t routine, const unsigned di) {
            if (visible) {
                append_line(ds, routine, static_cast<std::uint16_t>(di + row));
            }
        };
        line(names[player], font5, final ? 0x8368 : 0x5de2);
        write_shared_number(handler, players_[player].score);
        if (final) {
            line(0x5875, font5, 0x83d4);
        } else if (player == last_player_) {
            line(0x5875, Ep1DmdKernel::append_font8_routine, 0x5ba4);
        } else {
            line(0x5875, font5, 0x5e5a);
        }
    }
    if (!final && visible) {
        ds_.at(0x036f) = static_cast<std::uint8_t>('1' + current_player_);
        append_line(0x0365, font5, 0xe79e); // GO PLAYER n.
    }
}

bool Ep1RulesRuntime::continue_pressed(const ClassicPhysics& physics) noexcept {
    const auto input = physics.input();
    if (!input.contains(InputBit::plunger) && !input.contains(InputBit::space) &&
        !input.contains(InputBit::enter)) {
        continue_armed_ = true;
        return false;
    }
    return continue_armed_;
}

// cs:3485..3517, 136F..13D2 and 3832..3ACE. Two frames, then PRESS ENTER for at most 251
// more. The original reads only Enter there; a fresh plunger press also answers, for
// controllers. GAME OVER and SCORES take any key, here any game control.
void Ep1RulesRuntime::paused_frame(ClassicPhysics& physics) {
    if (play_interrupted()) {
        interrupted_frame(physics);
        return;
    }
    constexpr std::string_view handler = "EP1.game_end";
    const auto input = physics.input();
    const bool held = input.bits != 0 || input.key != InputKey::none;
    if (final_screen_ == FinalScreen::game_over && final_key_ == FinalKey::wait_release) {
        // cs:386C spins without a frame: nothing moves until the last key is up.
        if (!held) {
            final_key_ = FinalKey::wait_press;
        }
        sync_presentation(physics);
        return;
    }
    if (final_screen_ == FinalScreen::fade || final_screen_ == FinalScreen::leaving) {
        palette_dim_passes_ = static_cast<std::uint8_t>(std::min(palette_dim_passes_ + 1, 255));
        presentation_.palette_dim_passes = palette_dim_passes_;
    }
    if (presentation_enabled_) {
        render_message_frame(physics);
    }
    const unsigned shown = final_frames_++;
    const auto enter = [&](const FinalScreen screen) {
        final_screen_ = screen;
        final_frames_ = 0;
        final_key_ = FinalKey::wait_press;
    };
    switch (final_screen_) {
        case FinalScreen::none:
            break;
        case FinalScreen::prompt: {
            if (options_.demo) {
                if (shown == 2) { // cs:34C3: no PRESS ENTER.
                    enter(FinalScreen::fade);
                }
                break;
            }
            const bool pressed = continue_pressed(physics) || input.contains(InputBit::enter);
            if (shown == 2 && bonus_visible_) {
                append_line(0x09f3, Ep1DmdKernel::append_font5_routine, 0xf564);
            }
            if (shown > 2 && (pressed || shown == 2 + 251)) {
                presentation_.status_panel.reset(); // cs:3517.
                enter(FinalScreen::fade);
            }
            break;
        }
        case FinalScreen::fade:
            if (options_.demo) {
                if (final_frames_ == 18) { // cs:13C8: no GAME OVER either, straight to the menu.
                    enter(FinalScreen::none);
                    left_game_ = true;
                    finish_game(physics);
                }
                break;
            }
            if (final_frames_ == 5) {
                message(handler, 0x05a2, 0x0105, 0x7080);
                enter(FinalScreen::game_over);
                final_key_ = held ? FinalKey::wait_release : FinalKey::wait_press;
            }
            break;
        case FinalScreen::game_over:
        case FinalScreen::scores:
            if (final_key_ == FinalKey::wait_press) {
                if (final_screen_ == FinalScreen::game_over && final_frames_ == 410) {
                    final_key_ = FinalKey::pressed;
                } else if (held) {
                    final_key_ = FinalKey::pressed;
                    break;
                } else {
                    break;
                }
            } else if (held) {
                break;
            }
            if (final_screen_ == FinalScreen::game_over) {
                show_scores(handler, true);
                enter(FinalScreen::scores);
                break;
            }
            if (options_.returns_to_menu) {
                enter(FinalScreen::leaving);
                break;
            }
            // The port on its own keeps the scores until a new game.
            enter(FinalScreen::none);
            finish_game(physics);
            break;
        case FinalScreen::leaving: // The fade that GAME OVER had stopped after five passes.
            if (final_frames_ == 13) {
                enter(FinalScreen::none);
                left_game_ = true;
                finish_game(physics);
            }
            break;
    }
    sync_presentation(physics);
}

void Ep1RulesRuntime::finish_game(ClassicPhysics& physics) {
    continue_armed_ = false;
    for (std::size_t index = 0; index < physics.balls().size(); ++index) {
        auto ball = physics.balls()[index];
        ball.active = 0;
        physics.set_ball(index, ball);
    }
    game_over_ = true;
    emit(RuleEventKind::game_over, "EP1.game_over", current_state().score);
}

void Ep1RulesRuntime::frame_keys(ClassicPhysics& physics, const FramePoint point) {
    if (!original_ball_cycle_ || game_over_ || simulation_paused()) {
        return;
    }
    const auto key = physics.input().key;
    if (options_.demo) {
        if (point == FramePoint::before_nudge) {
            play_demo(physics);
            if (key_delay_ != 0) {
                --key_delay_; // cs:0CFF. Any key ends the demo, but not in its first frames.
            } else if (key != InputKey::none) {
                interruption_ = Interruption::quit_yes;
                interrupted_frame(physics);
            }
        } else {
            panel_and_audio_keys(physics); // Only its delay counts here.
        }
        return;
    }
    if (point == FramePoint::before_nudge && key == InputKey::tracking) {
        constexpr std::string_view handler = "EP1.tracking"; // cs:0D28..0D3C.
        if (begin_message(handler, 0x0a89, 0x0100, 0xc800)) {
            append_line(0x0a9d, Ep1DmdKernel::append_font5_routine, 0xaf27);
        }
        interruption_ = Interruption::tracking;
        interrupted_frame(physics);
    } else if (point == FramePoint::before_nudge && key == InputKey::pause) {
        // cs:0DCB..0DD8: the panel makes room for the banner. No frame passes until the
        // end of the pause, so nothing on the table moves, messages included.
        presentation_.status_panel.reset();
        presentation_.pause_banner = true;
        interruption_ = Interruption::pause_held;
    } else if (point == FramePoint::after_nudge && key == InputKey::quit) {
        message("EP1.quit", 0x0a7d, 0x0103, 0xc800); // cs:13EA.
        interruption_ = Interruption::quit;
        interrupted_frame(physics);
    } else if (point == FramePoint::after_nudge) {
        panel_and_audio_keys(physics);
    }
}

void Ep1RulesRuntime::panel_and_audio_keys(const ClassicPhysics& physics) {
    const auto key = physics.input().key;
    if (key_delay_ != 0) {
        --key_delay_;
    } else if (key == InputKey::panel) {
        key_delay_ = 40;
        panel_wanted_ = !panel_wanted_;
        manual_scroll_ = 0;
        if (panel_wanted_) {
            panel_motion_ = 2;
            split_line_ = 0x1e0;
        } else {
            panel_motion_ = 1;
            split_line_ = 0x1b5;
            --key_delay_;
        }
    }
    if (panel_motion_ == 1) {
        split_line_ = static_cast<std::uint16_t>(split_line_ + 2U);
        --lowest_row_;
        if (scroll_ != 0) {
            --scroll_;
        }
        if (split_line_ >= 0x1e0) {
            split_line_ = 0x1e0;
            panel_motion_ = 0;
            lowest_row_ = 279;
        }
    } else if (panel_motion_ == 2) {
        split_line_ = static_cast<std::uint16_t>(split_line_ - 2U);
        ++lowest_row_;
        ++scroll_;
        if (split_line_ <= 0x1b9) {
            split_line_ = 0x1b9;
            panel_motion_ = 0;
            lowest_row_ = 298;
        }
    }
    publish_view();
    constexpr std::string_view handler = "EP1.audio_keys";
    if (key_delay_ != 0) {
        --key_delay_; // Twice a frame, then: cs:0EDC and 0FBA.
        return;
    }
    if (key == InputKey::music) {
        key_delay_ = 20;
        if (!options_.music_available) {
            message(handler, 0x0b17, 9, 0xe740);
            return;
        }
        music_on_ = !music_on_;
        message(handler, music_on_ ? 0x0b04U : 0x0b0dU, 9, 0xe740);
    } else if (key == InputKey::sound) {
        key_delay_ = 20;
        sound_on_ = !sound_on_;
        message(handler, sound_on_ ? 0x0aebU : 0x0af7U, 9, 0xe740);
    }
}

// The demo's hands: hold a flipper for ten frames whenever a ball
// is over it, and push a ball that has not moved for 25 frames.
void Ep1RulesRuntime::play_demo(ClassicPhysics& physics) {
    if (demo_hold_ != 0) {
        --demo_hold_;
    } else {
        demo_flippers_ = 0;
    }
    for (std::size_t index = 0; index < demo_x_.size(); ++index) {
        auto ball = physics.balls()[index];
        if (ball.active != 1) {
            continue;
        }
        const auto x = bits16(ball.x);
        const auto y = bits16(ball.y);
        if (x == demo_x_[index] && y == demo_y_[index]) {
            demo_still_ = static_cast<std::uint8_t>(demo_still_ + 1U);
            if (demo_still_ == 25) {
                ball.vx = wrap_add16(ball.vx, 1);
                physics.set_ball(index, ball);
            }
        } else {
            demo_x_[index] = x;
            demo_y_[index] = y;
            demo_still_ = 0;
        }
        const bool left = x >= 0x58 && x <= 0x8a;
        if (y >= 0x15e && (left || (x >= 0x94 && x <= 0xc1))) {
            demo_flippers_ |= static_cast<std::uint8_t>(left ? InputBit::left : InputBit::right);
            demo_hold_ = 10;
            break;
        }
    }
    auto input = physics.input();
    input.bits = demo_flippers_;
    physics.set_input(input);
}

void Ep1RulesRuntime::before_plunger(ClassicPhysics& physics) {
    if (!original_ball_cycle_) {
        return;
    }
    follow_balls(physics);
    if (options_.demo) {
        auto input = physics.input();
        // cs:0B44..0B83: the plunger comes back once it is past its full charge.
        input.bits = physics.plunger_charge() > physics.data().plunger.maximum
                         ? std::uint8_t{0}
                         : static_cast<std::uint8_t>(InputBit::plunger);
        input.view_up = false;
        input.view_down = false;
        physics.set_input(input);
    }
}

bool Ep1RulesRuntime::moves_view(ClassicPhysics& physics) {
    if (!original_ball_cycle_) {
        return false;
    }
    const auto input = physics.input();
    if (input.view_up) {
        if (manual_scroll_ == 0) {
            manual_scroll_ = scroll_;
        }
        if (manual_scroll_ != 1) {
            --manual_scroll_;
        }
        return true;
    }
    if (input.view_down) {
        if (manual_scroll_ != 0 && manual_scroll_ < scroll_) {
            ++manual_scroll_;
        }
        return true;
    }
    return false;
}

void Ep1RulesRuntime::nudged() {
    // cs:0E3C: the table jumps by ten rows and the view drifts back.
    scroll_ = scroll_ < 10 ? std::uint16_t{10} : static_cast<std::uint16_t>(scroll_ - 10U);
}

std::uint16_t Ep1RulesRuntime::view_target(const ClassicPhysics& physics) const noexcept {
    std::uint16_t row = 0;
    for (const auto& ball : physics.balls()) {
        if (ball.active != 0) {
            row = std::max(row, bits16(ball.y));
        }
    }
    row = std::max<std::uint16_t>(row, 120);
    return static_cast<std::uint16_t>(std::min(row, lowest_row_) - 120U);
}

void Ep1RulesRuntime::follow_balls(const ClassicPhysics& physics) {
    const auto target = view_target(physics);
    if (manual_scroll_ != 0) {
        view_scroll_ = manual_scroll_;
    } else if (tracking_ == 0) {
        view_scroll_ = target;
    } else {
        const int distance = static_cast<int>(target) - static_cast<int>(scroll_);
        const int magnitude = distance < 0 ? -distance : distance;
        const int step = magnitude == 0 ? 0 : std::max(magnitude >> tracking_, 1);
        scroll_ = static_cast<std::uint16_t>(scroll_ + (distance < 0 ? -step : step));
        view_scroll_ = scroll_;
    }
    publish_view();
}

void Ep1RulesRuntime::publish_view() {
    if (presentation_enabled_ && original_ball_cycle_) {
        presentation_.view = view();
        presentation_.demo = options_.demo;
    }
}

void Ep1RulesRuntime::intro_frame(ClassicPhysics& physics) {
    if (interruption_ == Interruption::intro_fade) {
        ++interruption_frames_;
        presentation_.palette_rise_passes = interruption_frames_;
        if (interruption_frames_ == 17) {
            interruption_ = Interruption::intro_scroll;
        }
        return;
    }
    // cs:0479..04AB: one row a frame, with the lights of the attract list DS 0x5A2C.
    ++view_scroll_;
    if (presentation_enabled_) {
        update_lamps(0x5a2c);
    }
    if (options_.demo && physics.input().key != InputKey::none) {
        interruption_ = Interruption::quit_yes;
        interruption_frames_ = 0;
    } else if (view_scroll_ == 177) {
        interruption_ = Interruption::none;
        interruption_frames_ = 0;
        begin_play();
    }
    publish_view();
}

// cs:0DDD..0DFA, then cs:13F7..14FA and the eighteen passes of cs:136F. The quit screen
// also has two developer keys that are left out: F1 (typed physics parameters) and F9
// (raster timing).
void Ep1RulesRuntime::interrupted_frame(ClassicPhysics& physics) {
    const auto key = physics.input().key;
    const auto enter = [&](const Interruption next) {
        interruption_ = next;
        interruption_frames_ = 0;
    };
    const auto tick = [&] {
        if (presentation_enabled_) {
            render_message_frame(physics);
        }
    };
    switch (interruption_) {
        case Interruption::none:
            break;
        case Interruption::intro_fade:
        case Interruption::intro_scroll:
            intro_frame(physics);
            break;
        case Interruption::tracking:
            tick();
            if (key == InputKey::sound || key == InputKey::fast || key == InputKey::instant) {
                tracking_ = key == InputKey::sound ? 3 : key == InputKey::fast ? 2 : 0;
                scroll_ = view_target(physics);
                enter(Interruption::tracking_done);
            }
            break;
        case Interruption::pause_held:
            if (key == InputKey::pause) {
                break;
            }
            enter(Interruption::pause_idle);
            [[fallthrough]];
        case Interruption::pause_idle:
            if (key == InputKey::none) {
                break;
            }
            enter(Interruption::pause_leave);
            [[fallthrough]];
        case Interruption::pause_leave:
            if (key != InputKey::none) {
                break;
            }
            presentation_.pause_banner = false;
            if (physics.tilted()) {
                // cs:3B16: with a tilted ball the panel stays empty and the mode ends.
                game_state_.mode = 0;
            } else {
                redraw_status_panel();
            }
            enter(Interruption::none);
            resume_point_ = FramePoint::before_nudge;
            break;
        case Interruption::quit:
            tick();
            if (key == InputKey::add_ball) {
                add_ball_ = true; // cs:14A2; it shows once play goes on.
            } else if (key == InputKey::yes) {
                enter(Interruption::quit_yes);
            } else if (key == InputKey::no) {
                enter(Interruption::quit_no);
            }
            break;
        case Interruption::quit_no:
        case Interruption::tracking_done:
            ++interruption_frames_;
            if (interruption_frames_ == 1) {
                // DS 0x0B3D = -1: the kernel moves the text once more and takes it away.
                tick();
                set_ds_u16(0x0b3d, 0);
                clear_message();
            } else if (interruption_frames_ == 3) {
                if (std::exchange(add_ball_, false)) {
                    auto ball = physics.balls()[1];
                    ball.active = 1;
                    ball.x = 100;
                    ball.y = 210;
                    ball.vx = -40;
                    ball.vy = 0;
                    physics.set_ball(1, ball);
                }
                if (interruption_ == Interruption::tracking_done) {
                    key_delay_ = 20;
                    enter(Interruption::none);
                    resume_point_ = FramePoint::before_nudge;
                    break;
                }
                enter(Interruption::none);
                panel_and_audio_keys(physics); // The rest of that frame, cs:0E9D on.
                resume_point_ = FramePoint::after_nudge;
            }
            break;
        case Interruption::quit_yes:
            palette_dim_passes_ = static_cast<std::uint8_t>(std::min(palette_dim_passes_ + 1, 255));
            dim_text_with_palette();
            tick();
            ++interruption_frames_;
            if (interruption_frames_ == 18) {
                // The original hands every score to its menu, as after a finished game.
                enter(Interruption::none);
                left_game_ = true;
                finish_game(physics);
            }
            break;
    }
    sync_presentation(physics);
}

// Unlike the end of a finished game, cs:136F here also loads colour 255, the dots.
void Ep1RulesRuntime::dim_text_with_palette() {
    if (!presentation_enabled_) {
        return;
    }
    presentation_.palette_dim_passes = palette_dim_passes_;
    auto grey = static_cast<unsigned>(ds_[0x0dc0U + 255U * 3U] >> 2U);
    for (unsigned pass = 0; pass < palette_dim_passes_ && grey != 0; ++pass) {
        grey -= (grey >> 3U) + 1U;
    }
    dmd_.set_grey(static_cast<std::uint8_t>(grey));
}

} // namespace epic::game
