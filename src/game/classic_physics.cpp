#include "game/classic_physics.h"

#include <algorithm>
#include <bit>
#include <iterator>
#include <limits>
#include <stdexcept>
#include <utility>

namespace epic::game {
namespace {

std::uint16_t low16(const std::int32_t value) noexcept {
    return static_cast<std::uint16_t>(static_cast<std::uint32_t>(value));
}

std::int32_t wrap_add32(const std::int32_t left, const std::int32_t right) noexcept {
    const std::uint32_t sum = static_cast<std::uint32_t>(left) + static_cast<std::uint32_t>(right);
    return std::bit_cast<std::int32_t>(sum);
}

std::uint8_t wrap_add8(const std::uint8_t left, const std::uint8_t right) noexcept {
    return static_cast<std::uint8_t>(static_cast<unsigned>(left) + static_cast<unsigned>(right));
}

} // namespace

std::uint16_t bits16(const std::int16_t value) noexcept {
    return std::bit_cast<std::uint16_t>(value);
}

std::int16_t from_bits16(const std::uint16_t value) noexcept {
    return std::bit_cast<std::int16_t>(value);
}

std::int16_t wrap_add16(const std::int16_t left, const std::int16_t right) noexcept {
    return from_bits16(static_cast<std::uint16_t>(static_cast<unsigned>(bits16(left)) + bits16(right)));
}

std::int16_t wrap_sub16(const std::int16_t left, const std::int16_t right) noexcept {
    return from_bits16(static_cast<std::uint16_t>(static_cast<std::uint32_t>(bits16(left)) -
                                                  static_cast<std::uint32_t>(bits16(right))));
}

std::int16_t wrap_mul16(const std::int16_t left, const std::int16_t right) noexcept {
    const std::uint32_t product = static_cast<std::uint32_t>(bits16(left)) * bits16(right);
    return from_bits16(static_cast<std::uint16_t>(product));
}

std::int16_t wrap_neg16(const std::int16_t value) noexcept {
    return from_bits16(static_cast<std::uint16_t>(0U - static_cast<unsigned>(bits16(value))));
}

bool ClassicPhysics::supports_table_rules(const int table) noexcept { return table >= 1 && table <= 13; }

ClassicPhysics::ClassicPhysics(engine::PhysicsData data, const ExecutionScope scope)
    : data_(std::move(data)), execution_scope_(scope) {
    engine::validate_physics_data(data_);
    const bool default_scope = scope == ExecutionScope::validated_table;
    const bool legacy_ep1 = default_scope && data_.table == 1 &&
                            data_.capabilities.level == engine::PhysicsValidationLevel::ep1_validated &&
                            data_.capabilities.validated_table == 1;
    const bool bounded_sandbox = default_scope && (data_.table == 2 || data_.table == 13) &&
                                 data_.capabilities.level == engine::PhysicsValidationLevel::sandbox_validated &&
                                 data_.capabilities.validated_table == data_.table;
    const bool ep7_flat_wall = scope == ExecutionScope::flat_wall_only && data_.table == 7 &&
                               data_.capabilities.level == engine::PhysicsValidationLevel::sandbox_validated &&
                               data_.capabilities.validated_table == 7 &&
                               std::string_view(data_.capabilities.validated_scope) == engine::ep7_flat_wall_scope;
    const bool table_game = scope == ExecutionScope::table_rules && supports_table_rules(data_.table);
    if (!legacy_ep1 && !bounded_sandbox && !ep7_flat_wall && !table_game) {
        std::string message;
        if (data_.table == 7 && default_scope &&
            data_.capabilities.level == engine::PhysicsValidationLevel::sandbox_validated) {
            message = "ClassicPhysics EP7 refused: explicit ExecutionScope::flat_wall_only is required "
                      "for the M2f headless scope";
        } else if (scope == ExecutionScope::flat_wall_only) {
            message = "ClassicPhysics flat_wall_only refused for EP" + std::to_string(data_.table) +
                      ": this opt-in is reserved for the exact EP7 M2f scope";
        } else {
            message = "ClassicPhysics scenario refused for EP" + std::to_string(data_.table) +
                      ": level '" +
                      engine::physics_validation_level_name(data_.capabilities.level) +
                      "' is not approved for execution; only EP1 'ep1_validated', the default EP2/EP13 "
                      "sandboxes and the explicit EP7 M2f flat-wall opt-in can run";
        }
        message += "\nRequired capabilities not validated:";
        if (data_.capabilities.required_unvalidated_features.empty()) {
            message += "\n  - classic scenario behavior for this table";
        } else {
            for (const auto& feature : data_.capabilities.required_unvalidated_features) {
                message += "\n  - " + feature;
            }
        }
        message += "\nUnavailable data:";
        if (data_.capabilities.unavailable_data.empty()) {
            message += "\n  - none";
        } else {
            for (const auto& limitation : data_.capabilities.unavailable_data) {
                message += "\n  - " + limitation.feature + ": " + limitation.reason;
            }
        }
        throw std::invalid_argument(message);
    }
    buffer_ = data_.initial_collision_buffer;
    hit_list_.reserve(64);
    response_log_.reserve(64);
    reset_to_power_on();
}

void ClassicPhysics::attach_rules(RulesRuntime* rules) {
    const bool ep1 = data_.table == 1 && data_.capabilities.level == engine::PhysicsValidationLevel::ep1_validated &&
                     data_.capabilities.validated_table == 1;
    if (rules != nullptr && rules->table() != data_.table && !(ep1 && rules->table() == 0)) {
        throw std::invalid_argument("These rules do not belong to EP" + std::to_string(data_.table));
    }
    rules_ = rules;
    sensor_lockout_ = 0;
    ball_lockouts_.fill(0);
    sensor_cooldown_ = 0;
    pending_sensor_candidates_ = 0;
    pending_sensor_dispatched_ = 0;
    pending_sensor_handled_ = 0;
    sensor_candidates_total_ = 0;
    sensor_dispatched_total_ = 0;
    sensor_handled_total_ = 0;
    pending_rule_events_.clear();
    if (rules_ != nullptr) {
        rules_->reset();
        collect_rule_events();
    }
}

bool ClassicPhysics::integrate_axis(std::int16_t& position, std::int16_t& accumulator,
                                    const std::int16_t velocity, const int positive_cap,
                                    const int negative_cap, const std::int16_t positive_clamp,
                                    const std::int16_t negative_clamp) noexcept {
    accumulator = wrap_add16(accumulator, velocity);
    if (accumulator >= 0) {
        std::uint16_t move = static_cast<std::uint16_t>(bits16(accumulator) >> 7U);
        if (move > static_cast<std::uint16_t>(positive_cap)) {
            move = static_cast<std::uint16_t>(positive_cap);
            if (accumulator > positive_clamp) {
                accumulator = positive_clamp;
            }
        }
        position = wrap_add16(position, from_bits16(move));
        accumulator = wrap_sub16(accumulator,
                                 from_bits16(static_cast<std::uint16_t>(static_cast<std::uint32_t>(move) << 7U)));
        return false;
    }

    std::uint16_t move = static_cast<std::uint16_t>(bits16(wrap_neg16(accumulator)) >> 7U);
    if (move > static_cast<std::uint16_t>(negative_cap)) {
        move = static_cast<std::uint16_t>(negative_cap);
        if (accumulator < negative_clamp) {
            accumulator = negative_clamp;
        }
    }
    position = wrap_sub16(position, from_bits16(move));
    accumulator = wrap_add16(accumulator,
                             from_bits16(static_cast<std::uint16_t>(static_cast<std::uint32_t>(move) << 7U)));
    return true;
}

std::uint8_t ClassicPhysics::contact_direction(const std::span<const std::uint8_t> hits) {
    if (hits.empty()) {
        throw std::invalid_argument("contact_direction requires at least one probe hit");
    }
    std::uint8_t low = hits.back();
    std::uint8_t high = low;
    for (const std::uint8_t hit : hits) {
        if (hit == 0 || hit > 48) {
            throw std::invalid_argument("contact_direction probe indices must be in 1..48");
        }
        low = std::min(low, hit);
        high = std::max(high, hit);
    }
    if (low == 1 && high == 48) {
        // Deliberate EP1 quirk: with 48->1 recording order this returns 48,
        // rather than computing a true circular average.
        const std::uint8_t first = hits.front();
        const std::uint8_t last = hits.back();
        std::uint8_t half = static_cast<std::uint8_t>(static_cast<unsigned>(first) + 48U - last);
        half = static_cast<std::uint8_t>(half >> 1U);
        std::uint8_t direction = static_cast<std::uint8_t>(last + half);
        if (direction > 48) {
            direction = static_cast<std::uint8_t>(direction - 48U);
        }
        return direction;
    }
    int span = static_cast<int>(high) - low;
    if (span > 24) {
        span >>= 1;
        int direction = static_cast<int>(low) + span + 24;
        if (direction > 48) {
            direction -= 48;
        }
        return static_cast<std::uint8_t>(direction);
    }
    span >>= 1;
    return static_cast<std::uint8_t>(low + span);
}

ClassicPhysics::DivisionResult ClassicPhysics::idiv16(const std::int32_t dividend,
                                                      const std::int16_t divisor) noexcept {
    if (divisor == 0) {
        return {0, true};
    }
    if (dividend == std::numeric_limits<std::int32_t>::min() && divisor == -1) {
        return {from_bits16(low16(dividend)), true};
    }
    const std::int32_t quotient = dividend / static_cast<std::int32_t>(divisor); // Truncates toward zero.
    const bool fault = quotient < std::numeric_limits<std::int16_t>::min() ||
                       quotient > std::numeric_limits<std::int16_t>::max();
    return {from_bits16(low16(quotient)), fault};
}

ClassicPhysics::Reflection ClassicPhysics::reflect(const std::int16_t vx, const std::int16_t vy,
                                                   const std::int16_t nx, const std::int16_t ny,
                                                   const std::int16_t div_x,
                                                   const std::int16_t div_y) noexcept {
    Reflection result;
    const auto divide = [&result](const std::int32_t dividend, const std::int16_t divisor) {
        const auto division = idiv16(dividend, divisor);
        result.faults += division.fault ? 1U : 0U;
        return division.quotient;
    };

    // The low-word store before each idiv is intentional: it is not equivalent
    // to dividing the full 32-bit product on all inputs.
    result.a = divide(static_cast<std::int32_t>(from_bits16(low16(64 * static_cast<std::int32_t>(nx)))), ny);
    result.p = wrap_add32(static_cast<std::int32_t>(result.a) * static_cast<std::int32_t>(vx),
                          static_cast<std::int32_t>(vy) * 64);
    result.b = divide(static_cast<std::int32_t>(from_bits16(low16(64 * static_cast<std::int32_t>(ny)))), nx);
    result.d = wrap_add16(result.b, result.a);
    if (result.d == 0) {
        result.d = 1;
    }
    result.wx = wrap_neg16(divide(result.p, result.d));

    const std::int16_t nx_squared =
        from_bits16(low16(static_cast<std::int32_t>(nx) * static_cast<std::int32_t>(nx)));
    const std::int16_t ny_squared =
        from_bits16(low16(static_cast<std::int32_t>(ny) * static_cast<std::int32_t>(ny)));
    const std::int32_t numerator = static_cast<std::int32_t>(nx_squared) * 16;
    // EP1 uses 16*nx^2 (not the symmetric 64*nx^2), and the ny^2==1
    // instruction path leaves E=0x7FF8.
    result.e = ny_squared == 1
                   ? static_cast<std::int16_t>(0x7ff8)
                   : wrap_add16(divide(numerator, ny_squared), static_cast<std::int16_t>(64));
    result.wy = wrap_neg16(divide(result.p, result.e));
    result.dvx = divide(static_cast<std::int32_t>(result.wx) * 20, div_x);
    result.dvy = divide(static_cast<std::int32_t>(result.wy) * 20, div_y);
    return result;
}

int ClassicPhysics::sprite_frame(const int angle, const int frame_count) noexcept {
    if (frame_count <= 0) {
        return 0;
    }
    return std::max(0, std::min(frame_count - 1, (angle + 2) / 3));
}

std::vector<std::uint32_t> ClassicPhysics::unique_outline_offsets(std::vector<std::uint32_t> offsets) {
    std::sort(offsets.begin(), offsets.end());
    offsets.erase(std::unique(offsets.begin(), offsets.end()), offsets.end());
    return offsets;
}

void ClassicPhysics::reset_to_power_on() {
    buffer_ = data_.initial_collision_buffer;
    for (std::size_t index = 0; index < balls_.size(); ++index) {
        const auto& initial = data_.initial_balls[index];
        balls_[index] = BallState{initial.x, initial.y, initial.vx, initial.vy,
                                  initial.accx, initial.accy, initial.layer};
        balls_[index].active = initial.active;
    }
    rule_variables_.fill(AuxiliaryRuleVariable{});
    rule_variable_count_ = data_.rule_variables.size();
    for (std::size_t index = 0; index < rule_variable_count_; ++index) {
        const auto& initial = data_.rule_variables[index];
        rule_variables_[index] = {initial.address, initial.size, initial.initial};
    }
    groups_.clear();
    groups_.reserve(data_.flipper_groups.size());
    for (const auto& group : data_.flipper_groups) {
        groups_.push_back({group.initial_angle, group.initial_drawn, false});
    }
    params_ = data_.parameters;
    collided_this_step_ = false;
    flipper_contact_ = 0;
    kick_strength_ = 0;
    kicker_cooldown_ = 0;
    contact_dir_ = 0;
    contact_dir_opp_ = 0;
    cr_dvx_ = 0;
    cr_dvy_ = 0;
    hit_list_.clear();
    response_log_.clear();
    nudge_timer_ = 0;
    tilt_meter_ = 0;
    tilted_ = false;
    plunger_charge_ = 0;
    serve_delay_ = 0;
    flat_wall_drained_ = false;
    extra_gravity_ = data_.extra_gravity_initial;
    sync_extra_gravity_rule_variable();
    sensor_lockout_ = 0;
    ball_lockouts_.fill(0);
    sensor_cooldown_ = 0;
    pending_sensor_candidates_ = 0;
    pending_sensor_dispatched_ = 0;
    pending_sensor_handled_ = 0;
    sensor_candidates_total_ = 0;
    sensor_dispatched_total_ = 0;
    sensor_handled_total_ = 0;
    pending_rule_events_.clear();
    frame_count_ = 0;
    step_count_ = 0;
    divide_faults_ = 0;
    loop_guard_trips_ = 0;
    last_step_ = StepReport{};
    step_divide_faults_ = 0;
    step_loop_guard_trips_ = 0;
    step_probe_calls_ = 0;
    step_probe_hits_ = 0;
    step_ball_ball_responses_ = 0;
    step_ball_responses_.fill(0);
    if (rules_ != nullptr) {
        rules_->reset();
        collect_rule_events();
    }
}

void ClassicPhysics::reset_to_rest() {
    reset_to_power_on();
    const FrameInput saved = input_;
    input_ = FrameInput{};
    for (unsigned iteration = 0; iteration < 16; ++iteration) {
        bool needs_work = false;
        for (std::size_t index = 0; index < groups_.size(); ++index) {
            needs_work = needs_work || groups_[index].angle != data_.flipper_groups[index].rest_angle;
        }
        if (!needs_work) {
            break;
        }
        flipper_update_unchecked();
    }
    input_ = saved;
    for (auto& group : groups_) {
        group.moving = false;
    }
}

void ClassicPhysics::set_serve_on_empty(const bool enabled) {
    if (execution_scope_ == ExecutionScope::flat_wall_only && enabled) {
        throw std::invalid_argument("EP7 M2f flat_wall_only requires serve_on_empty=false");
    }
    serve_on_empty_ = enabled;
}

void ClassicPhysics::serve_ball() {
    if (execution_scope_ == ExecutionScope::flat_wall_only) {
        throw std::logic_error("EP7 M2f flat_wall_only refuses serve_ball");
    }
    auto& ball = balls_[0];
    if (data_.plunger.kind == engine::PlungerKind::launch_flag) {
        ball = BallState{}; // EP8: only the plunger puts a ball on the table.
        return;
    }
    ball.active = 1;
    ball.x = data_.serve.x;
    ball.y = data_.serve.y;
    ball.vx = data_.serve.vx;
    ball.vy = 0;
    // Accumulators are preserved. Layer is preserved unless the verified serve
    // routine has an explicit override (EP2 writes layer 1).
    if (data_.serve.has_layer_override) {
        ball.layer = data_.serve.layer;
    }
    serve_delay_ = data_.serve.delay;
}

void ClassicPhysics::set_flipper_angle(const std::size_t group, const int angle) {
    if (execution_scope_ == ExecutionScope::flat_wall_only) {
        throw std::logic_error("EP7 M2f flat_wall_only refuses flipper angle changes");
    }
    if (group >= groups_.size()) {
        throw std::out_of_range("flipper group index is out of range");
    }
    groups_[group].angle = static_cast<std::int16_t>(std::clamp(angle, 0, 9));
    redraw(group);
}

void ClassicPhysics::set_parameters(const std::array<std::int16_t, 10>& parameters) {
    if (execution_scope_ == ExecutionScope::flat_wall_only && parameters != data_.parameters) {
        throw std::invalid_argument("EP7 M2f flat_wall_only refuses parameter overrides");
    }
    params_ = parameters;
}

void ClassicPhysics::set_max_response_iterations(const std::uint32_t limit) {
    if (limit == 0 || limit > maximum_response_iterations) {
        throw std::invalid_argument("response iteration limit must be in 1..10000");
    }
    if (execution_scope_ == ExecutionScope::flat_wall_only && limit != maximum_response_iterations) {
        throw std::invalid_argument("EP7 M2f flat_wall_only refuses response-limit overrides");
    }
    max_response_iterations_ = limit;
}

std::optional<std::uint16_t> ClassicPhysics::rule_variable(const std::uint16_t address) const noexcept {
    if (rules_ != nullptr) {
        if (const auto value = rules_->variable(address)) {
            return value;
        }
    }
    const auto found = std::find_if(rule_variables_.begin(),
                                    rule_variables_.begin() + static_cast<std::ptrdiff_t>(rule_variable_count_),
                                    [address](const AuxiliaryRuleVariable& variable) {
                                        return variable.address == address;
                                    });
    if (found == rule_variables_.begin() + static_cast<std::ptrdiff_t>(rule_variable_count_)) {
        return std::nullopt;
    }
    return found->value;
}

void ClassicPhysics::set_rule_variable(const std::uint16_t address, const std::uint16_t value) {
    const auto end = rule_variables_.begin() + static_cast<std::ptrdiff_t>(rule_variable_count_);
    const auto found = std::find_if(rule_variables_.begin(), end,
                                    [address](const AuxiliaryRuleVariable& variable) {
                                        return variable.address == address;
                                    });
    if (found == end) {
        throw std::invalid_argument("Unknown auxiliary rule variable address");
    }
    if (found->size == 1 && value > 0xffU) {
        throw std::invalid_argument("Auxiliary one-byte rule variable value is out of range");
    }
    found->value = value;
    if (data_.has_extra_gravity && address == data_.extra_gravity_variable) {
        extra_gravity_ = from_bits16(value);
    }
}

std::optional<Ep1DiverterWritePlan> Ep1DiverterWritePlan::make(
    ClassicPhysics& physics, const std::span<const std::uint32_t> linear_offsets,
    const std::size_t outside_after, const Ep1OutsideWriteTarget target) noexcept {
    if (linear_offsets.size() != playfield_offset_count ||
        outside_after > linear_offsets.size() ||
        target != Ep1OutsideWriteTarget::graphics_bit_reverse_e6) {
        return std::nullopt;
    }
    const auto& data = physics.data();
    if (data.table != 1 ||
        data.capabilities.level != engine::PhysicsValidationLevel::ep1_validated ||
        data.capabilities.validated_table != 1 ||
        physics.execution_scope() != ClassicPhysics::ExecutionScope::validated_table) {
        return std::nullopt;
    }
    const auto& buffer = physics.collision_buffer();
    for (const auto offset : linear_offsets) {
        if (offset >= buffer.size()) {
            return std::nullopt;
        }
    }

    Ep1DiverterWritePlan plan;
    plan.physics_ = &physics;
    std::copy(linear_offsets.begin(), linear_offsets.end(), plan.offsets_.begin());
    plan.outside_after_ = outside_after;
    return plan;
}

void Ep1DiverterWritePlan::commit(const std::uint8_t value) const noexcept {
    if (physics_ == nullptr) {
        return;
    }
    if (physics_->ep1_diverter_journal_enabled_) {
        physics_->ep1_diverter_journal_count_ = 0;
    }
    const auto record = [this](const std::uint32_t offset, const bool outside) {
        if (!physics_->ep1_diverter_journal_enabled_) {
            return;
        }
        if (physics_->ep1_diverter_journal_count_ < physics_->ep1_diverter_journal_.size()) {
            physics_->ep1_diverter_journal_[physics_->ep1_diverter_journal_count_] = {offset, outside};
        }
        ++physics_->ep1_diverter_journal_count_;
    };
    for (std::size_t index = 0; index < outside_after_; ++index) {
        record(offsets_[index], false);
        physics_->buffer_[offsets_[index]] = value;
    }
    record(outside_linear_key, true);
    physics_->ep1_diverter_outside_ = value;
    for (std::size_t index = outside_after_; index < offsets_.size(); ++index) {
        record(offsets_[index], false);
        physics_->buffer_[offsets_[index]] = value;
    }
}

void ClassicPhysics::write_ep1_collision_pixels(const std::span<const std::uint32_t> linear_offsets,
                                                 const std::uint8_t value) {
    if (data_.table != 1 ||
        data_.capabilities.level != engine::PhysicsValidationLevel::ep1_validated ||
        data_.capabilities.validated_table != 1 ||
        execution_scope_ != ExecutionScope::validated_table) {
        throw std::invalid_argument("Collision pixel writes require the validated EP1 execution scope");
    }
    if (linear_offsets.size() > 64U) {
        throw std::invalid_argument("EP1 collision pixel write exceeds 64 offsets");
    }
    for (const auto offset : linear_offsets) {
        if (offset >= buffer_.size()) {
            throw std::out_of_range("EP1 collision pixel offset is out of range");
        }
    }
    for (const auto offset : linear_offsets) {
        buffer_[offset] = value;
    }
}

void ClassicPhysics::clear_rule_variable(const std::uint16_t address) noexcept {
    if (rules_ != nullptr) {
        rules_->clear_variable(address);
    }
    const auto end = rule_variables_.begin() + static_cast<std::ptrdiff_t>(rule_variable_count_);
    const auto found = std::find_if(rule_variables_.begin(), end,
                                    [address](const AuxiliaryRuleVariable& variable) {
                                        return variable.address == address;
                                    });
    if (found != end) {
        found->value = 0;
        if (data_.has_extra_gravity && address == data_.extra_gravity_variable) {
            extra_gravity_ = 0;
        }
    }
}

void ClassicPhysics::set_extra_gravity(const std::int16_t gravity) {
    if (execution_scope_ == ExecutionScope::flat_wall_only && gravity != 0) {
        throw std::invalid_argument("EP7 M2f flat_wall_only refuses extra-gravity overrides");
    }
    extra_gravity_ = gravity;
    sync_extra_gravity_rule_variable();
}

void ClassicPhysics::sync_extra_gravity_rule_variable() noexcept {
    if (!data_.has_extra_gravity) {
        return;
    }
    const auto end = rule_variables_.begin() + static_cast<std::ptrdiff_t>(rule_variable_count_);
    const auto found = std::find_if(rule_variables_.begin(), end,
                                    [this](const AuxiliaryRuleVariable& variable) {
                                        return variable.address == data_.extra_gravity_variable;
                                    });
    if (found != end) {
        found->value = bits16(extra_gravity_);
    }
}

void ClassicPhysics::collect_rule_events() {
    if (rules_ == nullptr) {
        return;
    }
    auto events = rules_->take_events();
    pending_rule_events_.insert(pending_rule_events_.end(),
                                std::make_move_iterator(events.begin()),
                                std::make_move_iterator(events.end()));
    const auto plays = rules_->take_sound_plays();
    pending_sound_plays_.insert(pending_sound_plays_.end(), plays.begin(), plays.end());
}

void ClassicPhysics::set_ball(const std::size_t index, const BallState& ball) {
    if (index >= balls_.size()) {
        throw std::out_of_range("ball slot index is out of range");
    }
    if (ball.active > 1 || ball.layer > 1) {
        throw std::invalid_argument("ball active and layer values must be in 0..1");
    }
    balls_[index] = ball;
}

void ClassicPhysics::run_frame(const StepCallback& callback) {
    bool executed = false;
    for (unsigned step = 0; step < data_.steps_per_frame; ++step) {
        if (execution_scope_ == ExecutionScope::flat_wall_only && flat_wall_drained_) {
            break;
        }
        if (step == 0) {
            frame_logic();
        }
        if (execution_scope_ == ExecutionScope::flat_wall_only && flat_wall_drained_) {
            break;
        }
        physics_step();
        executed = true;
        if (callback) {
            callback(frame_count_, step, last_step_);
        }
        if (execution_scope_ == ExecutionScope::flat_wall_only && flat_wall_drained_) {
            break;
        }
    }
    if (executed) {
        ++frame_count_;
    }
}

void ClassicPhysics::validate_flat_wall_state() {
    if (execution_scope_ != ExecutionScope::flat_wall_only || flat_wall_drained_) {
        return;
    }
    if (data_.table != 7) {
        throw std::logic_error("EP7 flat_wall_only state invariant lost its table identity");
    }
    if (rules_ != nullptr) {
        throw std::logic_error("EP7 M2f flat_wall_only refuses attached rules");
    }
    if (serve_on_empty_) {
        throw std::logic_error("EP7 M2f flat_wall_only requires serve_on_empty=false");
    }
    if (input_.bits != 0 || plunger_charge_ != 0 || serve_delay_ != 0 || extra_gravity_ != 0 ||
        sensor_lockout_ != 0 || sensor_cooldown_ != 0 || kicker_cooldown_ != 0 || nudge_timer_ != 0 ||
        tilt_meter_ != 0 || tilted_) {
        throw std::logic_error("EP7 M2f flat_wall_only requires zero inputs, timers and cooldowns");
    }
    if (params_ != data_.parameters) {
        throw std::logic_error("EP7 M2f flat_wall_only refuses changed parameters");
    }
    if (max_response_iterations_ != maximum_response_iterations) {
        throw std::logic_error("EP7 M2f flat_wall_only refuses a changed response limit");
    }
    if (rule_variable_count_ != 0) {
        throw std::logic_error("EP7 M2f flat_wall_only refuses auxiliary rule storage");
    }
    if (groups_.size() != data_.flipper_groups.size()) {
        throw std::logic_error("EP7 M2f flat_wall_only refuses changed flipper groups");
    }
    for (std::size_t index = 0; index < groups_.size(); ++index) {
        const auto rest = data_.flipper_groups[index].rest_angle;
        if (groups_[index].angle != rest || groups_[index].drawn != rest || groups_[index].moving) {
            throw std::logic_error("EP7 M2f flat_wall_only requires rest flipper state");
        }
    }
    if (balls_[0].active != 1 || balls_[0].layer != 0) {
        throw std::logic_error("EP7 M2f flat_wall_only requires one active layer-0 slot-0 ball");
    }
    for (std::size_t index = 1; index < balls_.size(); ++index) {
        if (balls_[index].active != 0) {
            throw std::logic_error("EP7 M2f flat_wall_only refuses additional active balls");
        }
    }
    if (bits16(balls_[0].y) >= data_.drain_y) {
        flat_wall_drained_ = true;
        return;
    }
    if (bits16(balls_[0].x) >= data_.plunger.lane_minimum_x &&
        bits16(balls_[0].y) >= data_.plunger.lane_minimum_y) {
        throw std::logic_error("EP7 M2f flat_wall_only refuses the plunger-lane region");
    }
}

void ClassicPhysics::frame_logic() {
    if (execution_scope_ == ExecutionScope::flat_wall_only) {
        validate_flat_wall_state();
        if (!flat_wall_drained_) {
            gravity();
        }
        return;
    }
    std::optional<FramePoint> resumed;
    if (rules_ != nullptr) {
        rules_->frame_start(*this);
        if (rules_->simulation_paused()) {
            rules_->paused_frame(*this);
            collect_rule_events();
            if (!rules_->simulation_paused()) {
                resumed = rules_->take_resume_point();
            }
            if (!resumed) {
                return;
            }
        }
        collect_rule_events();
    }
    if (!resumed && !frame_logic_until_nudge()) {
        return;
    }
    if (resumed != FramePoint::after_nudge) {
        nudge_tilt();
        if (!read_frame_keys(FramePoint::after_nudge)) {
            return;
        }
    }
    if (rules_ != nullptr) {
        rules_->before_gravity(*this);
        collect_rule_events();
    }
    gravity();
    if (rules_ != nullptr) {
        rules_->after_gravity(*this);
        collect_rule_events();
    }
}

bool ClassicPhysics::read_frame_keys(const FramePoint point) {
    if (rules_ == nullptr) {
        return true;
    }
    rules_->frame_keys(*this, point);
    collect_rule_events();
    return !rules_->simulation_paused();
}

bool ClassicPhysics::frame_logic_until_nudge() {
    // The reference decrements a nonzero signed 16-bit extra-gravity word once
    // per frame, before drain/plunger/gravity (not once per physics step). The
    // subtraction wraps: 1 -> 0, -1 -> -2 and INT16_MIN -> INT16_MAX.
    if (data_.gravity_extra_decay && extra_gravity_ != 0) {
        extra_gravity_ = wrap_sub16(extra_gravity_, 1);
        sync_extra_gravity_rule_variable();
    }
    // EP1 cs:06E2..0711 shares the extra-gravity range and precedes frameCounters.
    if (rules_ != nullptr) {
        rules_->frame_timers(*this);
        collect_rule_events();
    }
    // EP1 cs:09DC..0A17: skill-lane RNG precedes lockout/cooldown decrements.
    if (rules_ != nullptr) {
        rules_->frame_counters(*this);
        collect_rule_events();
    }
    // EP1 frameCounters order: sensor lockout, kicker cooldown, event cooldown.
    // The additional two decrements exist only in rules mode.
    if (rules_ != nullptr && sensor_lockout_ != 0) {
        --sensor_lockout_;
    }
    for (auto& lockout : ball_lockouts_) {
        lockout = lockout == 0 ? std::uint8_t{0} : static_cast<std::uint8_t>(lockout - 1U);
    }
    if (kicker_cooldown_ != 0) {
        --kicker_cooldown_;
    }
    if (rules_ != nullptr && sensor_cooldown_ != 0) {
        --sensor_cooldown_;
    }
    if (rules_ != nullptr) {
        rules_->mode_timer(*this); // EP1 cs:0A0D..0A14, before the drain test.
        collect_rule_events();
    }
    drain_check();
    if (rules_ != nullptr) {
        rules_->before_plunger(*this);
    }
    plunger_lane();
    if (rules_ != nullptr && rules_->simulation_paused()) {
        // The original never comes back to the rest of this frame.
        rules_->paused_frame(*this);
        collect_rule_events();
        return false;
    }
    return read_frame_keys(FramePoint::before_nudge);
}

void ClassicPhysics::drain_check() {
    unsigned empty = 0;
    bool any_drained = false;
    const std::size_t slot_count = data_.drain.slots;
    for (std::size_t index = slot_count; index-- > 0;) {
        auto& ball = balls_[index];
        if (ball.active == 0) {
            ++empty;
            continue;
        }
        if (bits16(ball.y) < data_.drain_y) {
            continue;
        }
        ball.active = 0;
        any_drained = true;
        if (data_.drain.clear_layer_on_drain) {
            ball.layer = 0;
        }
        if (data_.drain.transfer.available) {
            drain_transfer();
        }
        if (rules_ != nullptr) {
            rules_->slot_drained(*this, index);
        }
        ++empty;
    }
    if (rules_ != nullptr && any_drained) {
        rules_->drain(*this);
        collect_rule_events();
    }
    if (rules_ != nullptr) {
        const bool all_empty =
            std::none_of(balls_.begin(), balls_.begin() + static_cast<std::ptrdiff_t>(slot_count),
                         [](const BallState& ball) { return ball.active != 0; });
        // Default retains the simplified new-drain edge. The original
        // cycle evaluates the decoded empty threshold on every frame.
        const bool serve_empty = rules_->serve_when_empty_each_frame()
                                     ? data_.drain.serve_when_empty_present &&
                                           empty == data_.drain.serve_when_empty && all_empty
                                     : any_drained && all_empty;
        if (serve_empty) {
            rules_->serve_drained(*this);
            collect_rule_events();
        }
    }
    // Rules mode owns serving (three-ball M3a loop). Keep the M2 automatic
    // serve byte-for-byte and mathematically unchanged when rules are OFF.
    if (rules_ == nullptr && serve_on_empty_ && data_.drain.serve_when_empty_present &&
        empty == data_.drain.serve_when_empty) {
        serve_ball();
    }
}

void ClassicPhysics::drain_transfer() {
    const auto& transfer = data_.drain.transfer;
    std::size_t active_count = 0;
    std::size_t source = transfer.from_slots[0];
    for (const std::uint8_t candidate : transfer.from_slots) {
        if (balls_[candidate].active == 1) {
            source = candidate;
            ++active_count;
        }
    }
    if (balls_[transfer.to_slot].active == 1) {
        // EP2 cs:0AB7..0AC5: this is the only slot-0-active branch that
        // clears DS 0x0171; exactly one or two active sources do not clear it.
        if (active_count == 0 && transfer.has_rule_variable) {
            clear_rule_variable(transfer.rule_variable);
        }
        return;
    }
    if (active_count != 1) {
        return;
    }
    move_slot(source, transfer.to_slot);
    if (transfer.has_rule_variable) {
        clear_rule_variable(transfer.rule_variable);
    }
}

void ClassicPhysics::move_slot(const std::size_t source, const std::size_t destination) {
    const auto& transfer = data_.drain.transfer;
    auto& from = balls_[source];
    auto& to = balls_[destination];
    from.active = static_cast<std::uint16_t>(transfer.source_active_after);
    to.active = 1;
    // Deliberately do not copy accx/accy/layer: the destination keeps its own
    // values, matching the four word stores in EP2 cs:0A87..0AA2.
    if (transfer.copy_x) to.x = from.x;
    if (transfer.copy_y) to.y = from.y;
    if (transfer.copy_vx) to.vx = from.vx;
    if (transfer.copy_vy) to.vy = from.vy;
}

void ClassicPhysics::write_collision_pixel(const std::size_t linear, const std::uint8_t value) {
    if (execution_scope_ != ExecutionScope::table_rules) {
        throw std::logic_error("Collision pixels change under table rules only");
    }
    buffer_.at(linear) = value;
}

bool ClassicPhysics::any_ball_in_play() const noexcept {
    return std::any_of(balls_.begin(), balls_.begin() + 3, [](const BallState& ball) { return ball.active == 1; });
}

// EP8 cs:0B62. The next ball is not on the table before it leaves.
void ClassicPhysics::launch_flag_plunger() {
    auto& ball = balls_[0];
    if (ball.layer != 0 || any_ball_in_play()) {
        return;
    }
    if (serve_delay_ != 0) {
        --serve_delay_;
        if (rules_ != nullptr && serve_delay_ == 1) {
            rules_->serve_delay(*this, serve_delay_);
            collect_rule_events();
            return;
        }
    }
    if (rules_ != nullptr && rules_->moves_view(*this)) {
        return;
    }
    if (input_.contains(InputBit::plunger) || input_.contains(InputBit::space)) {
        plunger_charge_ = data_.plunger.launch_hold;
        return;
    }
    if (plunger_charge_ == 0) {
        return;
    }
    plunger_charge_ = 0;
    ball.active = 1;
    ball.x = data_.plunger.launch_x;
    ball.y = data_.plunger.launch_y;
    ball.vx = data_.plunger.launch_vx;
    ball.vy = data_.plunger.launch_vy;
    if (rules_ != nullptr) {
        rules_->plunger_released(*this);
    }
}

void ClassicPhysics::plunger_lane() {
    if (data_.plunger.kind == engine::PlungerKind::launch_flag) {
        launch_flag_plunger();
        return;
    }
    auto& ball = balls_[0];
    // Legacy synthetic/EP1 data without explicit provenance kept the layer-0
    // guard. A loaded lane_layer_test=false (EP2) deliberately removes it.
    const bool layer_test = !data_.plunger.lane_layer_test_known || data_.plunger.lane_layer_test;
    if (ball.active == 0 || (layer_test && ball.layer != 0) ||
        bits16(ball.x) < data_.plunger.lane_minimum_x ||
        bits16(ball.y) < data_.plunger.lane_minimum_y) {
        return;
    }
    if (serve_delay_ != 0) {
        --serve_delay_;
        if (rules_ != nullptr && (serve_delay_ == 2 || serve_delay_ == 1)) {
            rules_->serve_delay(*this, serve_delay_);
            collect_rule_events();
        }
        if (serve_delay_ == 1) {
            // The reference scenario mode "physics" skips ball_lost_fade. EP1's
            // original port behavior is retained byte-for-byte; EP2 opts out so
            // its explicit layer-1 serve survives until the plunger charge.
            if (!data_.serve.skip_ball_lost_fade) {
                tilted_ = false;
                balls_[0].layer = 0;
                balls_[1].layer = 0;
            }
            return;
        }
    }
    if (rules_ != nullptr && rules_->moves_view(*this)) {
        return;
    }
    if (input_.contains(InputBit::plunger) || input_.contains(InputBit::space)) {
        const bool can_add = data_.plunger.add_while_equal ? plunger_charge_ <= data_.plunger.maximum
                                                           : plunger_charge_ < data_.plunger.maximum;
        if (can_add) {
            plunger_charge_ = static_cast<std::uint16_t>(plunger_charge_ + data_.plunger.step);
        }
        return;
    }

    ball.vx = 0;
    if (plunger_charge_ == 0) {
        return;
    }
    ball.vy = wrap_sub16(ball.vy, from_bits16(plunger_charge_));
    plunger_charge_ = 0;
    ball.y = wrap_sub16(ball.y, 1);
    if (rules_ != nullptr) {
        rules_->plunger_released(*this);
    }
}

void ClassicPhysics::nudge_tilt() {
    const auto& nudge = data_.nudge;
    if ((input_.contains(InputBit::nudge_a) || input_.contains(InputBit::nudge_b) ||
         input_.contains(InputBit::space)) &&
        !tilted_) {
        const auto& ball = balls_[0];
        const bool allowed = nudge.lane_available ? !(bits16(ball.x) >= nudge.lane_minimum_x &&
                                                      bits16(ball.y) > nudge.lane_maximum_y)
                                                  : any_ball_in_play();
        if (allowed && nudge_timer_ == 0) {
            tilt_meter_ = wrap_add8(tilt_meter_, nudge.tilt_add);
            nudge_timer_ = nudge.frames;
            if (rules_ != nullptr) {
                rules_->nudged();
            }
        }
    }
    if (nudge_timer_ != 0) {
        --nudge_timer_;
    }
    if (tilt_meter_ != 0) {
        --tilt_meter_;
    }
    if (tilt_meter_ > nudge.tilt_threshold && !tilted_) {
        tilted_ = true;
        if (rules_ != nullptr) {
            rules_->tilt_started();
        }
    }
}

void ClassicPhysics::apply_gravity(const std::size_t index) {
    auto& ball = balls_[index];
    if (ball.active == 0 || ball.vy > data_.gravity_cutoff) {
        return;
    }
    ball.vy = wrap_add16(ball.vy, wrap_add16(params_[9], extra_gravity_));
    for (const auto& term : data_.gravity_terms) {
        if (data_.has_extra_gravity && term.variable == data_.extra_gravity_variable) {
            continue; // Already included in params_[9] + extra_gravity_ above.
        }
        const auto encoded = rule_variable(term.variable);
        if (!encoded) {
            throw std::logic_error("Gravity term has no bounded auxiliary rule variable");
        }
        const std::int16_t value = from_bits16(*encoded);
        ball.vy = term.op == engine::GravityTermOp::subtract ? wrap_sub16(ball.vy, value)
                                                             : wrap_add16(ball.vy, value);
    }
    if (data_.has_gravity_slot_bonus && index == data_.gravity_slot_bonus_slot) {
        ball.vy = wrap_add16(ball.vy, data_.gravity_slot_bonus);
    }
}

void ClassicPhysics::gravity() {
    kick_strength_ = 0;
    // EP13's gravity/scan loop visits slots 0..2 only. Integration/collision
    // below still iterate every active slot independently.
    const std::size_t slot_count = std::min<std::size_t>(balls_.size(), data_.gravity_slots);
    if (rules_ == nullptr) {
        // M2 physics-only path: no layer/object working copy and no pixel scan.
        for (std::size_t index = 0; index < slot_count; ++index) {
            apply_gravity(index);
        }
        return;
    }

    // EP1 gravityAndScan order is per active ball: gravity, layer/object
    // working copy, pixel scan, layer commit and conditional object writeback.
    for (std::size_t index = 0; index < slot_count; ++index) {
        if (balls_[index].active == 0) {
            continue;
        }
        apply_gravity(index);
        const auto& ball = balls_[index];
        SensorContext context;
        context.physics = this;
        context.ball_index = index;
        context.layer = ball.layer;
        context.x = ball.x;
        context.y = ball.y;
        context.vx = ball.vx;
        context.vy = ball.vy;
        context.writeback = 0;
        context.lockout = sensor_lock(index);
        context.cooldown = sensor_cooldown_;
        context.tilted = tilted_;
        pixel_scan(context);
        sensor_lock(index) = context.lockout;
        sensor_cooldown_ = context.cooldown;
        auto& committed = balls_[index];
        committed.layer = context.layer;
        if (context.writeback != 0) {
            committed.x = context.x;
            committed.y = context.y;
            committed.vx = context.vx;
            committed.vy = context.vy;
        }
    }
}

void ClassicPhysics::pixel_scan(SensorContext& context) {
    // The LUT is selected once per ball, even if F0/F1 changes context.layer
    // during the scan. sensor_conditional is a sensor for this scan, matching
    // ClassicEngine's occlusion-code mapping (not the wall-collision classes).
    auto occlusion = data_.occlusion_classes[context.layer == 1 ? 1 : 0];
    if (!data_.occlusion_runtime_thresholds.empty()) {
        for (std::size_t value = 0; value < occlusion.size(); ++value) {
            occlusion[value] = occlusion_class(context.layer, static_cast<std::uint8_t>(value));
        }
    }
    const int always_fires = rules_->always_fires_value();
    const bool needs_ball_pixels = rules_->sensors_need_ball_pixels();
    std::uint8_t lockout = context.lockout;
    std::uint16_t dy = bits16(context.y);
    const std::uint16_t row_paragraphs = static_cast<std::uint16_t>(bits16(context.y) * 20U);
    const std::int64_t row_base = static_cast<std::int64_t>(row_paragraphs) * 16;
    std::uint16_t di_row = bits16(context.x);

    for (std::size_t row = 0; row < data_.ball.height; ++row) {
        dy = static_cast<std::uint16_t>(dy + 1U);
        if (dy > data_.scan_last_row) {
            break;
        }
        std::uint16_t di = di_row;
        for (std::size_t column = 0; column < data_.ball.width; ++column) {
            const std::uint8_t value = pixel(row_base + di);
            const auto classification = occlusion[value];
            if (classification == engine::OcclusionClass::sensor ||
                classification == engine::OcclusionClass::sensor_conditional) {
                ++pending_sensor_candidates_;
                ++sensor_candidates_total_;
                const std::size_t ball_pixel = row * data_.ball.width + column;
                const bool under_ball =
                    !needs_ball_pixels || data_.ball.pixels[ball_pixel] != 0 ||
                    (ball_pixel + 1U < data_.ball.pixels.size() && data_.ball.pixels[ball_pixel + 1U] != 0);
                if ((static_cast<int>(value) == always_fires || lockout == 0) &&
                    context.cooldown == 0 && under_ball) {
                    context.value = value;
                    context.scan_offset = di;
                    context.lockout = lockout;
                    context.tilted = tilted_;
                    ++pending_sensor_dispatched_;
                    ++sensor_dispatched_total_;
                    const bool handled = rules_->dispatch_sensor(context);
                    collect_rule_events();
                    if (handled) {
                        ++pending_sensor_handled_;
                        ++sensor_handled_total_;
                    }
                    lockout = context.lockout;
                    sensor_lock(context.ball_index) = context.lockout;
                    sensor_cooldown_ = context.cooldown;
                }
            }
            di = static_cast<std::uint16_t>(di + 1U);
        }
        di_row = static_cast<std::uint16_t>(di_row + engine::physics_playfield_width);
    }
    context.lockout = lockout;
}

void ClassicPhysics::physics_step() {
    validate_flat_wall_state();
    if (execution_scope_ == ExecutionScope::flat_wall_only && flat_wall_drained_) {
        last_step_ = StepReport{};
        return;
    }
    StepReport report;
    response_log_.clear();
    collided_this_step_ = false;
    step_divide_faults_ = 0;
    step_loop_guard_trips_ = 0;
    step_probe_calls_ = 0;
    step_probe_hits_ = 0;
    step_ball_ball_responses_ = 0;
    step_ball_responses_.fill(0);

    const bool paused = rules_ != nullptr && rules_->simulation_paused();
    for (std::size_t index = 0; index < balls_.size(); ++index) {
        if (paused || balls_[index].active != 1) {
            continue;
        }
        flipper_contact_ = 0;
        kick_strength_ = 0;
        integrate(index);
        std::uint32_t iterations = 0;
        while (bits16(balls_[index].y) < data_.integration.collision_y_limit) {
            probe(index);
            if (hit_list_.empty()) {
                break;
            }
            if (rules_ != nullptr) {
                rules_->wall_contact(hit_list_.size(), balls_[index].vy);
            }
            collision_response(index);
            if (!report.first_direction) {
                report.first_direction = contact_dir_;
            }
            report.last_direction = contact_dir_;
            if (index == 0 && !report.ball0_first_direction) {
                report.ball0_first_direction = contact_dir_;
            }
            ++report.responses;
            collided_this_step_ = true;
            kick_strength_ = 0;
            flipper_contact_ = 0;
            ++iterations;
            if (iterations >= max_response_iterations_) {
                ++step_loop_guard_trips_;
                ++loop_guard_trips_;
                break;
            }
        }
    }
    if (!paused) {
        flipper_update_unchecked();
        if (execution_scope_ != ExecutionScope::flat_wall_only) {
            ball_ball_checks();
        }
    }
    report.collided = collided_this_step_;
    report.probe_calls = step_probe_calls_;
    report.probe_hits = step_probe_hits_;
    report.loop_guard_trips = step_loop_guard_trips_;
    report.divide_faults = step_divide_faults_;
    report.ball_ball_responses = step_ball_ball_responses_;
    report.ball_responses = step_ball_responses_;
    report.sensor_candidates = std::exchange(pending_sensor_candidates_, 0);
    report.sensor_dispatched = std::exchange(pending_sensor_dispatched_, 0);
    report.sensor_handled = std::exchange(pending_sensor_handled_, 0);
    report.log = response_log_;
    report.rule_events = std::exchange(pending_rule_events_, std::vector<RuleEvent>{});
    report.sound_plays = std::exchange(pending_sound_plays_, std::vector<SoundPlay>{});
    last_step_ = std::move(report);
    ++step_count_;
    if (execution_scope_ == ExecutionScope::flat_wall_only && bits16(balls_[0].y) >= data_.drain_y) {
        flat_wall_drained_ = true;
    }
}

void ClassicPhysics::integrate(const std::size_t index) {
    auto ball = balls_[index];
    const auto& integration = data_.integration;
    static_cast<void>(integrate_axis(ball.x, ball.accx, ball.vx, integration.x_positive_cap,
                                     integration.x_negative_cap, integration.accumulator_clamp_positive,
                                     integration.accumulator_clamp_negative));
    if (integration.has_maximum_x && bits16(ball.x) > integration.maximum_x) {
        ball.x = from_bits16(integration.maximum_x); // Also where a negative x lands.
    }
    if (ball.x < integration.minimum_x) {
        ball.x = integration.minimum_x_set;
    }
    const bool upward = integrate_axis(ball.y, ball.accy, ball.vy, integration.y_positive_cap,
                                       integration.y_negative_cap, integration.accumulator_clamp_positive,
                                       integration.accumulator_clamp_negative);
    if (upward && ball.y < integration.minimum_y) {
        ball.y = integration.y_reset;
        ball.vy = 0;
    }
    balls_[index] = ball;
}

std::uint8_t ClassicPhysics::pixel(const std::int64_t linear) const noexcept {
    return linear >= 0 && linear < static_cast<std::int64_t>(buffer_.size())
               ? buffer_[static_cast<std::size_t>(linear)]
               : 0;
}

std::uint8_t ClassicPhysics::dynamic_threshold(const engine::RuntimeThresholdData& threshold) const noexcept {
    const auto value = rule_variable(threshold.variable);
    return value ? static_cast<std::uint8_t>(*value & 0xffU) : threshold.initial;
}

// EP8 opens the whole lower level for a ball that travels under the table (cs:185D, cs:16AF).
const std::array<engine::WallClass, 256>& ClassicPhysics::wall_classes(const std::uint8_t layer) const noexcept {
    if (layer != 1) {
        for (const auto& threshold : data_.wall_runtime_thresholds) {
            const auto value = dynamic_threshold(threshold);
            for (const auto& variant : data_.wall_lut_variants) {
                if (value != threshold.initial && variant.variable == threshold.variable && variant.value == value) {
                    return variant.classes;
                }
            }
        }
    }
    return data_.wall_classes[layer == 1 ? 1 : 0];
}

engine::OcclusionClass ClassicPhysics::occlusion_class(const std::uint8_t layer,
                                                       const std::uint8_t value) const noexcept {
    if (layer != 1 && data_.occlusion_runtime_thresholds.size() == 2) {
        if (value <= dynamic_threshold(data_.occlusion_runtime_thresholds[0])) {
            return engine::OcclusionClass::front;
        }
        if (value <= dynamic_threshold(data_.occlusion_runtime_thresholds[1])) {
            return engine::OcclusionClass::occludes;
        }
    }
    return data_.occlusion_classes[layer == 1 ? 1 : 0][value];
}

void ClassicPhysics::probe(const std::size_t index) {
    ++step_probe_calls_;
    hit_list_.clear();
    const auto& ball = balls_[index];
    const std::uint16_t row_paragraphs = static_cast<std::uint16_t>(bits16(ball.y) * 20U);
    const std::int64_t row_base = static_cast<std::int64_t>(row_paragraphs) * 16;
    const std::uint16_t x = bits16(ball.x);
    const auto& classes = wall_classes(ball.layer);
    for (std::size_t k = engine::physics_probe_count; k-- > 0;) {
        const std::uint16_t sample_x = static_cast<std::uint16_t>(x + data_.probe_offsets[k]);
        const std::uint8_t value = pixel(row_base + sample_x);
        const engine::WallClass classification = classes[value];
        if (execution_scope_ == ExecutionScope::flat_wall_only &&
            classification != engine::WallClass::empty && classification != engine::WallClass::wall) {
            throw std::logic_error("EP7 M2f flat_wall_only accepts only empty/wall probe classes");
        }
        switch (classification) {
            case engine::WallClass::empty:
                continue;
            case engine::WallClass::wall:
            case engine::WallClass::wall_conditional:
                break;
            case engine::WallClass::active:
            case engine::WallClass::active_conditional: {
                if (!data_.kicker_path.available) {
                    // Legacy synthetic/EP1 fixture path, retained for its goldens.
                    if (kicker_cooldown_ == 0) {
                        kicker_hit(index, value);
                    }
                    break;
                }
                const auto& path = data_.kicker_path;
                if (path.has_active_max && value > path.active_max) {
                    continue;
                }
                if (kicker_lock() != 0) {
                    // Cooling bypasses the windows and kicker call. Whether the
                    // reference is appended is a decoded path property.
                    if (!path.cooling_contact) {
                        continue;
                    }
                    break;
                }
                bool outside = false;
                for (const auto& window : path.windows) {
                    const std::uint16_t coordinate = window.coord == engine::KickerWindowCoord::x
                                                         ? bits16(ball.x)
                                                         : bits16(ball.y);
                    if ((window.no_contact_if == engine::KickerWindowBranch::above &&
                         coordinate > window.value) ||
                        (window.no_contact_if == engine::KickerWindowBranch::below &&
                         coordinate < window.value)) {
                        outside = true;
                    }
                }
                if (outside) {
                    continue;
                }
                kicker_hit(index, value);
                // This skip is after the call, not a precomputed approximation:
                // EP2 tilt/layer returns therefore produce no active contact.
                if (!path.contact_on_fire) {
                    continue;
                }
                break;
            }
            case engine::WallClass::flipper:
                if (x <= data_.flipper_contact_split_x) {
                    if (groups_[data_.flipper_map.contact1_moving].moving) {
                        flipper_contact_ = 1;
                    }
                } else if (groups_[data_.flipper_map.contact2_moving].moving) {
                    flipper_contact_ = 2;
                }
                break;
        }
        hit_list_.push_back(static_cast<std::uint8_t>(k + 1U));
    }
    step_probe_hits_ += static_cast<std::uint32_t>(hit_list_.size());
}

void ClassicPhysics::kicker_hit(const std::size_t index, const std::uint8_t contact) {
    const auto& hit = data_.kicker_hit;
    if (hit.requires_layer0 && balls_[index].layer != 0) {
        return;
    }
    if (data_.kicker_cooldown_set_when_tilted) {
        kicker_lock() = data_.kicker_cooldown_frames;
    }
    if (data_.kicker_tilt_disables && tilted_) {
        if (rules_ != nullptr) {
            rules_->tilted_kicker();
        }
        return;
    }
    kick_strength_ = static_cast<std::uint8_t>(bits16(params_[2]) & 0xffU);
    if (hit.has_kick_constant_when_y_at_least &&
        bits16(balls_[index].y) >= hit.kick_constant_y) {
        kick_strength_ = hit.kick_constant;
    }
    if (!data_.kicker_cooldown_set_when_tilted) {
        kicker_lock() = data_.kicker_cooldown_frames;
    }
    if (rules_ != nullptr) {
        // The base kick and cooldown above remain owned by ClassicPhysics.
        rules_->kicker(*this, index, contact);
        collect_rule_events();
    }
}

void ClassicPhysics::collision_response(const std::size_t index) {
    ++step_ball_responses_[index];
    const std::uint8_t direction = contact_direction(hit_list_);
    contact_dir_ = direction;
    response_log_.push_back({index, direction, !collided_this_step_, flipper_contact_, kick_strength_});
    const std::size_t k = static_cast<std::size_t>(direction - 1U);
    std::uint8_t opposite = static_cast<std::uint8_t>(static_cast<unsigned>(direction - 1U) + 24U);
    if (opposite > 48) {
        opposite = static_cast<std::uint8_t>(opposite - 48U);
    }
    contact_dir_opp_ = opposite;

    auto& ball = balls_[index];
    const auto& kick = data_.flipper_kick;
    const auto& ranges = kick.ranges;
    if (flipper_contact_ != 0 && (!kick.has_side_min_y || bits16(ball.y) >= kick.side_min_y)) {
        ball.y = wrap_sub16(ball.y, 1);
        std::optional<std::size_t> kick_index;
        if (k > ranges.side_max) {
            if (k > ranges.top_max) {
                kick_index = ranges.tip_index;
            }
        } else {
            kick_index = k < ranges.low ? static_cast<std::size_t>(ranges.tip_index)
                                        : static_cast<std::size_t>(ranges.side_index);
        }
        if (kick_index) {
            const auto& normal = data_.normals[*kick_index];
            ball.vx = wrap_add16(ball.vx, wrap_mul16(wrap_neg16(normal.x), params_[5]));
            if (ball.vy >= kick.vy_zero_side) {
                ball.vy = 0;
            }
            ball.vy = wrap_add16(ball.vy, wrap_mul16(normal.y, params_[6]));
            return;
        }
    } else {
        ball.x = wrap_sub16(ball.x, data_.pushout[k].x);
        ball.y = wrap_add16(ball.y, data_.pushout[k].y);
    }

    if (collided_this_step_) {
        return;
    }
    if (flipper_contact_ != 0 && kick.has_top_min_y && bits16(ball.y) < kick.top_min_y) {
        const auto& upper = bits16(ball.x) < kick.upper_split_x ? kick.upper_left : kick.upper_right;
        const auto angle = static_cast<std::size_t>(groups_[upper.group].angle);
        if (ball.vy > 0) {
            ball.vy = 0;
        }
        ball.y = wrap_add16(ball.y, 1);
        ball.x = wrap_add16(ball.x, upper.dx);
        ball.vx = wrap_sub16(ball.vx, upper.vx[angle]);
        ball.vy = wrap_sub16(ball.vy, upper.vy[angle]);
        if (upper.rule_variable != 0 && rules_ != nullptr) {
            rules_->set_variable(upper.rule_variable, upper.rule_value);
        }
        return;
    }
    if (flipper_contact_ != 0) {
        if (ball.vy >= kick.vy_zero_top) {
            ball.vy = 0;
        }
        if (flipper_contact_ == 1) {
            const std::size_t angle = static_cast<std::size_t>(groups_[data_.flipper_map.contact1_angle].angle);
            ball.vx = wrap_add16(ball.vx, wrap_mul16(kick.fx[angle], params_[3]));
            ball.vy = wrap_sub16(ball.vy, wrap_mul16(kick.fy[angle], params_[4]));
        } else {
            const std::size_t angle = static_cast<std::size_t>(groups_[data_.flipper_map.contact2_angle].angle);
            ball.vx = wrap_sub16(ball.vx, wrap_mul16(kick.fx[angle], params_[3]));
            ball.vy = wrap_sub16(ball.vy, wrap_mul16(kick.fy[angle], params_[4]));
        }
        return;
    }

    const std::int16_t nx = wrap_neg16(data_.normals[k].x);
    const std::int16_t ny = data_.normals[k].y;
    cr_dvx_ = nx;
    cr_dvy_ = ny;
    if (kick_strength_ != 0) {
        const std::int16_t strength = static_cast<std::int16_t>(kick_strength_);
        ball.vx = wrap_add16(ball.vx, wrap_mul16(strength, cr_dvx_));
        ball.vy = wrap_add16(ball.vy, wrap_mul16(strength, cr_dvy_));
        return;
    }

    const bool upper = ball.layer == 1;
    const std::int16_t div_x = wrap_add16(params_[0], upper ? params_[8] : 0);
    const std::int16_t div_y = wrap_add16(params_[1], upper ? params_[7] : 0);
    const auto reflection = reflect(ball.vx, ball.vy, nx, ny, div_x, div_y);
    step_divide_faults_ += reflection.faults;
    divide_faults_ += reflection.faults;
    cr_dvx_ = reflection.dvx;
    cr_dvy_ = reflection.dvy;
    ball.vx = wrap_add16(ball.vx, reflection.dvx);
    ball.vy = wrap_add16(ball.vy, reflection.dvy);

    const auto& impulse = data_.nudge_impulse;
    if ((impulse.skipped_slots >> index & 1U) == 0 && nudge_timer_ >= impulse.minimum_timer && contact_dir_ >= impulse.direction_min &&
        contact_dir_ <= impulse.direction_max) {
        const std::uint8_t shifted = static_cast<std::uint8_t>(
            static_cast<unsigned>(nudge_timer_) << (impulse.vy_shift & 7U));
        ball.vy = wrap_sub16(ball.vy, static_cast<std::int16_t>(shifted));
        ball.vx = wrap_add16(ball.vx, impulse.vx);
        if (!input_.contains(InputBit::nudge_a)) {
            if (!input_.contains(InputBit::nudge_b)) {
                ball.vx = wrap_add16(ball.vx, impulse.vx);
            }
            ball.vx = wrap_sub16(ball.vx, wrap_mul16(impulse.vx, 2));
        }
    }
}

void ClassicPhysics::flipper_update() {
    if (execution_scope_ == ExecutionScope::flat_wall_only) {
        throw std::logic_error("EP7 M2f flat_wall_only refuses public flipper_update");
    }
    flipper_update_unchecked();
}

void ClassicPhysics::flipper_update_unchecked() {
    for (std::size_t index = 0; index < groups_.size(); ++index) {
        const auto& info = data_.flipper_groups[index];
        auto& group = groups_[index];
        const bool held = info.left ? input_.contains(InputBit::left) : input_.contains(InputBit::right);
        if (tilted_) {
            group.angle = info.rest_angle;
            group.moving = false;
            redraw(index);
        } else if (held) {
            if (group.angle == 0) {
                group.moving = false;
            } else {
                if (rules_ != nullptr && group.angle == info.rest_angle) {
                    rules_->flipper_leaves_rest(info.left);
                }
                group.moving = true;
                --group.angle;
                redraw(index);
            }
        } else {
            group.moving = false;
            if (group.angle != info.rest_angle) {
                ++group.angle;
                redraw(index);
            }
        }
    }
    if (tilted_) {
        for (std::size_t index = 0; index < groups_.size(); ++index) {
            groups_[index].angle = data_.flipper_groups[index].rest_angle;
            groups_[index].moving = false;
        }
    }
}

void ClassicPhysics::redraw(const std::size_t group_index) {
    auto& group = groups_[group_index];
    const std::uint8_t value = data_.flipper_groups[group_index].value;
    const std::size_t old_angle = static_cast<std::size_t>(group.drawn);
    const std::size_t new_angle = static_cast<std::size_t>(group.angle);
    for (const auto& flipper : data_.flippers) {
        if (flipper.group != group_index) {
            continue;
        }
        for (const std::uint32_t offset : unique_outline_offsets(flipper.outlines[old_angle])) {
            buffer_[offset] = data_.flipper_erase_value;
        }
        for (const std::uint32_t offset : unique_outline_offsets(flipper.outlines[new_angle])) {
            buffer_[offset] = value;
        }
    }
    group.drawn = group.angle;
}

void ClassicPhysics::ball_ball_checks() {
    const auto near = [this](const std::size_t first, const std::size_t second) {
        const std::int16_t dx = wrap_sub16(balls_[second].x, balls_[first].x);
        const std::int16_t dy = wrap_sub16(balls_[second].y, balls_[first].y);
        const std::int16_t maximum_x = data_.ball_ball.maximum_dx;
        const std::int16_t maximum_y = data_.ball_ball.maximum_dy;
        return dx <= maximum_x && dx >= wrap_neg16(maximum_x) && dy <= maximum_y &&
               dy >= wrap_neg16(maximum_y) && balls_[first].layer == balls_[second].layer;
    };
    if (balls_[1].active == 1 && near(0, 1)) {
        ball_ball(0, 1);
    }
    if (balls_[2].active == 1 && near(0, 2)) {
        ball_ball(0, 2);
    }
    if (balls_[1].active != 0 && balls_[2].active != 0 && near(1, 2)) {
        ball_ball(1, 2);
    }
}

void ClassicPhysics::ball_ball(const std::size_t first, const std::size_t second) {
    if (rules_ != nullptr) {
        rules_->balls_touched();
    }
    collided_this_step_ = false;
    flipper_contact_ = 0;
    hit_list_.clear();
    std::size_t di = first;
    std::size_t si = second;
    if (bits16(balls_[di].y) >= bits16(balls_[si].y)) {
        std::swap(di, si);
    }
    const std::uint16_t relative_y =
        static_cast<std::uint16_t>(bits16(wrap_sub16(balls_[di].y, balls_[si].y)) * 320U);
    const std::uint16_t offset = static_cast<std::uint16_t>(static_cast<std::uint32_t>(relative_y) +
                                                            bits16(balls_[di].x) - bits16(balls_[si].x));
    for (std::size_t k = 0; k < engine::physics_probe_count; ++k) {
        const std::uint16_t target = data_.probe_offsets[k];
        for (std::size_t m = engine::physics_probe_count; m-- > 0;) {
            if (static_cast<std::uint16_t>(offset + data_.probe_offsets[m]) == target) {
                hit_list_.push_back(static_cast<std::uint8_t>(m + 1U));
            }
        }
    }

    const std::int16_t saved_x = params_[0];
    const std::int16_t saved_y = params_[1];
    params_[0] = data_.ball_ball.divisor;
    params_[1] = data_.ball_ball.divisor;
    if (!hit_list_.empty()) {
        const std::int16_t first_vx = balls_[di].vx;
        const std::int16_t first_vy = balls_[di].vy;
        const std::int16_t second_vx = balls_[si].vx;
        const std::int16_t second_vy = balls_[si].vy;
        collision_response(di);
        ++step_ball_ball_responses_;
        const std::int16_t first_dvx = cr_dvx_;
        const std::int16_t first_dvy = cr_dvy_;
        hit_list_ = {contact_dir_opp_};
        collision_response(si);
        ++step_ball_ball_responses_;
        const std::int16_t ay = wrap_sub16(first_dvy, cr_dvy_);
        const std::int16_t cx = wrap_sub16(first_dvx, cr_dvx_);
        balls_[si].vy = wrap_sub16(second_vy, ay);
        balls_[si].vx = wrap_sub16(second_vx, cx);
        balls_[di].vy = wrap_add16(first_vy, ay);
        balls_[di].vx = wrap_add16(first_vx, cx);
    }
    params_[0] = saved_x;
    params_[1] = saved_y;
}

std::vector<std::uint8_t> ClassicPhysics::composited_ball_pixels(const std::size_t index) const {
    if (index >= balls_.size()) {
        throw std::out_of_range("ball slot index is out of range");
    }
    const auto& by_ball = data_.ball.pixels_by_ball;
    const auto number = rules_ == nullptr ? 0U : static_cast<unsigned>(rules_->ball_number() - 1);
    std::vector<std::uint8_t> output =
        by_ball.empty() ? data_.ball.pixels : by_ball[number < by_ball.size() ? number : 0U];
    const auto& ball = balls_[index];
    const std::uint16_t row_paragraphs = static_cast<std::uint16_t>(bits16(ball.y) * 20U);
    const std::int64_t row_base = static_cast<std::int64_t>(row_paragraphs) * 16;
    std::uint16_t y = bits16(ball.y);
    std::uint16_t row_x = bits16(ball.x);
    for (std::size_t row = 0; row < data_.ball.height; ++row) {
        y = static_cast<std::uint16_t>(y + 1U);
        if (y > data_.scan_last_row) {
            break;
        }
        std::uint16_t x = row_x;
        for (std::size_t column = 0; column < data_.ball.width; ++column) {
            const std::uint8_t value = pixel(row_base + x);
            if (occlusion_class(ball.layer, value) == engine::OcclusionClass::occludes) {
                output[row * data_.ball.width + column] = value;
            }
            x = static_cast<std::uint16_t>(x + 1U);
        }
        row_x = static_cast<std::uint16_t>(row_x + engine::physics_playfield_width);
    }
    return output;
}

} // namespace epic::game
