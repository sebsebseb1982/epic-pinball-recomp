// EP1 M3a/M3b/M3c/M3d/M3e/M3f/M3h/M3i/M3j/M3k semantic rules slice: sensor ramps,
// selected scoring handlers, the base drop-target bank, F6 entry objective/bonus
// state, FA flipper-lane rotation (off by default at construction), right-sink/gate0 opening and the
// left-kickback/timed-close hook, FB mode 0 and the presentation-gated kicker
// award with number_text/effect 9, the original ball end for one to four players and
// bonus (or, by default at construction, a simplified three-ball loop), and only the
// presentation ops of the implemented handlers. This is not the complete or faithful
// EP1 game.
#pragma once

#include "game/rules.h"
#include "game/ep1_dmd_data.h"
#include "game/ep1_dmd_kernel.h"
#include "game/ep1_sound.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <set>
#include <string_view>
#include <utility>
#include <vector>

namespace epic::core {
class MzImage;
}

namespace epic::engine {
struct PhysicsData;
}

namespace epic::game {

class Ep1DiverterWritePlan;

struct Ep1MessageEffect {
    std::uint16_t end_count = 0;
    std::uint8_t fade_frames = 0;
    bool decoded = false;
};

// Runtime-read EXE data needed by the small EP1 presentation machine. No JSON,
// string table, sprite or other asset is embedded in the port. Synthetic tests
// can supply the same bounded structure directly.
struct Ep1PresentationData {
    static constexpr std::size_t data_segment_size = 0x6ce0;
    static constexpr std::size_t lamp_count = 62;

    std::vector<std::uint8_t> data_segment;
    std::size_t data_segment_file_offset = 0;
    std::array<std::uint8_t, 256> lamp_order{};
    std::uint8_t lamp_phase_limit = 0;
    bool lamp_order_valid = false;
    std::array<Ep1MessageEffect, 256> message_effects{};
    // Data-only layout. By itself it grants no strict-DMD capability.
    std::optional<Ep1DmdDataLayout> dmd_data_layout;
    // Inputs of the strict kernel. Its presence enables nothing either: the
    // runtime must also be constructed with strict_dmd.
    std::optional<Ep1DmdKernelData> dmd_kernel_data;

    static Ep1PresentationData from_executable(const core::MzImage& executable);
};

struct Ep1GameState {
    std::uint16_t power_level = 0;
    std::uint16_t skill_lane = 0;
    std::uint16_t mode = 0;
    std::uint16_t mode_seconds = 0;
    std::uint16_t mode_frame = 0;
    std::uint16_t game_running = 0;
    std::uint8_t skill_lane_rng = 0;
};

struct Ep1PlayerState {
    std::uint32_t score = 0;
    std::uint32_t bumper_value = 10000;
    std::uint32_t skill_value = 1000000;
    std::array<std::uint8_t, 4> top_lanes{2, 2, 2, 2};
    // Player-scoped M3c state: these survive ball_lost and reset only with the
    // player/new game, unlike the per-ball hole timers below.
    std::array<std::uint8_t, 3> drop_targets{};
    std::uint16_t target_bank_count = 0;
    std::uint8_t req_basic_io = 0;
    std::uint8_t req_ai = 0;
    std::uint8_t req_ai2 = 0;
    std::uint8_t req_activate = 0;
    std::uint8_t req_database = 0;
    std::uint8_t sink_count_for_gate = 0;
    std::uint8_t kicker_lit = 0;
    std::uint8_t gate0_open = 0;
    std::uint16_t bonus_multiplier = 1;
    std::uint16_t iq = 0;
    std::uint8_t diverter_state = 1;
    std::uint16_t phys_level = 0;
    std::uint8_t phys_armed = 0;
    std::uint16_t test_step = 0;
    std::uint8_t phys_complete = 0;
    std::uint8_t android_level = 0;
    std::uint16_t iq_shown = 0; // DS 0x5ADB, last value announced by cs:1134.

    bool operator==(const Ep1PlayerState&) const = default;
};

enum class RightSinkRefusal : std::uint8_t {
    none,
    kicker_presentation,
};

enum class Ep1TextRefRejection : std::uint8_t {
    none,
    no_presentation,
    no_active_message,
    invalid_routine,
    invalid_position,
    invalid_address,
    invalid_string,
    invalid_timeline,
    list_capacity,
};

struct RightSinkCapabilities {
    bool number_text = false;
    bool effect9 = false;
    bool message = false;
};

// M3k reserves L25ae for exactly kicker_lit==1 and requires its number buffer,
// effect 9 and final message to be valid. Every other value takes the ordinary path.
inline RightSinkRefusal right_sink_refusal(const Ep1PlayerState& state,
                                           const std::uint8_t,
                                           const RightSinkCapabilities capabilities = {}) noexcept {
    if (state.kicker_lit == 1 &&
        (!capabilities.number_text || !capabilities.effect9 || !capabilities.message)) {
        return RightSinkRefusal::kicker_presentation;
    }
    return RightSinkRefusal::none;
}

// L2618..L2637: toggle 1 selects 1537. Otherwise BX starts at 1561; the
// original `gate0.open ne 1` branch keeps 1561 and only gate0.open == 1 replaces
// it with 1583. Values other than 0/1 therefore must not be treated as open here.
inline std::uint32_t right_sink_message_ds(const std::uint8_t toggle,
                                           const std::uint8_t gate0_open) noexcept {
    if (toggle == 1) {
        return 1537;
    }
    return gate0_open == 1 ? 1583U : 1561U;
}

// Shared boundary helper for the M3f skill-lamp write. Values outside 0..3,
// including the used-lane sentinel 0xffff, deliberately emit no skill lamp.
inline std::optional<std::uint32_t> fa_skill_lamp_slot_for_rotation(
    const std::uint16_t skill_lane) noexcept {
    if (skill_lane >= 4U) {
        return std::nullopt;
    }
    return static_cast<std::uint32_t>(skill_lane + 2U);
}

class Ep1RulesRuntime final : public RulesRuntime {
public:
    // Port-only metadata policy shared with the strict AL=1 text history. This is
    // neither an original text-count limit nor a raw dot-list capacity proof.
    static constexpr std::size_t port_max_text_refs = 16;

    // Validates the EP1 identity and 15x14 scan geometry. No JSON or lifted
    // graph is loaded; the semantic constants and their provenance live in
    // ep1_rules.cpp. The original constructor retains the legacy M3a
    // no-presentation path and the bounded F5 timer-0 entry addition.
    // The EXE constructor enables M3b only when requested.
    explicit Ep1RulesRuntime(const engine::PhysicsData& data, bool original_ball_cycle = false);
    Ep1RulesRuntime(const engine::PhysicsData& data, const core::MzImage& executable,
                    bool presentation_enabled = true, bool flipper_lane_rotation_enabled = false,
                    bool original_ball_cycle = false, bool strict_dmd = false);
    // strict_dmd replaces the static message approximation by Ep1DmdKernel and
    // enables the F5 timer-65 actions. The game and epic-physics request it unless
    // --legacy-dmd is given; it stays off here so the legacy bytes remain testable.
    // Construction throws when presentation or the kernel data is unavailable.
    Ep1RulesRuntime(const engine::PhysicsData& data, Ep1PresentationData presentation_data,
                    bool flipper_lane_rotation_enabled = false, bool original_ball_cycle = false,
                    bool strict_dmd = false);
    bool strict_dmd() const noexcept { return strict_dmd_; }
    bool flipper_lane_rotation_enabled() const noexcept { return flipper_lane_rotation_enabled_; }

    void reset() override;
    void new_game(ClassicPhysics& physics) override;
    void frame_start(ClassicPhysics& physics) override;
    void frame_timers(ClassicPhysics& physics) override;
    void frame_counters(ClassicPhysics& physics) override;
    void mode_timer(ClassicPhysics& physics) override;
    void before_plunger(ClassicPhysics& physics) override;
    bool moves_view(ClassicPhysics& physics) override;
    void nudged() override;
    void before_gravity(ClassicPhysics& physics) override;
    void after_gravity(ClassicPhysics& physics) override;
    bool dispatch_sensor(SensorContext& context) override;
    void kicker(ClassicPhysics& physics, std::size_t ball_index, std::uint8_t contact) override;
    void flipper_leaves_rest(bool left) override;
    void plunger_released(ClassicPhysics& physics) override;
    void tilt_started() override;
    bool simulation_paused() const noexcept override {
        return final_screen_ != FinalScreen::none || play_interrupted();
    }
    void paused_frame(ClassicPhysics& physics) override;
    void frame_keys(ClassicPhysics& physics, FramePoint point) override;
    std::optional<FramePoint> take_resume_point() noexcept override {
        return std::exchange(resume_point_, std::nullopt);
    }
    bool play_interrupted() const noexcept override { return interruption_ != Interruption::none; }
    bool left_game() const noexcept override { return left_game_; }
    void wall_contact(std::size_t hits, std::int16_t vy) override;
    void ball_lost(ClassicPhysics& physics) override;
    void drain(ClassicPhysics& physics) override;
    void serve_drained(ClassicPhysics& physics) override;
    void serve_delay(ClassicPhysics& physics, std::uint8_t remaining) override;
    bool serve_when_empty_each_frame() const noexcept override { return original_ball_cycle_; }
    bool original_ball_cycle() const noexcept { return original_ball_cycle_; }

    std::uint32_t score(std::size_t player) const noexcept override;
    std::size_t current_player() const noexcept override { return current_player_; }
    std::size_t player_count() const noexcept override { return options_.players; }
    // Both apply from the next new_game on. Anything but the defaults throws without the
    // original ball cycle.
    void set_options(const GameOptions& options);
    void set_player_count(std::size_t count);
    const GameOptions& options() const noexcept { return options_; }
    std::uint8_t balls_remaining() const noexcept override { return balls_remaining_; }
    int ball_number() const noexcept override;
    bool music_on() const noexcept override {
        return music_on_ && interruption_ != Interruption::intro_fade; // cs:044E.
    }
    bool sound_on() const noexcept { return sound_on_; }
    TableView view() const noexcept { return {view_scroll_, split_line_}; }
    bool game_over() const noexcept override { return game_over_; }
    std::uint64_t score_refreshes() const noexcept override { return score_refreshes_; }
    const PresentationState* presentation() const noexcept override {
        return presentation_enabled_ ? &presentation_ : nullptr;
    }
    int always_fires_value() const noexcept override { return 0xfe; }

    const Ep1PlayerState& player_state(std::size_t player) const;
    const Ep1GameState& game_state() const noexcept { return game_state_; }
    // Engine-side dmd_message entry, equivalent to the reference showMessage.
    // It uses the same live-DS validation and does not fabricate a RuleEvent.
    void show_message(std::uint32_t ds, std::uint16_t ax, std::int32_t di);
    std::uint8_t center_hole_timer() const noexcept { return center_hole_timer_; }
    std::uint16_t millions_count() const noexcept { return millions_count_; }
    std::uint16_t bonus_power_ups() const noexcept { return bonus_power_ups_; }
    std::uint8_t right_sink_timer() const noexcept { return right_sink_timer_; }
    std::uint8_t right_sink_count() const noexcept { return right_sink_count_; }
    std::uint8_t right_hole_timer() const noexcept { return right_hole_timer_; }
    std::uint8_t right_hole_count() const noexcept { return right_hole_count_; }
    std::uint8_t test_hole_timer() const noexcept { return test_hole_timer_; }
    std::uint8_t test_hole_count() const noexcept { return test_hole_count_; }
    std::uint16_t bonus_tests() const noexcept { return bonus_tests_; }
    std::uint16_t bonus_phys_holes() const noexcept { return bonus_phys_holes_; }
    std::uint16_t bonus_ramps() const noexcept { return bonus_ramps_; }
    std::uint8_t left_lane_msg_toggle() const noexcept { return left_lane_msg_toggle_; }
    std::uint8_t gate_timer() const noexcept { return gate_timer_; }
    std::uint16_t bonus_left_lanes() const noexcept { return bonus_left_lanes_; }
    std::uint16_t mode() const noexcept { return game_state_.mode; }
    std::uint32_t ball_start_score() const noexcept { return ball_start_score_; }

private:
    // Defined only by tests/ep1_test_access.h for otherwise unreachable branches.
    friend struct Ep1RulesTestAccess;

    Ep1PlayerState& current_state() noexcept { return players_[current_player_]; }
    const Ep1PlayerState& current_state() const noexcept { return players_[current_player_]; }
    void add_score(std::uint32_t points) noexcept;
    void award_score(std::uint32_t points, std::string_view handler, bool refresh = true);
    void refresh_score(std::string_view handler);
    void unsupported(std::string_view handler, std::uint32_t value, std::uint32_t detail = 0);
    RightSinkCapabilities right_sink_capabilities() const noexcept;
    void write_number_text(std::string_view handler, std::uint32_t buffer, std::uint32_t value);

    enum class RightHoleAction : std::uint8_t {
        level_zero,
        complete,
        armed,
        ordinary,
        two_ball,   // Levels 3/5: mode 1, FB jackpot.
        three_ball, // Level 7: mode 2, F5 double jackpot.
        invalid_state,
        invalid_message,
    };
    struct RightHolePlan {
        RightHoleAction action = RightHoleAction::invalid_state;
        std::uint32_t message_ds = 0;
        std::uint32_t detail = 0;
    };
    RightHolePlan right_hole_plan() const;
    bool right_hole(SensorContext& context);
    static void start_two_ball(ClassicPhysics& physics);
    static void start_three_ball(ClassicPhysics& physics);
    void start_mode(std::uint16_t mode) noexcept;
    void clear_mode() noexcept;
    void show_mode_countdown(std::string_view handler);
    // F9, cs:2AB8..2E9F: left ramp, right ramp and the shots in between.
    void ramp_award(SensorContext& context);
    void left_ramp_objective(std::string_view handler);
    void announce_iq();
    bool read_ds_word_checked(std::uint32_t address, std::uint16_t& value) const noexcept;
    bool message_text_supported(std::uint32_t ds, std::uint16_t ax, std::uint16_t di) const;
    bool message_effect_supported(std::uint8_t effect) const noexcept;

    enum class TestHoleRefusal : std::uint8_t {
        none,
        dmd_strict, // No strict kernel: the legacy boundary.
        step,       // test_step outside {0,4,8,12,16}, never produced by the game.
        address,
        text,
    };
    enum class TestHoleAction : std::uint8_t { double_jackpot, level_zero, award };
    // Everything timer 65 needs, proven against copies of the live DS and kernel.
    struct TestHolePlan {
        TestHoleRefusal refusal = TestHoleRefusal::dmd_strict;
        TestHoleAction action = TestHoleAction::level_zero;
        std::uint32_t message_ds = 0;
        std::uint32_t award = 0;
    };
    TestHolePlan test_hole_plan() const;
    void test_hole_action(const TestHolePlan& plan);

    // These derived logging helpers retain the exact M3a RuleEvent stream and
    // additionally update M3b only when it was explicitly enabled.
    // They also drive sound_: a zero rate queues the sound, any other plays it once.
    enum class SweepDirection : std::uint8_t { up, down, activation };
    void log_audio(std::string_view handler, std::uint32_t id, std::uint32_t rate = 0);
    void log_audio_rate(std::string_view handler, std::uint32_t rate);
    void log_audio_sweep(std::string_view handler, SweepDirection direction, std::uint32_t step_id,
                         std::uint32_t end_id, std::uint32_t rate);
    // A direct cs:014A call: played now at the live rate, without the queue.
    void play_now(std::uint16_t ax, std::uint16_t rate, const ClassicPhysics& physics);
    void log_lamp(std::string_view handler, std::uint32_t slot, std::uint32_t state);
    void present_lamp(std::uint32_t slot, std::uint32_t state, std::string_view handler = {});
    void present_message(std::uint32_t ds, std::uint16_t ax, std::int32_t di);
    // Appends to the strict kernel's raw list and records the matching TextRef.
    // The caller must have preflighted it; an unexpected refusal throws.
    void append_message_text(std::uint32_t ds, std::uint16_t routine, std::uint16_t di);
    // TextRef metadata only: glyph safety and raw-list capacity are the kernel's.
    Ep1TextRefRejection append_text_ref(std::uint32_t ds, std::uint32_t routine,
                                        std::int32_t position);
    void message(std::string_view handler, std::uint32_t ds, std::uint16_t ax, std::int32_t di);
    // True when the message is now shown. When it is refused, its own diagnostic is
    // enough: the previous message keeps its text and must get no stray line.
    bool begin_message(std::string_view handler, std::uint32_t ds, std::uint16_t ax,
                       std::int32_t di);
    void append_line(std::uint32_t ds, std::uint16_t routine, std::uint16_t di);
    // The shared 10-character number buffer DS 0x5875, blanked then written.
    void write_shared_number(std::string_view handler, std::uint32_t value);
    void patch_message_digit(std::uint32_t ds, std::uint8_t digit);
    void reset_presentation();
    void sync_presentation(const ClassicPhysics& physics);
    void update_lamps(std::uint32_t phase_address);
    void update_lamp_flash();
    void render_message_frame(const ClassicPhysics& physics);
    void render_strict_message_frame(const ClassicPhysics& physics);
    void log_effect_sound(std::string_view handler, std::uint16_t ax, const ClassicPhysics& physics);
    void clear_message();
    void publish_strict_dmd();
    std::vector<std::uint8_t> live_string(std::uint32_t ds, bool& terminated) const;
    std::uint16_t ds_u16(std::uint32_t address) const noexcept;
    void set_ds_u16(std::uint32_t address, std::uint16_t value) noexcept;

    void ramp_enter(SensorContext& context);
    void ramp_exit(SensorContext& context);
    void flipper_lane_change(std::uint8_t input_bits);
    bool drop_target_completing(std::size_t target_index) const noexcept;
    void drop_targets_base(SensorContext& context, std::size_t target_index);
    bool right_sink(SensorContext& context);
    // F5. The timer-65 action runs only with an accepted plan (strict DMD); any
    // refusal happens at start-66, before decrement. Entry, 67–70, 65 (already
    // post-action), timer 35 and eject never need a plan.
    bool test_hole(SensorContext& context, const TestHolePlan& plan);
    void center_hole(SensorContext& context);
    void left_kickback(SensorContext& context);
    bool left_hole(SensorContext& context, const Ep1DiverterWritePlan& write_plan);
    bool diverter(SensorContext& context, const Ep1DiverterWritePlan& write_plan);
    void left_lane(SensorContext& context);
    void top_lanes(SensorContext& context);
    void one_way_gate(SensorContext& context, bool right);
    void hold_ball(SensorContext& context) noexcept;
    // cs:32E9..35D0, run at serve_delay 1 by the original ball cycle.
    void ball_end(ClassicPhysics& physics);
    // cs:35D1..3831. Returns the bonus before its multiplier.
    std::uint32_t show_bonus(std::string_view handler);
    // cs:352F..358C: the 116 bytes DS 5A6C..5ADF are swapped, lamps included.
    void switch_player(std::size_t player);
    // cs:04FD..06DC between two players' balls, cs:38DE..3A6D at the end of the game.
    void show_scores(std::string_view handler, bool final);
    // cs:358E..35D0, also the state of the first ball of a game.
    void start_ball(std::string_view handler);
    void clear_bonus_counters() noexcept;
    void redraw_status_panel();
    bool continue_pressed(const ClassicPhysics& physics) noexcept;
    void interrupted_frame(ClassicPhysics& physics);
    void dim_text_with_palette();
    // cs:04AD..04D2, the first ball in the lane.
    void begin_play();
    // cs:0301..04AB: the fade-in, then the view scrolls down the table.
    void intro_frame(ClassicPhysics& physics);
    void show_next_hint(); // cs:0813..0898.
    void play_demo(ClassicPhysics& physics); // cs:0C48..0CFF.
    void panel_and_audio_keys(const ClassicPhysics& physics); // cs:0E9D..102B.
    std::uint16_t view_target(const ClassicPhysics& physics) const noexcept;
    void follow_balls(const ClassicPhysics& physics); // cs:308D..314A.
    void publish_view();
    void finish_game(ClassicPhysics& physics);
    void reset_per_ball_state() noexcept;

    std::array<Ep1PlayerState, 4> players_{};
    Ep1GameState game_state_{};
    std::size_t current_player_ = 0;
    GameOptions options_{};
    // DS 0x0339: whose ball ended last. The waiting SCORES screen shows it larger.
    std::size_t last_player_ = 0;
    // DS 0x05B0: SCORES at 300, the bonus screen again at 600.
    std::uint16_t scores_clock_ = 0;
    std::uint8_t balls_remaining_ = 3;
    bool game_over_ = false;
    std::uint64_t score_refreshes_ = 0;
    bool score_dirty_ = false;
    // Not cleared by reset(): the original keeps these words from game to game.
    Ep1SoundDriver sound_;

    // F6 centre and F8 left deliberately share this timer, as in rules.json.
    std::uint8_t center_hole_timer_ = 0;
    std::uint8_t center_hole_count_ = 0;
    std::uint16_t millions_count_ = 0;
    std::uint16_t bonus_power_ups_ = 0;
    std::uint8_t right_sink_timer_ = 0;
    std::uint8_t right_sink_count_ = 0;
    std::uint8_t right_hole_timer_ = 0;
    std::uint8_t right_hole_count_ = 0;
    std::uint8_t test_hole_timer_ = 0;
    std::uint8_t test_hole_count_ = 0;
    std::uint16_t bonus_tests_ = 0;
    std::uint16_t bonus_phys_holes_ = 0;
    std::uint16_t bonus_ramps_ = 0;
    std::uint8_t left_lane_msg_toggle_ = 0;
    std::uint8_t gate_timer_ = 0;
    std::uint16_t bonus_left_lanes_ = 0;
    bool original_ball_cycle_ = false;
    // DS 0x0B2D: a ball lost at the score it started with is played again.
    std::uint32_t ball_start_score_ = 0;
    std::uint8_t palette_dim_passes_ = 0;
    // The blocking end-of-game loops: PRESS ENTER, five dimming passes, GAME OVER, SCORES.
    enum class FinalScreen : std::uint8_t { none, prompt, fade, game_over, scores, leaving };
    FinalScreen final_screen_ = FinalScreen::none;
    std::uint16_t final_frames_ = 0; // Frames spent in the current one.
    enum class FinalKey : std::uint8_t { wait_release, wait_press, pressed };
    FinalKey final_key_ = FinalKey::wait_press;
    // The pause (cs:0DCB) and quit (cs:13DD) screens, which stop a frame half-way.
    enum class Interruption : std::uint8_t {
        none,
        pause_held,  // Until P is no longer the last key,
        pause_idle,  // then until any key goes down,
        pause_leave, // and up again.
        quit,        // QUIT? [Y/N].
        quit_no,     // Two frames without the text, then the game goes on.
        quit_yes,    // Eighteen dimming passes, then the game is left.
        tracking,      // BALL TRACKING SPEED, until S, F or I.
        tracking_done, // Two frames without the text, then the game goes on.
        intro_fade,
        intro_scroll,
    };
    Interruption interruption_ = Interruption::none;
    std::uint8_t interruption_frames_ = 0;
    std::optional<FramePoint> resume_point_;
    bool add_ball_ = false;
    bool left_game_ = false;
    bool sound_on_ = true; // DS 0x679A, 0x6799.
    bool music_on_ = true;
    std::uint8_t key_delay_ = 20; // DS 0x0A, shared by the option keys.
    // The table view: DS 0x6A38 follows the balls at speed 0x5873 (0 jumps), 0x5883 is the
    // row chosen with the arrows, 0x0B32 the lowest ball row the view can centre.
    std::uint16_t scroll_ = 178;
    std::uint16_t manual_scroll_ = 0;
    std::uint16_t view_scroll_ = 178;
    std::uint16_t lowest_row_ = 298;
    std::uint8_t tracking_ = 2;
    // Enter: DS 0x0B35, 0x0B34 (one hides, two shows) and 0x0B36.
    bool panel_wanted_ = true;
    std::uint8_t panel_motion_ = 0;
    std::uint16_t split_line_ = 0x1b9;
    // DS 0x35, 0x37: the hints shown before the first launch; zero ends them.
    std::uint16_t hint_ = 1;
    std::uint16_t hint_frames_ = 121;
    // The demo's hands: DS 0x0B, 0x34, 0x18.., 0x26.. and the two flipper keys.
    std::uint8_t demo_hold_ = 0;
    std::uint8_t demo_still_ = 0;
    std::array<std::uint16_t, 3> demo_x_{};
    std::array<std::uint16_t, 3> demo_y_{};
    std::uint8_t demo_flippers_ = 0;
    bool bonus_visible_ = false;
    // The plunger must be seen up before it can answer PRESS ENTER or restart.
    bool continue_armed_ = false;
    bool diverter_outside_available_ = true;

    bool presentation_enabled_ = false;
    bool flipper_lane_rotation_enabled_ = false;
    bool flip_lane_latch_ = false;
    bool strict_dmd_ = false;
    Ep1DmdKernel dmd_{};
    Ep1PresentationData presentation_data_{};
    std::vector<std::uint8_t> ds_{};
    // The players' own copies of DS 5A6C..5ADF. Only the lamp bytes are read from them:
    // the rest of the block lives in players_.
    static constexpr std::size_t player_block_address = 0x5a6c;
    static constexpr std::size_t player_block_size = 0x74;
    std::array<std::array<std::uint8_t, player_block_size>, 4> player_blocks_{};
    PresentationState presentation_{};
    std::uint8_t lamp_flash_slot_ = 0; // Original's one-based slot; zero is idle.
    std::uint8_t lamp_flash_frames_ = 0;

    // Avoid thousands of identical unsupported-pixel records in long traces.
    std::set<std::pair<std::string_view, std::uint32_t>> unsupported_reported_;
};

} // namespace epic::game
