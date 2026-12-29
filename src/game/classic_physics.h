// Integer-only deterministic classic physics for the legacy EP1 scope, the
// bounded EP2/EP13 sandboxes and the explicit EP7 M2f flat-wall opt-in.
// Physics/rules are OFF by default and preserve the M2 scenario contract. An
// optional non-owning RulesRuntime enables the explicitly limited EP1 M3a/M3b/M3c/M3d/M3e/M3f/M3h/M3i/M3j game
// slice; it is not a complete or faithful EP1 game. EP13 lockout and unreachable
// gate branches remain limitations, not dynamically validated behavior.
// Arithmetic and control flow are adapted from the GPL-3.0-or-later Epic
// Pinball HD ClassicEngine.swift reference and the static table documentation.
#pragma once

#include "engine/physics_data.h"
#include "game/rules.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <vector>

namespace epic::game {

std::uint16_t bits16(std::int16_t value) noexcept;
std::int16_t from_bits16(std::uint16_t value) noexcept;
std::int16_t wrap_add16(std::int16_t left, std::int16_t right) noexcept;
std::int16_t wrap_sub16(std::int16_t left, std::int16_t right) noexcept;
std::int16_t wrap_mul16(std::int16_t left, std::int16_t right) noexcept;
std::int16_t wrap_neg16(std::int16_t value) noexcept;

class ClassicPhysics;
struct Ep1RulesTestAccess;

enum class Ep1OutsideWriteTarget : std::uint8_t {
    graphics_bit_reverse_e6,
    unavailable,
};

// A validated 15-store diverter plan: 14 full-linear playfield bytes and one
// independent graphics bit-reverse byte. The outside store occurs after the
// first outside_after playfield stores. commit is nonthrowing after make.
// The plan is non-owning: commit immediately while the engine is alive and has
// not moved. Semantic write validation does not cover unrelated event allocations.
class Ep1DiverterWritePlan {
public:
    static constexpr std::size_t playfield_offset_count = 14;
    static constexpr std::uint32_t outside_half = 1U;
    static constexpr std::uint32_t outside_raw_offset = 65263U;
    static constexpr std::uint32_t outside_linear_key = 129263U;

    static std::optional<Ep1DiverterWritePlan> make(
        ClassicPhysics& physics, std::span<const std::uint32_t> linear_offsets,
        std::size_t outside_after, Ep1OutsideWriteTarget target) noexcept;
    void commit(std::uint8_t value) const noexcept;

private:
    Ep1DiverterWritePlan() = default;

    ClassicPhysics* physics_ = nullptr;
    std::array<std::uint32_t, playfield_offset_count> offsets_{};
    std::size_t outside_after_ = 0;
};

struct Ep1DiverterJournalEntry {
    std::uint32_t offset = 0;
    bool outside = false;
    bool operator==(const Ep1DiverterJournalEntry&) const = default;
};

struct BallState {
    std::uint16_t active = 0;
    std::int16_t x = 0;
    std::int16_t y = 0;
    std::int16_t vx = 0;   // 1/128 pixel per physics step, y down positive.
    std::int16_t vy = 0;
    std::int16_t accx = 0; // Signed 16-bit sub-pixel accumulator, 1/128 pixel.
    std::int16_t accy = 0;
    std::uint8_t layer = 0;

    BallState() = default;
    BallState(std::int16_t x_value, std::int16_t y_value, std::int16_t vx_value = 0,
              std::int16_t vy_value = 0, std::int16_t accx_value = 0,
              std::int16_t accy_value = 0, std::uint8_t layer_value = 0)
        : active(1), x(x_value), y(y_value), vx(vx_value), vy(vy_value), accx(accx_value),
          accy(accy_value), layer(layer_value) {}
    bool operator==(const BallState&) const = default;
};

struct AuxiliaryRuleVariable {
    std::uint16_t address = 0;
    std::uint8_t size = 0;
    std::uint16_t value = 0;
    bool operator==(const AuxiliaryRuleVariable&) const = default;
};

struct FlipperGroupState {
    std::int16_t angle = 0; // 0 = fully up, 9 = rest for EP1.
    std::int16_t drawn = 0;
    bool moving = false;    // True only when the last update moved the flipper up.
    bool operator==(const FlipperGroupState&) const = default;
};

enum class InputBit : std::uint8_t {
    left = 1,
    right = 2,
    plunger = 4,
    nudge_a = 8,
    nudge_b = 16,
    space = 32,
    enter = 64, // Only the original's end-of-game prompt reads it.
};

// The last key event, like the original's cs:029B: the key while it is down, none once any
// key goes up.
enum class InputKey : std::uint8_t {
    none,
    pause,    // P.
    quit,     // Escape, Q.
    yes,      // Y, Z.
    no,       // N, J.
    add_ball, // B, read by the quit screen only.
    tracking, // T.
    music,    // M.
    sound,    // S; the slow answer to T.
    fast,     // F, answers T.
    instant,  // I, answers T.
    panel,    // Enter.
    other,
};

struct FrameInput {
    std::uint8_t bits = 0;
    InputKey key = InputKey::none;
    bool view_up = false; // The arrow keys, held.
    bool view_down = false;
    constexpr FrameInput() = default;
    constexpr explicit FrameInput(const std::uint8_t value) : bits(value) {}
    constexpr explicit FrameInput(const InputKey value) : key(value) {}
    constexpr explicit FrameInput(const InputBit bit) : bits(static_cast<std::uint8_t>(bit)) {}
    constexpr bool contains(const InputBit bit) const noexcept {
        return (bits & static_cast<std::uint8_t>(bit)) != 0;
    }
    bool operator==(const FrameInput&) const = default;
};

constexpr FrameInput operator|(const FrameInput left, const FrameInput right) noexcept {
    FrameInput result(static_cast<std::uint8_t>(left.bits | right.bits));
    result.key = left.key != InputKey::none ? left.key : right.key;
    result.view_up = left.view_up || right.view_up;
    result.view_down = left.view_down || right.view_down;
    return result;
}

struct ResponseRecord {
    std::size_t ball = 0;
    std::uint8_t direction = 0;
    bool first = false;
    std::uint8_t flipper_contact = 0;
    std::uint8_t kick = 0;
    bool operator==(const ResponseRecord&) const = default;
};

struct StepReport {
    bool collided = false;
    std::optional<std::uint8_t> first_direction;
    std::optional<std::uint8_t> last_direction;
    std::optional<std::uint8_t> ball0_first_direction;
    std::uint32_t responses = 0; // Wall-loop responses; log also includes ball-ball responses.
    std::uint32_t ball_ball_responses = 0;
    std::uint32_t probe_calls = 0;
    std::uint32_t probe_hits = 0;
    std::uint32_t loop_guard_trips = 0;
    std::uint32_t divide_faults = 0;
    // Sensor work occurs in frame_logic and is reported with the following
    // physics step (step 0 in run_frame). All are zero when rules are OFF.
    std::uint32_t sensor_candidates = 0;
    std::uint32_t sensor_dispatched = 0;
    std::uint32_t sensor_handled = 0;
    std::array<std::uint32_t, engine::physics_ball_slot_count> ball_responses{};
    std::vector<ResponseRecord> log;
    std::vector<RuleEvent> rule_events;
    std::vector<SoundPlay> sound_plays; // Not written to traces.
    bool operator==(const StepReport&) const = default;
};

class ClassicPhysics {
public:
    static constexpr std::uint32_t maximum_response_iterations = engine::physics_default_response_limit;
    using StepCallback = std::function<void(std::uint64_t frame, unsigned step, const StepReport& report)>;

    struct DivisionResult {
        std::int16_t quotient = 0;
        bool fault = false;
        bool operator==(const DivisionResult&) const = default;
    };

    struct Reflection {
        std::int16_t a = 0;
        std::int32_t p = 0;
        std::int16_t b = 0;
        std::int16_t d = 0;
        std::int16_t e = 0;
        std::int16_t wx = 0;
        std::int16_t wy = 0;
        std::int16_t dvx = 0;
        std::int16_t dvy = 0;
        unsigned faults = 0;
        bool operator==(const Reflection&) const = default;
    };

    enum class ExecutionScope : std::uint8_t {
        validated_table,
        flat_wall_only,
        // Only for a complete game: the table's own rules must be attached.
        table_rules,
    };
    // The tables whose particular physics is written, for ExecutionScope::table_rules.
    static bool supports_table_rules(int table) noexcept;

    explicit ClassicPhysics(engine::PhysicsData data,
                            ExecutionScope scope = ExecutionScope::validated_table);
    ExecutionScope execution_scope() const noexcept { return execution_scope_; }

    // Static routines are public for synthetic golden tests.
    static bool integrate_axis(std::int16_t& position, std::int16_t& accumulator,
                               std::int16_t velocity, int positive_cap, int negative_cap,
                               std::int16_t positive_clamp, std::int16_t negative_clamp) noexcept;
    static std::uint8_t contact_direction(std::span<const std::uint8_t> hits);
    static DivisionResult idiv16(std::int32_t dividend, std::int16_t divisor) noexcept;
    static Reflection reflect(std::int16_t vx, std::int16_t vy, std::int16_t nx, std::int16_t ny,
                              std::int16_t div_x, std::int16_t div_y) noexcept;
    static int sprite_frame(int angle, int frame_count) noexcept;
    // Sorted unique offsets used by redraw so repeated source pixels are written
    // once per old/new outline. Public for synthetic outline golden tests.
    static std::vector<std::uint32_t> unique_outline_offsets(std::vector<std::uint32_t> offsets);

    void reset_to_power_on();
    void reset_to_rest();
    void serve_ball();
    void set_flipper_angle(std::size_t group, int angle);
    void flipper_update();
    void frame_logic();
    void physics_step();
    // Main-loop work runs once before step 0, then exactly three steps run.
    void run_frame(const StepCallback& callback = {});

    // Optional rules, which must belong to the same table. The runtime is non-owning and must
    // outlive the attachment.
    void attach_rules(RulesRuntime* rules);
    void detach_rules() noexcept { rules_ = nullptr; }
    RulesRuntime* rules() noexcept { return rules_; }
    const RulesRuntime* rules() const noexcept { return rules_; }

    void set_ball(std::size_t index, const BallState& ball);
    void set_input(FrameInput input) noexcept { input_ = input; }
    void set_parameters(const std::array<std::int16_t, 10>& parameters);
    void set_tilted(const bool tilted) noexcept { tilted_ = tilted; }
    void set_kicker_cooldown(const std::uint8_t cooldown) noexcept { kicker_cooldown_ = cooldown; }
    void set_sensor_lockout(const std::uint8_t lockout) noexcept { sensor_lockout_ = lockout; }
    // EP8 weakens its bumpers' kick at one level, and waits after a drained ball.
    void set_kick_strength(const std::uint8_t strength) noexcept { kick_strength_ = strength; }
    void set_serve_delay(const std::uint8_t frames) noexcept { serve_delay_ = frames; }
    // The targets and gates that some tables put on their collision map, under table_rules only.
    void write_collision_pixel(std::size_t linear, std::uint8_t value);
    void set_sensor_cooldown(const std::uint8_t cooldown) noexcept { sensor_cooldown_ = cooldown; }
    void set_extra_gravity(std::int16_t gravity);
    void set_serve_on_empty(bool enabled);
    void set_max_response_iterations(std::uint32_t limit);
    std::optional<std::uint16_t> rule_variable(std::uint16_t address) const noexcept;
    void set_rule_variable(std::uint16_t address, std::uint16_t value);
    std::span<const AuxiliaryRuleVariable> rule_variables() const noexcept {
        return {rule_variables_.data(), rule_variable_count_};
    }

    const engine::PhysicsData& data() const noexcept { return data_; }
    const std::vector<std::uint8_t>& collision_buffer() const noexcept { return buffer_; }
    // Independent model of graphics bit-reverse entry E6, not a collision byte.
    // 0x67 is the documented initialization-pass value; live reset policy is unknown.
    std::uint8_t ep1_diverter_outside_value() const noexcept { return ep1_diverter_outside_; }
    // EP1 rule-driven collision edits only. All offsets are validated before
    // the first write; at most 64 pixels per call, with no partial write on error.
    void write_ep1_collision_pixels(std::span<const std::uint32_t> linear_offsets,
                                    std::uint8_t value);
    const std::array<BallState, engine::physics_ball_slot_count>& balls() const noexcept { return balls_; }
    const std::vector<FlipperGroupState>& flippers() const noexcept { return groups_; }
    const std::array<std::int16_t, 10>& parameters() const noexcept { return params_; }
    FrameInput input() const noexcept { return input_; }
    const StepReport& last_step() const noexcept { return last_step_; }
    std::uint64_t frame_count() const noexcept { return frame_count_; }
    std::uint64_t step_count() const noexcept { return step_count_; }
    std::uint64_t divide_faults() const noexcept { return divide_faults_; }
    std::uint64_t loop_guard_trips() const noexcept { return loop_guard_trips_; }
    std::uint32_t max_response_iterations() const noexcept { return max_response_iterations_; }
    bool serve_on_empty() const noexcept { return serve_on_empty_; }
    bool flat_wall_drained() const noexcept { return flat_wall_drained_; }
    bool collided_this_step() const noexcept { return collided_this_step_; }
    std::uint8_t flipper_contact() const noexcept { return flipper_contact_; }
    std::uint8_t kick_strength() const noexcept { return kick_strength_; }
    std::uint8_t kicker_cooldown() const noexcept { return kicker_cooldown_; }
    std::uint8_t contact_dir() const noexcept { return contact_dir_; }
    std::uint8_t contact_dir_opposite() const noexcept { return contact_dir_opp_; }
    std::int16_t response_dvx() const noexcept { return cr_dvx_; }
    std::int16_t response_dvy() const noexcept { return cr_dvy_; }
    std::uint8_t nudge_timer() const noexcept { return nudge_timer_; }
    std::uint8_t tilt_meter() const noexcept { return tilt_meter_; }
    bool tilted() const noexcept { return tilted_; }
    std::uint16_t plunger_charge() const noexcept { return plunger_charge_; }
    std::uint8_t serve_delay() const noexcept { return serve_delay_; }
    std::int16_t extra_gravity() const noexcept { return extra_gravity_; }
    std::uint8_t sensor_lockout() const noexcept { return sensor_lockout_; }
    std::uint8_t sensor_cooldown() const noexcept { return sensor_cooldown_; }
    std::uint64_t sensor_candidates_total() const noexcept { return sensor_candidates_total_; }
    std::uint64_t sensor_dispatched_total() const noexcept { return sensor_dispatched_total_; }
    std::uint64_t sensor_handled_total() const noexcept { return sensor_handled_total_; }

    // Ball template with same-layer occluders composited over it, for the WIP BMP.
    std::vector<std::uint8_t> composited_ball_pixels(std::size_t index) const;

private:
    friend class Ep1DiverterWritePlan;
    friend struct Ep1RulesTestAccess;

    void validate_flat_wall_state();
    void integrate(std::size_t index);
    void probe(std::size_t index);
    void collision_response(std::size_t index);
    void kicker_hit(std::size_t index, std::uint8_t contact);
    void flipper_update_unchecked();
    void redraw(std::size_t group);
    void drain_check();
    void drain_transfer();
    void move_slot(std::size_t source, std::size_t destination);
    void clear_rule_variable(std::uint16_t address) noexcept;
    void sync_extra_gravity_rule_variable() noexcept;
    void plunger_lane();
    void launch_flag_plunger();
    bool any_ball_in_play() const noexcept;
    std::uint8_t dynamic_threshold(const engine::RuntimeThresholdData& threshold) const noexcept;
    engine::OcclusionClass occlusion_class(std::uint8_t layer, std::uint8_t value) const noexcept;
    const std::array<engine::WallClass, 256>& wall_classes(std::uint8_t layer) const noexcept;
    void nudge_tilt();
    // Both return false when the rules stopped the frame there.
    bool frame_logic_until_nudge();
    bool read_frame_keys(FramePoint point);
    void apply_gravity(std::size_t index);
    void gravity();
    void pixel_scan(SensorContext& context);
    void collect_rule_events();
    void ball_ball_checks();
    void ball_ball(std::size_t first, std::size_t second);
    std::uint8_t pixel(std::int64_t linear) const noexcept;

    engine::PhysicsData data_;
    ExecutionScope execution_scope_ = ExecutionScope::validated_table;
    std::vector<std::uint8_t> buffer_;
    // Deliberately not reset with the collision buffer: original graphics
    // reset/reinitialization behavior has not been established.
    std::uint8_t ep1_diverter_outside_ = 0x67;
    // Narrow test-access journal; disabled unless explicitly enabled by tests.
    std::array<Ep1DiverterJournalEntry, 15> ep1_diverter_journal_{};
    std::size_t ep1_diverter_journal_count_ = 0;
    bool ep1_diverter_journal_enabled_ = false;
    std::array<BallState, engine::physics_ball_slot_count> balls_{};
    std::array<AuxiliaryRuleVariable, engine::physics_max_rule_variables> rule_variables_{};
    std::size_t rule_variable_count_ = 0;
    std::vector<FlipperGroupState> groups_;
    std::array<std::int16_t, 10> params_{};
    FrameInput input_{};
    bool collided_this_step_ = false;
    std::uint8_t flipper_contact_ = 0;
    std::uint8_t kick_strength_ = 0;
    std::uint8_t kicker_cooldown_ = 0;
    std::uint8_t contact_dir_ = 0;
    std::uint8_t contact_dir_opp_ = 0;
    std::int16_t cr_dvx_ = 0;
    std::int16_t cr_dvy_ = 0;
    std::vector<std::uint8_t> hit_list_;
    std::vector<ResponseRecord> response_log_;
    std::uint8_t nudge_timer_ = 0;
    std::uint8_t tilt_meter_ = 0;
    bool tilted_ = false;
    std::uint8_t& kicker_lock() noexcept {
        return rules_ != nullptr && data_.kicker_cooldown_is_sensor_lockout ? sensor_lockout_ : kicker_cooldown_;
    }

    std::uint16_t plunger_charge_ = 0;
    std::uint8_t serve_delay_ = 0;
    std::int16_t extra_gravity_ = 0;
    RulesRuntime* rules_ = nullptr;
    std::uint8_t sensor_lockout_ = 0;
    std::array<std::uint8_t, engine::physics_ball_slot_count> ball_lockouts_{};
    std::uint8_t& sensor_lock(const std::size_t ball) noexcept {
        return data_.sensor_lockout_per_ball ? ball_lockouts_[ball] : sensor_lockout_;
    }
    std::uint8_t sensor_cooldown_ = 0;
    std::uint32_t pending_sensor_candidates_ = 0;
    std::uint32_t pending_sensor_dispatched_ = 0;
    std::uint32_t pending_sensor_handled_ = 0;
    std::uint64_t sensor_candidates_total_ = 0;
    std::uint64_t sensor_dispatched_total_ = 0;
    std::uint64_t sensor_handled_total_ = 0;
    std::vector<RuleEvent> pending_rule_events_;
    std::vector<SoundPlay> pending_sound_plays_;
    std::uint64_t frame_count_ = 0;
    std::uint64_t step_count_ = 0;
    std::uint32_t max_response_iterations_ = maximum_response_iterations;
    std::uint64_t divide_faults_ = 0;
    std::uint64_t loop_guard_trips_ = 0;
    StepReport last_step_{};
    std::uint32_t step_divide_faults_ = 0;
    std::uint32_t step_loop_guard_trips_ = 0;
    std::uint32_t step_probe_calls_ = 0;
    std::uint32_t step_probe_hits_ = 0;
    std::uint32_t step_ball_ball_responses_ = 0;
    std::array<std::uint32_t, engine::physics_ball_slot_count> step_ball_responses_{};
    bool serve_on_empty_ = true;
    bool flat_wall_drained_ = false;
};

} // namespace epic::game
