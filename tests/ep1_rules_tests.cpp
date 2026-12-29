#include "test_framework.h"
#include "ep1_test_access.h"

#include "engine/physics_data.h"
#include "game/classic_physics.h"
#include "game/ep1_rules.h"
#include "game/scenario.h"
#include "game/trace.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <string>
#include <utility>
#include <tuple>
#include <vector>

namespace {

using epic::engine::PhysicsData;
using epic::game::BallState;
using epic::game::ClassicPhysics;
using epic::game::Ep1RulesRuntime;
using epic::game::FrameInput;
using epic::game::InputBit;
using epic::game::RuleEvent;
using epic::game::RuleEventKind;
using epic::game::RulesRuntime;
using epic::game::SensorContext;

std::vector<std::uint8_t> empty_buffer() {
    return std::vector<std::uint8_t>(epic::engine::physics_playfield_size, 0);
}

std::vector<std::uint8_t> sensor_box(const std::uint8_t value, const int x, const int y,
                                     const int width = 15, const int height = 14) {
    auto buffer = empty_buffer();
    for (int row = 0; row < height; ++row) {
        for (int column = 0; column < width; ++column) {
            const int target_x = x + column;
            const int target_y = y + row;
            if (target_x >= 0 && target_y >= 0 && target_x < 320 && target_y < 400) {
                buffer[static_cast<std::size_t>(target_y) * 320U + target_x] = value;
            }
        }
    }
    return buffer;
}

PhysicsData make_data(std::vector<std::uint8_t> buffer = {}) {
    PhysicsData data;
    data.source_sha256 = "synthetic-ep1-m3a-not-an-executable";
    data.initial_collision_buffer = buffer.empty() ? empty_buffer() : std::move(buffer);
    if (data.initial_collision_buffer.size() != epic::engine::physics_playfield_size) {
        throw std::invalid_argument("bad EP1 M3a synthetic buffer");
    }
    data.parameters = {17, 17, 8, 4, 5, 2, 4, 3, 3, 4};
    data.ball.width = 15;
    data.ball.height = 14;
    data.ball.pixels.assign(15U * 14U, 9);
    data.flipper_groups.resize(1);
    data.flipper_groups[0].left = true;
    data.flipper_groups[0].rest_angle = 9;
    data.flipper_groups[0].initial_angle = 2;
    data.flipper_groups[0].initial_drawn = 2;
    data.flippers.resize(1);
    data.flippers[0].group = 0;
    data.flipper_map = {0, 0, 0, 0};
    data.has_extra_gravity = true;
    data.extra_gravity_variable = 0x06d7;
    data.extra_gravity_initial = 0;
    data.gravity_terms = {{epic::engine::GravityTermOp::add, 0x06d7, 0}};
    data.rule_variables = {{0x06d7, 2, 0}};
    data.drain_y = 399;
    data.serve.x = 284;
    data.serve.y = 336;
    data.serve.delay = 7;
    // EP1 collision.json marks these as sensor_conditional; ClassicEngine's
    // scan maps both that class and sensor to sensor candidates.
    for (std::uint16_t value = 0xf0; value <= 0xfe; ++value) {
        for (auto& layer : data.occlusion_classes) {
            layer[value] = epic::engine::OcclusionClass::sensor_conditional;
        }
    }
    epic::engine::validate_physics_data(data);
    return data;
}

struct Fixture {
    explicit Fixture(std::vector<std::uint8_t> buffer = {}, const bool original_ball_cycle = false)
        : data(make_data(std::move(buffer))), physics(data), rules(data, original_ball_cycle) {
        physics.attach_rules(&rules);
        physics.set_serve_on_empty(false);
        clear_balls();
    }

    void clear_balls() {
        for (std::size_t index = 0; index < physics.balls().size(); ++index) {
            physics.set_ball(index, BallState{});
        }
    }

    void set_only_ball(const BallState& ball) {
        clear_balls();
        physics.set_ball(0, ball);
    }

    PhysicsData data;
    ClassicPhysics physics;
    Ep1RulesRuntime rules;
};

std::vector<RuleEvent> run_frame_events(ClassicPhysics& physics) {
    std::vector<RuleEvent> events;
    physics.run_frame([&events](const std::uint64_t, const unsigned, const epic::game::StepReport& report) {
        events.insert(events.end(), report.rule_events.begin(), report.rule_events.end());
    });
    return events;
}

SensorContext context_for(Fixture& fixture, const std::uint8_t value, const int x = 100,
                          const int y = 100, const std::uint8_t layer = 0) {
    SensorContext context;
    context.physics = &fixture.physics;
    context.ball_index = 0;
    context.value = value;
    context.layer = layer;
    context.x = static_cast<std::int16_t>(x);
    context.y = static_cast<std::int16_t>(y);
    context.lockout = fixture.physics.sensor_lockout();
    context.cooldown = fixture.physics.sensor_cooldown();
    context.tilted = fixture.physics.tilted();
    return context;
}

SensorContext hit_drop_target(Fixture& fixture, const std::uint8_t value) {
    const int y = value == 0xf2 ? 214 : (value == 0xf3 ? 230 : 245);
    auto context = context_for(fixture, value, 49, y);
    CHECK(fixture.rules.dispatch_sensor(context));
    return context;
}

SensorContext right_sink_context(Fixture& fixture, const std::uint8_t value = 0xf6) {
    auto context = context_for(fixture, value, 260, 212);
    context.vx = 0;
    context.vy = 0;
    return context;
}

void advance_right_sink(Fixture& fixture, SensorContext& context, const std::uint8_t target) {
    unsigned guard = 0;
    while (fixture.rules.right_sink_timer() != target) {
        CHECK(fixture.rules.dispatch_sensor(context));
        if (++guard > 100U) {
            throw std::runtime_error("right-sink test timer did not reach target");
        }
    }
}

void complete_right_sink_entry(Fixture& fixture, SensorContext& context) {
    if (fixture.rules.right_sink_timer() == 0) {
        CHECK(fixture.rules.dispatch_sensor(context));
    }
    advance_right_sink(fixture, context, 0);
}

void open_gate_with_three_entries(Fixture& fixture) {
    auto context = right_sink_context(fixture);
    for (unsigned entry = 0; entry < 3; ++entry) {
        complete_right_sink_entry(fixture, context);
    }
}

SensorContext kickback_context(Fixture& fixture, const std::uint8_t layer = 0,
                               const bool tilted = false, const std::int16_t y = 391) {
    auto context = context_for(fixture, 0xf8, 29, y, layer);
    context.tilted = tilted;
    context.vx = 77;
    context.vy = 88;
    return context;
}

void run_center_entry(Fixture& fixture, SensorContext& context) {
    context.value = 0xf6;
    context.layer = 0;
    context.x = 183;
    context.y = 146;
    context.vx = 0;
    context.vy = 0;
    context.writeback = 0;
    context.tilted = false;
    for (unsigned call = 0; call < 5; ++call) {
        CHECK(fixture.rules.dispatch_sensor(context));
    }
    unsigned guard = 0;
    while (fixture.rules.center_hole_timer() != 0) {
        CHECK(fixture.rules.dispatch_sensor(context));
        if (++guard > 60) {
            throw std::runtime_error("center-hole test timer did not eject");
        }
    }
}

void run_left_entry(Fixture& fixture, SensorContext& context) {
    context.value = 0xf8;
    context.layer = 0;
    context.x = 10;
    context.y = 252;
    context.vx = 0;
    context.vy = 0;
    context.writeback = 0;
    context.tilted = false;
    for (unsigned call = 0; call < 5; ++call) {
        CHECK(fixture.rules.dispatch_sensor(context));
    }
    unsigned guard = 0;
    while (fixture.rules.center_hole_timer() != 0) {
        CHECK(fixture.rules.dispatch_sensor(context));
        if (++guard > 90) {
            throw std::runtime_error("left-hole test timer did not eject");
        }
    }
}

void perturb_diverter(Fixture& fixture, const std::uint8_t pixel = 0x5a,
                      const std::uint8_t outside = 0xa5) {
    fixture.physics.write_ep1_collision_pixels(epic::game::ep1_diverter_test_offsets, pixel);
    fixture.physics.write_ep1_collision_pixels(epic::game::ep1_diverter_test_sentinels, 0x6b);
    epic::game::Ep1RulesTestAccess::set_diverter_outside(fixture.physics, outside);
}

std::vector<std::uint8_t> expected_diverter_buffer(
    const std::vector<std::uint8_t>& baseline, const std::uint8_t value) {
    auto expected = baseline;
    for (const auto offset : epic::game::ep1_diverter_test_offsets) {
        expected.at(offset) = value;
    }
    return expected;
}

void check_diverter_sentinels(const Fixture& fixture) {
    for (const auto offset : epic::game::ep1_diverter_test_sentinels) {
        CHECK(fixture.physics.collision_buffer().at(offset) == 0x6b);
    }
}

} // namespace

TEST_CASE("EP1 rules are optional and non-EP1 attachment is refused") {
    auto data = make_data();
    ClassicPhysics physics(data);
    physics.set_serve_on_empty(false);
    physics.set_ball(0, BallState{100, 100, 0, 500});
    std::vector<std::string> records;
    physics.run_frame([&](const std::uint64_t frame, const unsigned step,
                          const epic::game::StepReport& report) {
        records.push_back(epic::game::trace_record(frame, step, physics, report));
    });
    CHECK(records.size() == 3);
    CHECK(physics.sensor_candidates_total() == 0);
    CHECK(physics.sensor_dispatched_total() == 0);
    CHECK(records[0].find("\"rules\"") == std::string::npos);
    CHECK(records[0].find("epic-physics-sandbox-v1") != std::string::npos);

    Ep1RulesRuntime rules(data);
    physics.attach_rules(&rules);
    CHECK(physics.rules() == &rules);
    physics.detach_rules();
    CHECK(physics.rules() == nullptr);

    auto ep2 = make_data();
    ep2.table = 2;
    ep2.capabilities = epic::engine::physics_capabilities_for_table(2);
    ClassicPhysics ep2_physics(ep2);
    RulesRuntime generic;
    CHECK_THROWS(ep2_physics.attach_rules(&generic));
    CHECK_THROWS(Ep1RulesRuntime(ep2));
}

TEST_CASE("EP1 scan covers 15x14 and reports candidates dispatch and lockout") {
    Fixture fixture(sensor_box(0xf0, 100, 100));
    fixture.set_only_ball(BallState{100, 100, 0, 500});
    std::array<epic::game::StepReport, 3> reports{};
    std::size_t count = 0;
    fixture.physics.run_frame([&](const std::uint64_t, const unsigned step,
                                  const epic::game::StepReport& report) {
        CHECK(step < reports.size());
        reports[step] = report;
        ++count;
    });
    CHECK(count == 3);
    CHECK(reports[0].sensor_candidates == 210);
    CHECK(reports[0].sensor_dispatched == 1);
    CHECK(reports[0].sensor_handled == 1);
    CHECK(reports[1].sensor_candidates == 0 && reports[2].sensor_candidates == 0);
    CHECK(fixture.physics.sensor_candidates_total() == 210);
    CHECK(fixture.physics.sensor_dispatched_total() == 1);
    CHECK(fixture.physics.sensor_handled_total() == 1);
    CHECK(fixture.physics.balls()[0].layer == 1);
    CHECK(fixture.physics.extra_gravity() == 13);
    CHECK(fixture.physics.sensor_lockout() == 1);

    // Move to an empty region. The next frame decays 13 -> 12 before gravity.
    fixture.set_only_ball(BallState{200, 200, 0, 0, 0, 0, 1});
    fixture.physics.frame_logic();
    CHECK(fixture.physics.extra_gravity() == 12);
    CHECK(fixture.physics.balls()[0].vy == 16); // params.gravity=4 plus extra=12.
}

TEST_CASE("EP1 scan lockout cooldown tilt and always FE are distinct") {
    {
        Fixture fixture(sensor_box(0xf0, 100, 100, 1, 1));
        fixture.set_only_ball(BallState{100, 100, 0, 500});
        fixture.physics.set_sensor_lockout(2);
        fixture.physics.frame_logic(); // 2 -> 1: candidate, no dispatch.
        CHECK(fixture.physics.sensor_candidates_total() == 1);
        CHECK(fixture.physics.sensor_dispatched_total() == 0);
        CHECK(fixture.physics.balls()[0].layer == 0);
        fixture.physics.frame_logic(); // 1 -> 0: F0 fires.
        CHECK(fixture.physics.sensor_dispatched_total() == 1);
        CHECK(fixture.physics.balls()[0].layer == 1);
    }
    {
        Fixture fixture(sensor_box(0xfe, 100, 100, 1, 1));
        fixture.set_only_ball(BallState{100, 100, 10, 500});
        fixture.physics.set_sensor_lockout(9);
        CHECK(fixture.rules.always_fires_value() == 0xfe);
        fixture.physics.frame_logic(); // Lockout 9 -> 8, but FE bypasses it.
        CHECK(fixture.physics.sensor_candidates_total() == 1);
        CHECK(fixture.physics.sensor_dispatched_total() == 1);
        CHECK(fixture.physics.sensor_handled_total() == 1);
        CHECK(fixture.physics.balls()[0].x == 97);
        CHECK(fixture.physics.balls()[0].vx == -10);
        CHECK(fixture.physics.sensor_cooldown() == 2);

        fixture.set_only_ball(BallState{100, 100, 10, 500});
        fixture.physics.frame_logic(); // Cooldown 2 -> 1 blocks even FE.
        CHECK(fixture.physics.sensor_candidates_total() == 2);
        CHECK(fixture.physics.sensor_dispatched_total() == 1);
        fixture.physics.frame_logic(); // Cooldown 1 -> 0 permits FE again.
        CHECK(fixture.physics.sensor_dispatched_total() == 2);
    }
    {
        Fixture fixture(sensor_box(0xf1, 100, 100, 1, 1));
        fixture.set_only_ball(BallState{100, 100, 0, 500});
        fixture.physics.set_tilted(true);
        fixture.physics.frame_logic();
        CHECK(fixture.physics.sensor_dispatched_total() == 1);
        CHECK(fixture.physics.sensor_handled_total() == 0);
        CHECK(fixture.physics.balls()[0].layer == 0);
    }
    {
        Fixture fixture(sensor_box(0xf0, 100, 100, 1, 1));
        fixture.set_only_ball(BallState{100, 100, 0, 500});
        fixture.physics.set_tilted(true);
        fixture.physics.frame_logic();
        CHECK(fixture.physics.sensor_handled_total() == 1); // F0 fires while tilted.
        CHECK(fixture.physics.balls()[0].layer == 1);
    }
    {
        Fixture fixture(sensor_box(0xfa, 100, 100, 1, 1));
        fixture.set_only_ball(BallState{100, 100, 0, 500});
        fixture.physics.set_tilted(true);
        fixture.physics.frame_logic();
        CHECK(fixture.physics.sensor_dispatched_total() == 1);
        CHECK(fixture.physics.sensor_handled_total() == 0);
        CHECK(fixture.rules.score(0) == 0);
    }
}

TEST_CASE("EP1 ramp F0 F1 writeback and extra gravity match the semantic handlers") {
    Fixture fixture;
    auto context = context_for(fixture, 0xf0);
    CHECK(fixture.rules.dispatch_sensor(context));
    CHECK(context.layer == 1 && context.lockout == 1);
    CHECK(fixture.physics.extra_gravity() == 13);

    context.value = 0xf1;
    context.y = 200;
    context.vx = 9;
    context.vy = 8;
    CHECK(fixture.rules.dispatch_sensor(context));
    CHECK(context.layer == 0 && context.lockout == 1 && context.writeback == 1);
    CHECK(context.vx == 0 && context.vy == 0);
    CHECK(fixture.physics.extra_gravity() == 0);

    // Below y=200 the exit changes layer/gravity/lockout but does not commit
    // the object working copy.
    context = context_for(fixture, 0xf1, 100, 199, 1);
    context.vx = 7;
    context.vy = 500;
    fixture.physics.set_extra_gravity(13);
    CHECK(fixture.rules.dispatch_sensor(context));
    CHECK(context.layer == 0 && context.writeback == 0);
    CHECK(context.vx == 7 && context.vy == 500);

    Fixture scanned(sensor_box(0xf1, 100, 200, 1, 1));
    scanned.set_only_ball(BallState{100, 200, 7, 500, 0, 0, 1});
    scanned.physics.set_extra_gravity(13);
    scanned.physics.frame_logic();
    CHECK(scanned.physics.balls()[0].layer == 0);
    CHECK(scanned.physics.balls()[0].vx == 0 && scanned.physics.balls()[0].vy == 0);
    CHECK(scanned.physics.extra_gravity() == 0);
    CHECK(scanned.physics.sensor_lockout() == 1);
}

TEST_CASE("EP1 M3g FC FD FE debounce direction reflection pitch and cooldown boundaries") {
    Fixture fc;
    auto fc_context = context_for(fc, 0xfc, 244, 369);
    CHECK(fc.rules.dispatch_sensor(fc_context));
    CHECK(fc_context.lockout == 15 && fc_context.cooldown == 0 && fc_context.writeback == 0);
    CHECK(fc.rules.take_events().empty());

    Fixture left_reject;
    auto left_context = context_for(left_reject, 0xfd, 140, 20);
    left_context.vx = 10;
    CHECK(left_reject.rules.dispatch_sensor(left_context));
    CHECK(left_context.lockout == 2 && left_context.cooldown == 0 && left_context.writeback == 0);
    CHECK(left_context.x == 140 && left_context.vx == 10);
    CHECK(left_reject.rules.take_events().empty());

    Fixture left_zero;
    auto zero_context = context_for(left_zero, 0xfd, 140, 20);
    zero_context.vx = 0;
    CHECK(left_zero.rules.dispatch_sensor(zero_context));
    CHECK(zero_context.writeback == 1 && zero_context.x == 143 && zero_context.vx == 0);
    CHECK(zero_context.lockout == 2 && zero_context.cooldown == 0);
    auto events = left_zero.rules.take_events();
    CHECK(events.size() == 1 && events[0].kind == RuleEventKind::audio &&
          events[0].value == 17 && events[0].auxiliary == 3000);

    Fixture left;
    auto context = context_for(left, 0xfd, 140, 20);
    context.vx = -25;
    CHECK(left.rules.dispatch_sensor(context));
    CHECK(context.writeback == 1 && context.x == 143 && context.vx == 25);
    CHECK(context.lockout == 2 && context.cooldown == 0);
    events = left.rules.take_events();
    CHECK(events.size() == 1 && events[0].kind == RuleEventKind::audio &&
          events[0].value == 17 && events[0].auxiliary == 5500);

    Fixture left_clamped;
    auto clamped_context = context_for(left_clamped, 0xfd, 140, 20);
    clamped_context.vx = -1000;
    CHECK(left_clamped.rules.dispatch_sensor(clamped_context));
    CHECK(clamped_context.vx == 1000 && clamped_context.x == 143);
    events = left_clamped.rules.take_events();
    CHECK(events.size() == 1 && events[0].auxiliary == 12000);

    Fixture left_exact;
    auto exact_context = context_for(left_exact, 0xfd, 140, 20);
    exact_context.vx = -90;
    CHECK(left_exact.rules.dispatch_sensor(exact_context));
    events = left_exact.rules.take_events();
    CHECK(events.size() == 1 && events[0].auxiliary == 12000);

    Fixture left_wrapped;
    auto wrapped_context = context_for(left_wrapped, 0xfd, 140, 20);
    wrapped_context.vx = std::numeric_limits<std::int16_t>::min();
    CHECK(left_wrapped.rules.dispatch_sensor(wrapped_context));
    CHECK(wrapped_context.vx == std::numeric_limits<std::int16_t>::min());
    events = left_wrapped.rules.take_events();
    CHECK(events.size() == 1 && events[0].auxiliary == 3000);

    Fixture right_reject;
    auto reject_context = context_for(right_reject, 0xfe, 269, 30);
    reject_context.vx = -10;
    CHECK(right_reject.rules.dispatch_sensor(reject_context));
    CHECK(reject_context.cooldown == 2 && reject_context.lockout == 0 && reject_context.writeback == 0);
    CHECK(reject_context.x == 269 && reject_context.vx == -10);
    CHECK(right_reject.rules.take_events().empty());

    Fixture right_zero;
    auto right_zero_context = context_for(right_zero, 0xfe, 269, 30);
    right_zero_context.vx = 0;
    CHECK(right_zero.rules.dispatch_sensor(right_zero_context));
    CHECK(right_zero_context.writeback == 1 && right_zero_context.x == 266 &&
          right_zero_context.vx == 0);
    CHECK(right_zero_context.cooldown == 2 && right_zero_context.lockout == 0);
    events = right_zero.rules.take_events();
    CHECK(events.size() == 1 && events[0].kind == RuleEventKind::audio &&
          events[0].value == 17 && events[0].auxiliary == 6000);

    Fixture right;
    auto right_context = context_for(right, 0xfe, 269, 30);
    right_context.vx = 25;
    CHECK(right.rules.dispatch_sensor(right_context));
    CHECK(right_context.writeback == 1 && right_context.x == 266 && right_context.vx == -25);
    CHECK(right_context.cooldown == 2 && right_context.lockout == 0);
    events = right.rules.take_events();
    CHECK(events.size() == 1 && events[0].kind == RuleEventKind::audio &&
          events[0].value == 17 && events[0].auxiliary == 8500);

    Fixture right_clamped;
    auto right_clamped_context = context_for(right_clamped, 0xfe, 269, 30);
    right_clamped_context.vx = 1000;
    CHECK(right_clamped.rules.dispatch_sensor(right_clamped_context));
    CHECK(right_clamped_context.vx == -1000 && right_clamped_context.x == 266);
    events = right_clamped.rules.take_events();
    CHECK(events.size() == 1 && events[0].auxiliary == 15000);

    Fixture right_exact;
    auto right_exact_context = context_for(right_exact, 0xfe, 269, 30);
    right_exact_context.vx = 90;
    CHECK(right_exact.rules.dispatch_sensor(right_exact_context));
    events = right_exact.rules.take_events();
    CHECK(events.size() == 1 && events[0].auxiliary == 15000);

    Fixture right_wrapped;
    auto right_wrapped_context = context_for(right_wrapped, 0xfe, 269, 30);
    right_wrapped_context.vx = std::numeric_limits<std::int16_t>::max();
    CHECK(right_wrapped.rules.dispatch_sensor(right_wrapped_context));
    CHECK(right_wrapped_context.vx == -std::numeric_limits<std::int16_t>::max());
    events = right_wrapped.rules.take_events();
    CHECK(events.size() == 1 && events[0].auxiliary == 5900);
}

TEST_CASE("EP1 M3g FD obeys scan lockout while FE retains its distinct bypass") {
    Fixture scanned(sensor_box(0xfd, 140, 20, 1, 1));
    scanned.set_only_ball(BallState{140, 20, -25, 0});
    scanned.physics.set_sensor_lockout(2);
    scanned.physics.frame_logic();
    CHECK(scanned.physics.sensor_dispatched_total() == 0);
    scanned.physics.frame_logic();
    CHECK(scanned.physics.sensor_dispatched_total() == 1);
    CHECK(scanned.physics.sensor_handled_total() == 1);
    CHECK(scanned.physics.sensor_lockout() == 2);
    CHECK(scanned.physics.balls()[0].x == 143 && scanned.physics.balls()[0].vx == 25);
}

TEST_CASE("M3k right-sink helpers preserve capabilities and message branch direction") {
    epic::game::Ep1PlayerState state;
    CHECK(epic::game::right_sink_refusal(state, 0) == epic::game::RightSinkRefusal::none);
    state.sink_count_for_gate = 2;
    CHECK(epic::game::right_sink_refusal(state, 0) == epic::game::RightSinkRefusal::none);
    state.sink_count_for_gate = 3;
    state.gate0_open = 1;
    CHECK(epic::game::right_sink_refusal(state, 0) == epic::game::RightSinkRefusal::none);
    state.gate0_open = 2;
    CHECK(epic::game::right_sink_refusal(state, 0) == epic::game::RightSinkRefusal::none);
    state.gate0_open = 255;
    CHECK(epic::game::right_sink_refusal(state, 1) == epic::game::RightSinkRefusal::none);

    state.kicker_lit = 1;
    CHECK(epic::game::right_sink_refusal(state, 0) == epic::game::RightSinkRefusal::kicker_presentation);
    constexpr epic::game::RightSinkCapabilities ready{true, true, true};
    CHECK(epic::game::right_sink_refusal(state, 0, ready) == epic::game::RightSinkRefusal::none);
    constexpr epic::game::RightSinkCapabilities no_number{false, true, true};
    CHECK(epic::game::right_sink_refusal(state, 0, no_number) ==
          epic::game::RightSinkRefusal::kicker_presentation);
    constexpr epic::game::RightSinkCapabilities no_effect{true, false, true};
    CHECK(epic::game::right_sink_refusal(state, 0, no_effect) ==
          epic::game::RightSinkRefusal::kicker_presentation);
    constexpr epic::game::RightSinkCapabilities no_message{true, true, false};
    CHECK(epic::game::right_sink_refusal(state, 0, no_message) ==
          epic::game::RightSinkRefusal::kicker_presentation);
    state.kicker_lit = 2;
    CHECK(epic::game::right_sink_refusal(state, 0, ready) == epic::game::RightSinkRefusal::none);
    CHECK(epic::game::right_sink_refusal(state, 0) == epic::game::RightSinkRefusal::none);
    state.kicker_lit = 255;
    CHECK(epic::game::right_sink_refusal(state, 0, ready) == epic::game::RightSinkRefusal::none);
    CHECK(epic::game::right_sink_refusal(state, 0) == epic::game::RightSinkRefusal::none);
    state.kicker_lit = 0;
    CHECK(epic::game::right_sink_refusal(state, 0) == epic::game::RightSinkRefusal::none);
    CHECK(epic::game::right_sink_message_ds(1, 0) == 1537);
    CHECK(epic::game::right_sink_message_ds(1, 1) == 1537);
    CHECK(epic::game::right_sink_message_ds(0, 0) == 1561);
    CHECK(epic::game::right_sink_message_ds(0, 1) == 1583);
    CHECK(epic::game::right_sink_message_ds(0, 2) == 1561);
    CHECK(epic::game::right_sink_message_ds(0, 255) == 1561);
    CHECK(epic::game::right_sink_message_ds(2, 0) == 1561);
    CHECK(epic::game::right_sink_message_ds(2, 1) == 1583);
}

TEST_CASE("M3k kicker award refuses missing presentation before entry") {
    Fixture fixture;
    epic::game::Ep1RulesTestAccess::set_kicker_lit(fixture.rules, 0, 1);
    auto context = right_sink_context(fixture);
    const auto before_context = context;
    const auto before_player = fixture.rules.player_state(0);
    const auto before_buffer = fixture.physics.collision_buffer();
    CHECK(!fixture.rules.dispatch_sensor(context));
    CHECK(context == before_context && fixture.rules.player_state(0) == before_player);
    CHECK(fixture.physics.collision_buffer() == before_buffer);
    CHECK(fixture.rules.right_sink_timer() == 0 && fixture.rules.score(0) == 0 &&
          fixture.rules.score_refreshes() == 0);
    const auto events = fixture.rules.take_events();
    CHECK(events.size() == 1 && events[0].kind == RuleEventKind::unsupported &&
          events[0].handler == "EP1.right_sink.kicker_presentation");
}

TEST_CASE("M3k non-1 kicker values take the ordinary path without presentation") {
    const auto check_value = [](const std::uint8_t value) {
        Fixture fixture;
        epic::game::Ep1RulesTestAccess::set_kicker_lit(fixture.rules, 0, value);
        auto context = right_sink_context(fixture);
        CHECK(fixture.rules.dispatch_sensor(context));
        static_cast<void>(fixture.rules.take_events());
        for (unsigned call = 1; call < 5; ++call) {
            CHECK(fixture.rules.dispatch_sensor(context));
        }
        CHECK(fixture.rules.score(0) == 50000 && fixture.rules.score_refreshes() == 1);
        CHECK(fixture.rules.player_state(0).kicker_lit == value);
        CHECK(fixture.rules.left_lane_msg_toggle() == 1 && fixture.rules.right_sink_timer() == 74);
        const auto events = fixture.rules.take_events();
        CHECK(events.size() == 3 && events[0].kind == RuleEventKind::audio_sweep &&
              events[1].kind == RuleEventKind::message && events[1].value == 1537 &&
              events[2].kind == RuleEventKind::score_refresh && events[2].value == 50000);
        unsigned guard = 0;
        while (fixture.rules.right_sink_timer() != 0) {
            CHECK(fixture.rules.dispatch_sensor(context));
            if (++guard > 100U) {
                throw std::runtime_error("ordinary non-1 value did not eject");
            }
        }
        CHECK(context.x == 247 && context.y == 232 && context.vx == -120 && context.vy == 90);
    };
    check_value(2);
    check_value(255);
}

TEST_CASE("M3k number_text trace serialization preserves value buffer and extra") {
    Fixture fixture;
    epic::game::StepReport report;
    report.rule_events.push_back(epic::game::RuleEvent{epic::game::RuleEventKind::number_text,
                                                       "EP1.right_sink", 0xffffffffU, 2471U, 0U});
    const auto record = epic::game::trace_record(0, 0, fixture.physics, report);
    const std::string expected =
        "\"kind\":\"number_text\",\"handler\":\"EP1.right_sink\","
        "\"value\":4294967295,\"auxiliary\":2471,\"extra\":0";
    CHECK(record.find(expected) != std::string::npos);
}

TEST_CASE("M3h right-sink F6 unsigned-x boundary and direct F7 dispatch") {
    Fixture centre;
    auto centre_context = context_for(centre, 0xf6, 219, 212);
    CHECK(centre.rules.dispatch_sensor(centre_context));
    CHECK(centre.rules.center_hole_timer() == 49 && centre.rules.right_sink_timer() == 0);
    CHECK(centre.rules.player_state(0).req_database == 4);
    CHECK(centre.rules.player_state(0).req_basic_io == 0);

    Fixture right;
    auto right_context = context_for(right, 0xf6, 220, 212);
    CHECK(right.rules.dispatch_sensor(right_context));
    CHECK(right.rules.right_sink_timer() == 79 && right.rules.center_hole_timer() == 0);
    CHECK(right.rules.player_state(0).req_database == 2);
    CHECK(right.rules.player_state(0).req_basic_io == 4);

    Fixture negative;
    auto negative_context = context_for(negative, 0xf6, -1, 212);
    CHECK(negative.rules.dispatch_sensor(negative_context));
    CHECK(negative.rules.right_sink_timer() == 79 && negative.rules.center_hole_timer() == 0);
    CHECK(negative.rules.player_state(0).req_database == 2);
    CHECK(negative.rules.player_state(0).req_basic_io == 4);

    Fixture direct;
    auto direct_context = right_sink_context(direct, 0xf7);
    CHECK(direct.rules.dispatch_sensor(direct_context));
    CHECK(direct.rules.right_sink_timer() == 79 && direct.rules.right_sink_count() == 1);
    CHECK(direct.rules.bonus_ramps() == 1 && direct.rules.player_state(0).sink_count_for_gate == 1);
}

TEST_CASE("M3i right-sink third and fourth entries open gate and select 1583") {
    Fixture fixture;
    const auto initial_buffer = fixture.physics.collision_buffer();
    auto context = right_sink_context(fixture);
    complete_right_sink_entry(fixture, context);
    complete_right_sink_entry(fixture, context);
    CHECK(fixture.rules.score(0) == 100000);
    CHECK(fixture.rules.player_state(0).sink_count_for_gate == 2);
    CHECK(fixture.rules.player_state(0).gate0_open == 0);
    CHECK(fixture.physics.collision_buffer() == initial_buffer);
    static_cast<void>(fixture.rules.take_events());

    context = right_sink_context(fixture);
    CHECK(fixture.rules.dispatch_sensor(context));
    CHECK(fixture.rules.right_sink_timer() == 79 && fixture.rules.right_sink_count() == 3);
    CHECK(fixture.rules.bonus_ramps() == 3 && fixture.rules.player_state(0).sink_count_for_gate == 3);
    CHECK(fixture.rules.player_state(0).gate0_open == 1);
    auto events = fixture.rules.take_events();
    CHECK(events.size() == 3);
    CHECK(events[0].kind == RuleEventKind::audio && events[0].value == 11);
    CHECK(events[1].kind == RuleEventKind::lamp && events[1].value == 61 && events[1].auxiliary == 2);
    CHECK(events[2].kind == RuleEventKind::lamp && events[2].value == 54 && events[2].auxiliary == 2);
    auto expected_buffer = initial_buffer;
    for (const auto offset : epic::game::ep1_gate0_test_offsets) {
        expected_buffer.at(offset) = 1;
    }
    CHECK(fixture.physics.collision_buffer() == expected_buffer);

    advance_right_sink(fixture, context, 74);
    CHECK(fixture.rules.score(0) == 150000 && fixture.rules.score_refreshes() == 3);
    CHECK(fixture.rules.left_lane_msg_toggle() == 1);
    events = fixture.rules.take_events();
    CHECK(events.size() == 3 && events[1].kind == RuleEventKind::message && events[1].value == 1537);
    advance_right_sink(fixture, context, 0);
    static_cast<void>(fixture.rules.take_events());

    auto perturbed_buffer = expected_buffer;
    for (const auto offset : epic::game::ep1_gate0_test_offsets) {
        perturbed_buffer.at(offset) = 0x5a;
    }
    perturbed_buffer.at(0) = 0x6b;
    fixture.physics.write_ep1_collision_pixels(epic::game::ep1_gate0_test_offsets, 0x5a);
    constexpr std::array<std::uint32_t, 1> sentinel{0U};
    fixture.physics.write_ep1_collision_pixels(sentinel, 0x6b);
    CHECK(fixture.physics.collision_buffer() == perturbed_buffer);
    for (const auto offset : epic::game::ep1_gate0_test_offsets) {
        expected_buffer.at(offset) = 1;
    }
    expected_buffer.at(0) = 0x6b;

    context = right_sink_context(fixture);
    CHECK(fixture.rules.dispatch_sensor(context));
    CHECK(fixture.rules.right_sink_count() == 4 && fixture.rules.bonus_ramps() == 4);
    CHECK(fixture.rules.player_state(0).sink_count_for_gate == 4);
    CHECK(fixture.rules.player_state(0).gate0_open == 1);
    events = fixture.rules.take_events();
    CHECK(events.size() == 3 && events[1].kind == RuleEventKind::lamp && events[1].value == 61);
    CHECK(fixture.physics.collision_buffer() == expected_buffer);
    advance_right_sink(fixture, context, 74);
    CHECK(fixture.rules.score(0) == 200000 && fixture.rules.score_refreshes() == 4);
    CHECK(fixture.rules.left_lane_msg_toggle() == 0);
    events = fixture.rules.take_events();
    CHECK(events.size() == 3 && events[1].kind == RuleEventKind::message &&
          events[1].value == 1583 && events[1].auxiliary == 3);
    advance_right_sink(fixture, context, 0);
    static_cast<void>(fixture.rules.take_events());

    fixture.rules.ball_lost(fixture.physics);
    CHECK(fixture.rules.player_state(0).gate0_open == 1);
    CHECK(fixture.rules.player_state(0).sink_count_for_gate == 4);
    CHECK(fixture.rules.bonus_ramps() == 4);
    CHECK(fixture.physics.collision_buffer() == expected_buffer);

    fixture.rules.new_game(fixture.physics);
    CHECK(fixture.rules.player_state(0).gate0_open == 0);
    CHECK(fixture.rules.player_state(0).sink_count_for_gate == 0);
    CHECK(fixture.rules.right_sink_count() == 0 && fixture.rules.bonus_ramps() == 0);
    CHECK(fixture.rules.left_lane_msg_toggle() == 0 && fixture.rules.score(0) == 0);
    CHECK(fixture.physics.collision_buffer() == initial_buffer);
}

TEST_CASE("M3h right-sink ordinary entries awards and eject") {
    Fixture fixture;
    auto context = right_sink_context(fixture);
    CHECK(fixture.rules.dispatch_sensor(context));
    CHECK(fixture.rules.right_sink_timer() == 79);
    CHECK(fixture.rules.right_sink_count() == 1);
    CHECK(fixture.rules.bonus_ramps() == 1);
    CHECK(fixture.rules.player_state(0).req_basic_io == 4);
    CHECK(fixture.rules.player_state(0).req_ai == 4);
    CHECK(fixture.rules.player_state(0).req_ai2 == 4);
    CHECK(fixture.rules.player_state(0).req_database == 2);
    CHECK(fixture.rules.player_state(0).sink_count_for_gate == 1);
    CHECK(fixture.rules.player_state(0).gate0_open == 0);
    CHECK(fixture.rules.player_state(0).kicker_lit == 0);
    CHECK(fixture.rules.score(0) == 0 && fixture.rules.score_refreshes() == 0);
    CHECK(context.writeback == 1 && context.vx == 0 && context.vy == 0 && context.lockout == 1);
    auto events = fixture.rules.take_events();
    CHECK(events.size() == 2);
    CHECK(events[0].kind == RuleEventKind::audio && events[0].value == 11);
    CHECK(events[1].kind == RuleEventKind::lamp && events[1].value == 54 && events[1].auxiliary == 2);

    CHECK(fixture.rules.dispatch_sensor(context));
    CHECK(fixture.rules.right_sink_timer() == 78);
    CHECK(fixture.rules.right_sink_count() == 1 && fixture.rules.bonus_ramps() == 1);
    CHECK(fixture.rules.take_events().empty());

    advance_right_sink(fixture, context, 74);
    CHECK(fixture.rules.score(0) == 50000);
    CHECK(fixture.rules.score_refreshes() == 1);
    CHECK(fixture.rules.left_lane_msg_toggle() == 1);
    CHECK(context.writeback == 1 && context.vx == 0 && context.vy == 0 && context.lockout == 1);
    events = fixture.rules.take_events();
    CHECK(events.size() == 3);
    CHECK(events[0].kind == RuleEventKind::audio_sweep && events[0].value == 10 &&
          events[0].auxiliary == 0 && events[0].extra == 14000);
    CHECK(events[1].kind == RuleEventKind::message && events[1].value == 1537 &&
          events[1].auxiliary == 3);
    CHECK(events[2].kind == RuleEventKind::score_refresh && events[2].value == 50000 &&
          events[2].auxiliary == 1);

    advance_right_sink(fixture, context, 40);
    CHECK(fixture.rules.right_sink_timer() == 40);
    events = fixture.rules.take_events();
    CHECK(events.size() == 3);
    CHECK(events[0].kind == RuleEventKind::lamp && events[0].value == 54 && events[0].auxiliary == 1);
    CHECK(events[1].kind == RuleEventKind::lamp && events[1].value == 55 && events[1].auxiliary == 2);
    CHECK(events[2].kind == RuleEventKind::audio && events[2].value == 11);

    advance_right_sink(fixture, context, 0);
    CHECK(context.writeback == 1 && context.x == 247 && context.y == 232 &&
          context.vx == -120 && context.vy == 90 && context.lockout == 15);
    events = fixture.rules.take_events();
    CHECK(events.size() == 2);
    CHECK(events[0].kind == RuleEventKind::audio && events[0].value == 11);
    CHECK(events[1].kind == RuleEventKind::lamp && events[1].value == 55 && events[1].auxiliary == 1);

    context = right_sink_context(fixture);
    CHECK(fixture.rules.dispatch_sensor(context));
    CHECK(fixture.rules.right_sink_timer() == 79);
    CHECK(fixture.rules.right_sink_count() == 2 && fixture.rules.bonus_ramps() == 2);
    CHECK(fixture.rules.player_state(0).sink_count_for_gate == 2);
    static_cast<void>(fixture.rules.take_events());
    advance_right_sink(fixture, context, 74);
    CHECK(fixture.rules.score(0) == 100000);
    CHECK(fixture.rules.score_refreshes() == 2);
    CHECK(fixture.rules.left_lane_msg_toggle() == 0);
    events = fixture.rules.take_events();
    CHECK(events.size() == 3 && events[1].kind == RuleEventKind::message &&
          events[1].value == 1561 && events[1].auxiliary == 3);
    CHECK(events[2].kind == RuleEventKind::score_refresh && events[2].value == 100000 &&
          events[2].auxiliary == 2);
    advance_right_sink(fixture, context, 0);
    static_cast<void>(fixture.rules.take_events());
}

TEST_CASE("S1b original cycle serves all-empty before the delayed ball end") {
    Fixture optin({}, true);
    epic::game::Ep1RulesTestAccess::set_score(optin.rules, 0, 500);
    CHECK(optin.rules.original_ball_cycle());
    optin.set_only_ball(BallState{100, 399});
    optin.physics.set_ball(1, BallState{200, 399});
    epic::game::Ep1RulesTestAccess::set_mode_state(optin.rules, 4, 30, 40);

    auto events = run_frame_events(optin.physics);
    const auto& served = optin.physics.balls()[0];
    CHECK(served.active == 1 && served.x == 284 && served.vx == 0);
    CHECK(optin.physics.serve_delay() == 6 && optin.rules.balls_remaining() == 3);
    CHECK(optin.rules.game_state().mode == 4 && optin.rules.game_state().mode_seconds == 30 &&
          optin.rules.game_state().mode_frame == 40);
    CHECK(events.empty());

    while (optin.physics.serve_delay() > 2) {
        events = run_frame_events(optin.physics);
    }
    CHECK(optin.physics.serve_delay() == 2 && optin.rules.balls_remaining() == 3);
    CHECK(events.size() == 1 && events[0].kind == RuleEventKind::audio &&
          events[0].handler == "EP1.serve2" && events[0].value == 5);

    events = run_frame_events(optin.physics);
    CHECK(optin.physics.serve_delay() == 1 && optin.rules.balls_remaining() == 2);
    CHECK(optin.rules.game_state().mode == 0 && optin.rules.game_state().mode_seconds == 0 &&
          optin.rules.game_state().mode_frame == 0);
    CHECK(events.size() > 3);
    CHECK(events[0].kind == RuleEventKind::lamp && events[0].handler == "EP1.serve1" &&
          events[0].value == 20 && events[0].auxiliary == 1);
    CHECK(events[1].kind == RuleEventKind::lamp && events[1].handler == "EP1.serve1" &&
          events[1].value == 19 && events[1].auxiliary == 3);
    CHECK(std::count_if(events.begin(), events.end(), [](const auto& event) {
        return event.kind == RuleEventKind::ball_lost;
    }) == 1);
    CHECK(optin.physics.balls()[0].active == 1 && optin.physics.balls()[0].x == 284);

    events = run_frame_events(optin.physics);
    CHECK(optin.physics.serve_delay() == 0 && optin.rules.balls_remaining() == 2);
    CHECK(std::none_of(events.begin(), events.end(), [](const auto& event) {
        return event.kind == RuleEventKind::ball_lost || event.kind == RuleEventKind::lamp ||
               event.kind == RuleEventKind::audio;
    }));
}

TEST_CASE("S1b opt-in serves an already empty table while default stays idle") {
    Fixture optin({}, true);
    auto events = run_frame_events(optin.physics);
    CHECK(optin.physics.balls()[0].active == 1 && optin.physics.balls()[0].x == 284);
    CHECK(optin.physics.serve_delay() == 6 && optin.rules.balls_remaining() == 3);
    CHECK(events.empty());

    Fixture simplified;
    events = run_frame_events(simplified.physics);
    CHECK(std::none_of(simplified.physics.balls().begin(), simplified.physics.balls().end(),
                       [](const auto& ball) { return ball.active != 0; }));
    CHECK(simplified.physics.serve_delay() == 0 && simplified.rules.balls_remaining() == 3);
    CHECK(events.empty());
}

TEST_CASE("S5c final ball waits, retires its served slot and never serves after game over") {
    Fixture fixture({}, true);
    for (const unsigned expected : {2U, 1U, 0U}) {
        epic::game::Ep1RulesTestAccess::set_score(fixture.rules, 0, fixture.rules.score(0) + 10);
        fixture.set_only_ball(BallState{100, 399});
        auto events = run_frame_events(fixture.physics);
        CHECK(fixture.physics.serve_delay() == 6);
        CHECK(fixture.rules.balls_remaining() == expected + 1U);
        CHECK(std::none_of(events.begin(), events.end(), [](const auto& event) {
            return event.kind == RuleEventKind::ball_lost;
        }));

        while (fixture.physics.serve_delay() > 2) {
            static_cast<void>(run_frame_events(fixture.physics));
        }
        CHECK(fixture.physics.serve_delay() == 2);
        events = run_frame_events(fixture.physics);
        CHECK(fixture.physics.serve_delay() == 1);
        CHECK(fixture.rules.balls_remaining() == expected);
        CHECK(std::count_if(events.begin(), events.end(), [](const auto& event) {
            return event.kind == RuleEventKind::ball_lost;
        }) == 1);
        CHECK(!fixture.rules.game_over() && fixture.physics.balls()[0].active == 1);
        CHECK(fixture.rules.simulation_paused() == (expected == 0U));
        if (expected == 0U) {
            // This frame was the first of 253. Five dimming frames then lead to GAME OVER.
            for (unsigned frame = 2; frame <= 253 + 5; ++frame) {
                CHECK(!fixture.rules.game_over());
                events = run_frame_events(fixture.physics);
                CHECK(events.size() == (frame == 253 + 5 ? 1U : 0U));
            }
            CHECK(events[0].kind == RuleEventKind::message && events[0].value == 0x5a2 &&
                  events[0].auxiliary == 0x105);
            for (unsigned frame = 1; frame <= 410; ++frame) {
                events = run_frame_events(fixture.physics);
                CHECK(events.size() == (frame == 410 ? 2U : 0U));
            }
            CHECK(events[0].value == 0x33a && events[0].auxiliary == 0x100 &&
                  events[1].kind == RuleEventKind::number_text && events[1].value == fixture.rules.score(0));
            for (unsigned frame = 0; frame < 1000; ++frame) {
                CHECK(run_frame_events(fixture.physics).empty() && !fixture.rules.game_over());
            }
            fixture.physics.set_input(epic::game::FrameInput{InputBit::left}); // Any control.
            CHECK(run_frame_events(fixture.physics).empty() && !fixture.rules.game_over());
            fixture.physics.set_input(epic::game::FrameInput{});
            events = run_frame_events(fixture.physics);
            CHECK(events.size() == 1U && events[0].kind == RuleEventKind::game_over &&
                  events[0].value == fixture.rules.score(0));
            CHECK(fixture.rules.game_over() && !fixture.rules.simulation_paused());
            CHECK(std::none_of(fixture.physics.balls().begin(), fixture.physics.balls().end(),
                               [](const auto& ball) { return ball.active != 0; }));
        }
    }

    const auto events = run_frame_events(fixture.physics);
    CHECK(events.empty());
    CHECK(fixture.rules.balls_remaining() == 0 && fixture.rules.game_over());
    CHECK(fixture.physics.serve_delay() == 1);
    CHECK(std::none_of(fixture.physics.balls().begin(), fixture.physics.balls().end(),
                       [](const auto& ball) { return ball.active != 0; }));
}

TEST_CASE("S1b default simplified drain remains immediate and any drain ends mode 1") {
    Fixture simplified;
    simplified.set_only_ball(BallState{100, 399});
    auto events = run_frame_events(simplified.physics);
    CHECK(simplified.rules.balls_remaining() == 2 && simplified.physics.serve_delay() == 6);
    CHECK(std::any_of(events.begin(), events.end(), [](const auto& event) {
        return event.kind == RuleEventKind::ball_lost;
    }));

    Fixture optin({}, true);
    optin.set_only_ball(BallState{100, 399});
    optin.physics.set_ball(1, BallState{200, 100});
    epic::game::Ep1RulesTestAccess::set_mode_state(optin.rules, 1, 30, 40);
    events = run_frame_events(optin.physics);
    CHECK(optin.rules.game_state().mode == 0 && optin.rules.game_state().mode_seconds == 0 &&
          optin.rules.game_state().mode_frame == 0);
    CHECK(optin.rules.balls_remaining() == 3 && !optin.rules.game_over());
    CHECK(optin.physics.balls()[0].active == 0 && optin.physics.balls()[1].active == 1);
    CHECK(std::none_of(events.begin(), events.end(), [](const auto& event) {
        return event.kind == RuleEventKind::ball_lost;
    }));

    Fixture default_mode;
    default_mode.set_only_ball(BallState{100, 399});
    default_mode.physics.set_ball(1, BallState{200, 100});
    epic::game::Ep1RulesTestAccess::set_mode_state(default_mode.rules, 1, 30, 40);
    static_cast<void>(run_frame_events(default_mode.physics));
    CHECK(default_mode.rules.game_state().mode == 0 && default_mode.rules.game_state().mode_seconds == 0 &&
          default_mode.rules.game_state().mode_frame == 0);
    CHECK(default_mode.rules.balls_remaining() == 3 && default_mode.physics.balls()[1].active == 1);
}

TEST_CASE("S1b drain during a right-sink hold preserves the hold across the ball end") {
    Fixture fixture({}, true);
    epic::game::Ep1RulesTestAccess::set_score(fixture.rules, 0, 1000);
    auto context = right_sink_context(fixture);
    CHECK(fixture.rules.dispatch_sensor(context));
    CHECK(fixture.rules.right_sink_timer() == 79 && fixture.rules.right_sink_count() == 1);
    CHECK(fixture.rules.bonus_ramps() == 1 && context.writeback == 1 && context.lockout == 1);
    static_cast<void>(fixture.rules.take_events());

    fixture.set_only_ball(BallState{100, 399});
    auto events = run_frame_events(fixture.physics);
    CHECK(fixture.physics.serve_delay() == 6 && fixture.rules.balls_remaining() == 3);
    CHECK(fixture.rules.right_sink_timer() == 79 && fixture.rules.right_sink_count() == 1);
    CHECK(std::none_of(events.begin(), events.end(), [](const auto& event) {
        return event.kind == RuleEventKind::ball_lost;
    }));
    while (fixture.physics.serve_delay() > 2) {
        static_cast<void>(run_frame_events(fixture.physics));
    }
    events = run_frame_events(fixture.physics);
    CHECK(fixture.physics.serve_delay() == 1 && fixture.rules.balls_remaining() == 2);
    CHECK(std::count_if(events.begin(), events.end(), [](const auto& event) {
        return event.kind == RuleEventKind::ball_lost;
    }) == 1);
    CHECK(fixture.rules.right_sink_timer() == 79 && fixture.rules.right_sink_count() == 1);
    CHECK(fixture.rules.bonus_ramps() == 1 && fixture.rules.player_state(0).sink_count_for_gate == 1);
    // The entry counted one ramp, which the bonus pays without clearing it.
    CHECK(fixture.rules.score(0) == 61000 && fixture.rules.score_refreshes() == 1);

    CHECK(fixture.rules.dispatch_sensor(context));
    CHECK(fixture.rules.right_sink_timer() == 78 && fixture.rules.right_sink_count() == 1);
    CHECK(fixture.rules.bonus_ramps() == 1 && context.writeback == 1 && context.lockout == 1);
}

// ---- S5c: original ball end cs:32E9..35D0, bonus cs:35D1..3831, launch cs:0B83.
namespace {

// Drains slot 0 and returns the events of the serve_delay 1 frame.
std::vector<RuleEvent> end_ball(Fixture& fixture) {
    fixture.set_only_ball(BallState{100, 399});
    std::vector<RuleEvent> events;
    for (unsigned frame = 0; frame < 6; ++frame) {
        CHECK(!fixture.rules.simulation_paused());
        events = run_frame_events(fixture.physics);
    }
    CHECK(fixture.physics.serve_delay() == 1);
    return events;
}

std::string summary(const std::vector<RuleEvent>& events) {
    std::string result;
    for (const auto& event : events) {
        switch (event.kind) {
            case RuleEventKind::message:
                result += 'M' + std::to_string(event.value) + ':' + std::to_string(event.auxiliary) + ' ';
                break;
            case RuleEventKind::number_text: result += 'N' + std::to_string(event.value) + ' '; break;
            case RuleEventKind::score_refresh: result += "S "; break;
            case RuleEventKind::ball_lost: result += 'B' + std::to_string(event.value) + ' '; break;
            case RuleEventKind::game_over: result += "G "; break;
            case RuleEventKind::audio_sweep: result += "W "; break;
            default: break;
        }
    }
    return result;
}

void launch(Fixture& fixture) {
    fixture.physics.set_input(epic::game::FrameInput{InputBit::plunger});
    static_cast<void>(run_frame_events(fixture.physics));
    fixture.physics.set_input(epic::game::FrameInput{});
}

using CycleAccess = epic::game::Ep1RulesTestAccess;

} // namespace

TEST_CASE("S5c ball that scored nothing is played again") {
    Fixture fixture({}, true);
    CycleAccess::set_bonus_counters(fixture.rules, {1, 2, 3, 4, 5});
    CycleAccess::set_bonus_multiplier(fixture.rules, 0, 4);
    for (unsigned attempt = 0; attempt < 5; ++attempt) {
        CHECK(summary(end_ball(fixture)) == "M2559:264 W ");
        CHECK(fixture.rules.balls_remaining() == 3 && fixture.rules.score(0) == 0 &&
              fixture.rules.player_state(0).bonus_multiplier == 4);
    }
    CHECK((CycleAccess::bonus_counters(fixture.rules) == std::array<std::uint16_t, 5>{1, 2, 3, 4, 5}));
    // One point is enough, and the next ball starts from the paid score.
    CycleAccess::set_score(fixture.rules, 0, 1);
    CHECK(summary(end_ball(fixture)).find("B2 W ") != std::string::npos);
    CHECK(fixture.rules.ball_start_score() == fixture.rules.score(0));
    CHECK(summary(end_ball(fixture)) == "M2559:264 W ");
}

TEST_CASE("S5c bonus is paid once per multiplier step and its counters live until launch") {
    for (std::uint16_t multiplier = 1; multiplier <= 5; ++multiplier) {
        Fixture fixture({}, true);
        CycleAccess::set_score(fixture.rules, 0, 7);
        CycleAccess::set_bonus_multiplier(fixture.rules, 0, multiplier);
        CycleAccess::set_bonus_counters(fixture.rules, {3, 0, 12, 250, 1});
        CycleAccess::set_millions_count(fixture.rules, 6);
        const std::uint32_t bonus = 3U * 400000U + 12U * 200000U + 99U * 60000U + 300000U;
        std::string expected = "M797:100 N" + std::to_string(bonus) + ' ';
        for (unsigned step = 0; step < multiplier; ++step) {
            expected += "S ";
        }
        CHECK(summary(end_ball(fixture)) == expected + "B2 W ");
        CHECK(fixture.rules.score(0) == 7U + multiplier * bonus);
        CHECK(fixture.rules.score_refreshes() == multiplier);
        CHECK(fixture.rules.player_state(0).bonus_multiplier == 1);
        // 250 was clamped in place; nothing else is cleared before the launch.
        CHECK((CycleAccess::bonus_counters(fixture.rules) == std::array<std::uint16_t, 5>{3, 0, 12, 99, 1}));
        CHECK(fixture.rules.millions_count() == 6);
        launch(fixture);
        CHECK(summary(run_frame_events(fixture.physics)) == "M803:1 ");
        CHECK((CycleAccess::bonus_counters(fixture.rules) == std::array<std::uint16_t, 5>{}));
        CHECK(fixture.rules.millions_count() == 0);
    }
}

TEST_CASE("S5c each counter has its own unit and an empty bonus still ends the ball") {
    const std::array<std::uint32_t, 5> units{400000, 100000, 200000, 60000, 300000};
    for (std::size_t index = 0; index < units.size(); ++index) {
        Fixture fixture({}, true);
        CycleAccess::set_score(fixture.rules, 0, 10);
        std::array<std::uint16_t, 5> counters{};
        counters[index] = 7;
        CycleAccess::set_bonus_counters(fixture.rules, counters);
        static_cast<void>(end_ball(fixture));
        CHECK(fixture.rules.score(0) == 10U + 7U * units[index]);
    }
    Fixture fixture({}, true);
    CycleAccess::set_score(fixture.rules, 0, 10);
    CycleAccess::set_bonus_multiplier(fixture.rules, 0, 3);
    CHECK(summary(end_ball(fixture)) == "M797:100 M2749:256 S S S B2 W ");
    CHECK(fixture.rules.score(0) == 10 && fixture.rules.player_state(0).bonus_multiplier == 1);
}

TEST_CASE("S5c tilt loses the bonus and the ball even without points") {
    Fixture fixture({}, true);
    CycleAccess::set_bonus_counters(fixture.rules, {1, 1, 1, 1, 1});
    CycleAccess::set_mode_state(fixture.rules, 3, 30, 5);
    fixture.set_only_ball(BallState{100, 200});
    std::string seen;
    for (unsigned frame = 0; frame < 60 && !fixture.physics.tilted(); ++frame) {
        fixture.physics.set_ball(0, BallState{100, 200});
        fixture.physics.set_input(epic::game::FrameInput{InputBit::nudge_a});
        seen += summary(run_frame_events(fixture.physics));
    }
    fixture.physics.set_input(epic::game::FrameInput{});
    CHECK(fixture.physics.tilted() && seen == "M2619:258 ");
    CHECK(fixture.rules.mode() == 3 && fixture.rules.game_state().mode_seconds == 0);
    const auto refreshes = fixture.rules.score_refreshes();
    CHECK(summary(end_ball(fixture)) == "M797:100 M2749:256 S B2 W ");
    CHECK(!fixture.physics.tilted() && fixture.rules.score(0) == 0 && fixture.rules.mode() == 0);
    CHECK(fixture.rules.score_refreshes() == refreshes + 1);
    CHECK((CycleAccess::bonus_counters(fixture.rules) == std::array<std::uint16_t, 5>{}));

    Fixture legacy;
    legacy.physics.set_tilted(false);
    legacy.rules.tilt_started();
    CHECK(legacy.rules.take_events().empty());
}

TEST_CASE("S5c next ball lights the random skill lane") {
    for (std::uint8_t rng = 0; rng < 4; ++rng) {
        Fixture fixture({}, true);
        CycleAccess::set_score(fixture.rules, 0, 10);
        CycleAccess::set_skill_lane_rng(fixture.rules, rng);
        const auto events = end_ball(fixture);
        const auto expected = static_cast<std::uint32_t>((rng + 6U) % 4U);
        CHECK(fixture.rules.game_state().skill_lane == expected);
        const auto lit = std::find_if(events.begin(), events.end(), [](const auto& event) {
            return event.kind == RuleEventKind::lamp && event.value >= 2 && event.value <= 5;
        });
        CHECK(lit != events.end() && lit->value == expected + 2U && lit->auxiliary == 3);
        for (std::uint32_t slot = 32; slot <= 41; ++slot) {
            CHECK(std::count_if(events.begin(), events.end(), [&](const auto& event) {
                return event.kind == RuleEventKind::lamp && event.value == slot && event.auxiliary == 1;
            }) == 1);
        }
        CHECK(events.back().kind == RuleEventKind::audio_sweep && events.back().value == 15 &&
              events.back().auxiliary == 0 && events.back().extra == 5000);
    }
}

TEST_CASE("S5c game starts with a waiting ball and no ball end") {
    Fixture fixture({}, true);
    fixture.rules.new_game(fixture.physics);
    CHECK(fixture.physics.balls()[0].active == 1 && fixture.physics.balls()[0].x == 284 &&
          fixture.physics.balls()[0].y == 336 && fixture.physics.serve_delay() == 0);
    CHECK(fixture.rules.game_state().skill_lane == 2 && fixture.rules.ball_start_score() == 0);
    CHECK(summary(fixture.rules.take_events()) == "M1393:6 ");
    for (unsigned frame = 0; frame < 20; ++frame) {
        CHECK(run_frame_events(fixture.physics).empty());
    }
    launch(fixture);
    CHECK(summary(run_frame_events(fixture.physics)) == "M803:1 ");
}

TEST_CASE("S5c end of game freezes play until a fresh press, then restarts on another") {
    for (const auto button : {InputBit::enter, InputBit::plunger, InputBit::space}) {
        Fixture fixture({}, true);
        const epic::game::FrameInput held{button};
        for (unsigned ball = 0; ball < 3; ++ball) {
            CycleAccess::set_score(fixture.rules, 0, fixture.rules.score(0) + 10);
            fixture.set_only_ball(BallState{100, 399});
            for (unsigned frame = 0; frame < 5; ++frame) {
                static_cast<void>(run_frame_events(fixture.physics));
            }
            if (ball == 2) {
                fixture.physics.set_input(held);
            }
            static_cast<void>(run_frame_events(fixture.physics));
        }
        CHECK(fixture.rules.simulation_paused());
        const auto rng = fixture.rules.game_state().skill_lane_rng;
        const auto waiting = fixture.physics.balls()[0];
        static_cast<void>(run_frame_events(fixture.physics));
        CHECK(!fixture.rules.game_over());
        static_cast<void>(run_frame_events(fixture.physics));
        if (button != InputBit::enter) { // The original tests that key's level.
            for (unsigned frame = 0; frame < 20; ++frame) {
                static_cast<void>(run_frame_events(fixture.physics));
            }
            CHECK(!fixture.rules.game_over() && fixture.rules.game_state().skill_lane_rng == rng);
            CHECK(fixture.physics.balls()[0] == waiting && fixture.physics.serve_delay() == 1);
            fixture.physics.set_input(epic::game::FrameInput{});
            static_cast<void>(run_frame_events(fixture.physics));
            CHECK(!fixture.rules.game_over());
            fixture.physics.set_input(held);
            CHECK(run_frame_events(fixture.physics).empty());
        }
        std::string seen;
        for (unsigned frame = 0; frame < 5; ++frame) {
            seen += summary(run_frame_events(fixture.physics));
        }
        CHECK(seen == "M1442:261 ");
        // GAME OVER does not even count frames while that key is still down.
        for (unsigned frame = 0; frame < 600; ++frame) {
            CHECK(run_frame_events(fixture.physics).empty());
        }
        const auto frame_with = [&](const epic::game::FrameInput input) {
            fixture.physics.set_input(input);
            return summary(run_frame_events(fixture.physics));
        };
        CHECK(frame_with({}).empty() && frame_with(held).empty());
        CHECK(frame_with({}) == "M826:256 N30 ");
        CHECK(!fixture.rules.game_over() && frame_with(held).empty() && frame_with({}) == "G ");
        fixture.physics.set_input(held);
        CHECK(fixture.rules.game_over() && fixture.rules.score(0) == 30);
        for (unsigned frame = 0; frame < 5; ++frame) {
            CHECK(run_frame_events(fixture.physics).empty());
        }
        CHECK(fixture.rules.game_over());
        fixture.physics.set_input(epic::game::FrameInput{});
        static_cast<void>(run_frame_events(fixture.physics));
        fixture.physics.set_input(held);
        static_cast<void>(run_frame_events(fixture.physics));
        CHECK(!fixture.rules.game_over() && fixture.rules.balls_remaining() == 3 && fixture.rules.score(0) == 0);
    }
}

TEST_CASE("S7a options: balls, gravity and what the simplified cycle refuses") {
    Fixture fixture({}, true);
    epic::game::GameOptions options;
    options.balls = 5;
    options.gravity = -1;
    fixture.rules.set_options(options);
    fixture.rules.new_game(fixture.physics);
    CHECK(fixture.rules.balls_remaining() == 5 && fixture.rules.ball_number() == 1);
    CHECK(fixture.physics.parameters()[9] == fixture.data.parameters[9] - 1);
    fixture.rules.new_game(fixture.physics); // Not cumulative.
    CHECK(fixture.physics.parameters()[9] == fixture.data.parameters[9] - 1);
    for (const auto& [balls, gravity, demo, players] :
         {std::tuple{0U, 0, false, 1U}, {10U, 0, false, 1U}, {3U, 2, false, 1U}, {3U, 0, true, 2U}}) {
        epic::game::GameOptions refused;
        refused.balls = balls;
        refused.gravity = gravity;
        refused.demo = demo;
        refused.players = players;
        CHECK_THROWS(fixture.rules.set_options(refused));
    }
    CHECK(fixture.rules.options() == options);
    Fixture simplified;
    CHECK_THROWS(simplified.rules.set_options(options));
}

TEST_CASE("S7a demo launches at full charge, flips under the ball and ends on a key") {
    using epic::game::InputKey;
    Fixture fixture({}, true);
    epic::game::GameOptions options;
    options.demo = true;
    fixture.rules.set_options(options);
    fixture.rules.new_game(fixture.physics);
    const auto frame = [&](const InputKey key) {
        fixture.physics.set_input(epic::game::FrameInput{key});
        fixture.physics.run_frame();
    };
    const auto lane = fixture.physics.balls()[0];
    unsigned charging = 0;
    while (fixture.physics.plunger_charge() != 0 || charging == 0) {
        fixture.set_only_ball(lane); // This table has no floor.
        frame(InputKey::none);
        CHECK(++charging < 100);
    }
    CHECK(charging == fixture.data.plunger.maximum / 12U + 2U); // Released on the frame after the last step.
    CHECK(fixture.physics.balls()[0].vy < lane.vy);

    // Left under 0x58..0x8a, right under 0x94..0xc1, ten frames after the ball has gone.
    for (const bool left : {true, false}) {
        BallState ball;
        ball.active = 1;
        ball.x = left ? 0x8a : 0x94;
        ball.y = 0x15e;
        fixture.set_only_ball(ball);
        frame(InputKey::none);
        const auto held = fixture.physics.input();
        CHECK(held.contains(left ? InputBit::left : InputBit::right) &&
              !held.contains(left ? InputBit::right : InputBit::left));
        ball.x = 0x8f; // Between the two.
        ball.y = 100;
        for (unsigned after = 0; after < 11; ++after) {
            fixture.set_only_ball(ball);
            frame(InputKey::none);
            CHECK((fixture.physics.input().bits != 0) == (after < 10));
        }
    }

    // A ball at rest gets a push on its 25th frame.
    BallState still;
    still.active = 1;
    still.x = 60;
    still.y = 200;
    unsigned pushed = 0;
    for (unsigned count = 0; count < 27; ++count) {
        fixture.set_only_ball(still);
        frame(InputKey::none);
        pushed += fixture.physics.balls()[0].vx != 0 ? count : 0U;
    }
    CHECK(pushed == 25);

    CHECK(!fixture.rules.simulation_paused());
    frame(InputKey::other);
    for (unsigned pass = 1; pass < 18; ++pass) {
        CHECK(fixture.rules.simulation_paused() && !fixture.rules.left_game());
        frame(InputKey::none);
    }
    CHECK(fixture.rules.left_game() && fixture.rules.game_over());

    // The first frames ignore the key that chose the demo.
    fixture.rules.new_game(fixture.physics);
    frame(InputKey::other);
    CHECK(!fixture.rules.simulation_paused());
}

TEST_CASE("S7a the view follows the lowest ball, the arrows and the hidden panel") {
    using epic::game::FrameInput;
    using epic::game::InputKey;
    Fixture fixture({}, true);
    fixture.rules.new_game(fixture.physics);
    const auto frame = [&](const FrameInput input) {
        fixture.physics.set_input(input);
        fixture.physics.run_frame();
        return fixture.rules.view();
    };
    CHECK(frame({}).scroll == 178 && fixture.rules.view().split_line == 0x1b9);
    FrameInput up;
    up.view_up = true;
    FrameInput down;
    down.view_down = true;
    // The arrows act after the view of their frame, only in the lane, and stop the plunger.
    CHECK(frame(up).scroll == 178 && frame(up).scroll == 177 && frame(up).scroll == 176);
    auto both = up;
    both.bits = 4;
    static_cast<void>(frame(both));
    CHECK(fixture.physics.plunger_charge() == 0);
    CHECK(frame(down).scroll == 174 && frame(down).scroll == 175);
    for (unsigned count = 0; count < 300; ++count) {
        static_cast<void>(frame(up));
    }
    CHECK(frame({}).scroll == 1);
    static_cast<void>(frame(FrameInput{InputBit::plunger}));
    static_cast<void>(frame({}));
    CHECK(frame({}).scroll > 170); // The launch gives the view back to the ball.

    BallState ball;
    ball.active = 1;
    ball.x = 100;
    ball.y = 200;
    const auto place = [&](const FrameInput input = {}) {
        fixture.set_only_ball(ball);
        return static_cast<int>(frame(input).scroll);
    };
    int before = place();
    while (before != 80) {
        const int next = place();
        CHECK(before - next == std::max((before - 80) / 4, 1));
        before = next;
    }
    static_cast<void>(place(FrameInput{InputBit::nudge_a}));
    CHECK(place() == 72); // Ten rows away, a quarter of them back.

    // T, then S)low: the view jumps to the ball at once and then moves by eighths.
    ball.y = 298;
    static_cast<void>(place(FrameInput{InputKey::tracking}));
    CHECK(fixture.rules.simulation_paused());
    static_cast<void>(place(FrameInput{InputKey::other}));
    static_cast<void>(place(FrameInput{InputKey::sound}));
    for (unsigned count = 0; count < 3; ++count) {
        static_cast<void>(place());
    }
    CHECK(!fixture.rules.simulation_paused() && place() == 178);
    ball.y = 218;
    CHECK(place() == 168);

    // Enter: two video lines a frame until the whole screen shows the table, and back.
    ball.y = 320;
    for (unsigned count = 0; count < 60; ++count) {
        static_cast<void>(place());
    }
    unsigned moving = 0;
    static_cast<void>(place(FrameInput{InputKey::panel}));
    while (fixture.rules.view().split_line != 0x1e0) {
        static_cast<void>(place());
        CHECK(++moving < 60);
    }
    CHECK(moving == 21);
    for (unsigned count = 0; count < 40; ++count) {
        static_cast<void>(place());
    }
    CHECK((fixture.rules.view() == epic::game::TableView{159, 0x1e0}));
    static_cast<void>(place(FrameInput{InputKey::panel}));
    for (unsigned count = 0; count < 60; ++count) {
        static_cast<void>(place());
    }
    CHECK((fixture.rules.view() == epic::game::TableView{178, 0x1b9}));
}

TEST_CASE("S6b pause and quit stop a frame half-way and lose nothing of it") {
    using epic::game::InputKey;
    for (const bool quit : {false, true}) {
        Fixture plain({}, true);
        Fixture stopped({}, true);
        for (auto* fixture : {&plain, &stopped}) {
            fixture->rules.new_game(fixture->physics);
            fixture->set_only_ball(BallState{100, 60, 90, -30});
        }
        const auto frame = [](Fixture& fixture, const epic::game::FrameInput input) {
            fixture.physics.set_input(input);
            return run_frame_events(fixture.physics);
        };
        for (unsigned index = 0; index < 40; ++index) {
            // Flippers and nudges on both sides of the interruption.
            const epic::game::FrameInput held(static_cast<std::uint8_t>((index * 7U) % 32U & ~4U));
            const auto expected = frame(plain, held);
            if (index % 9 == 4) {
                auto pressed = held;
                pressed.key = quit ? InputKey::quit : InputKey::pause;
                static_cast<void>(frame(stopped, pressed));
                CHECK(stopped.rules.simulation_paused() && stopped.rules.play_interrupted());
                const auto balls = stopped.physics.balls();
                const std::vector<BallState> still(balls.begin(), balls.end());
                const auto rng = stopped.rules.game_state().skill_lane_rng;
                const auto wait = [&](const InputKey key, const unsigned frames) {
                    for (unsigned repeat = 0; repeat < frames; ++repeat) {
                        CHECK(frame(stopped, epic::game::FrameInput{key}).empty());
                        CHECK(stopped.rules.play_interrupted() && stopped.rules.game_state().skill_lane_rng == rng);
                        CHECK(std::equal(still.begin(), still.end(), stopped.physics.balls().begin()));
                    }
                };
                if (quit) {
                    wait(InputKey::quit, 5);
                    wait(InputKey::none, 200);
                    wait(InputKey::pause, 3); // Not an answer.
                    wait(InputKey::other, 3);
                    wait(InputKey::no, 3); // The answer, then two frames without the text.
                } else {
                    wait(InputKey::pause, 5);
                    wait(InputKey::none, 200);
                    wait(InputKey::other, 7);
                }
                static_cast<void>(frame(stopped, held)); // The rest of the interrupted frame.
            } else {
                static_cast<void>(frame(stopped, held));
            }
            CHECK(!stopped.rules.simulation_paused());
            CHECK(std::equal(plain.physics.balls().begin(), plain.physics.balls().end(),
                             stopped.physics.balls().begin()));
            CHECK(plain.rules.player_state(0) == stopped.rules.player_state(0));
            CHECK(plain.rules.game_state().skill_lane_rng == stopped.rules.game_state().skill_lane_rng);
            CHECK(plain.physics.tilted() == stopped.physics.tilted());
        }
    }
}

TEST_CASE("S6b scenarios name the pause and quit keys") {
    using epic::game::InputKey;
    const auto scenario = epic::game::parse_scenario(
        R"({"table":1,"ball":{"x":1,"y":2},"inputs":[4,{"key":"quit"},{"left":true,"key":"addBall"},{"enter":true}]})");
    CHECK(scenario.input(0) == epic::game::FrameInput{InputBit::plunger});
    CHECK(scenario.input(1) == epic::game::FrameInput{InputKey::quit});
    CHECK(scenario.input(2).key == InputKey::add_ball && scenario.input(2).contains(InputBit::left));
    CHECK(scenario.input(3) == epic::game::FrameInput{InputBit::enter});
    CHECK_THROWS(epic::game::parse_scenario(R"({"table":1,"ball":{"x":1,"y":2},"inputs":[{"key":"escape"}]})"));
    CHECK_THROWS(epic::game::parse_scenario(R"({"table":1,"ball":{"x":1,"y":2},"inputs":[{"key":1}]})"));
}

TEST_CASE("S6b quit screen adds a ball with B and leaves the game with Y") {
    using epic::game::InputKey;
    Fixture fixture({}, true);
    fixture.rules.new_game(fixture.physics);
    CycleAccess::set_score(fixture.rules, 0, 1230);
    const auto frame = [&](const InputKey key) {
        fixture.physics.set_input(epic::game::FrameInput{key});
        return summary(run_frame_events(fixture.physics));
    };
    static_cast<void>(frame(InputKey::none)); // Drops the new game's own events.
    CHECK(frame(InputKey::add_ball).empty() && fixture.physics.balls()[1].active == 0);
    CHECK(frame(InputKey::yes).empty() && !fixture.rules.simulation_paused());
    CHECK(frame(InputKey::quit) == "M2685:259 ");
    static_cast<void>(frame(InputKey::add_ball));
    CHECK(fixture.physics.balls()[1].active == 0);
    for (unsigned index = 0; index < 3; ++index) {
        static_cast<void>(frame(InputKey::no));
        CHECK(fixture.physics.balls()[1].active == 0);
    }
    static_cast<void>(frame(InputKey::no));
    const auto ball = fixture.physics.balls()[1];
    CHECK(!fixture.rules.simulation_paused() && ball.active == 1);
    CHECK(ball.x >= 98 && ball.x <= 100 && ball.y >= 210 && ball.y <= 212 && ball.vx == -40);
    static_cast<void>(frame(InputKey::none));

    CHECK(frame(InputKey::quit) == "M2685:259 " && frame(InputKey::yes).empty());
    for (unsigned pass = 1; pass < 18; ++pass) {
        CHECK(frame(InputKey::none).empty() && !fixture.rules.game_over() && !fixture.rules.left_game());
    }
    CHECK(frame(InputKey::none) == "G ");
    CHECK(fixture.rules.game_over() && fixture.rules.left_game() && !fixture.rules.simulation_paused());
    CHECK(fixture.rules.score(0) == 1230 && fixture.rules.balls_remaining() == 3);
    CHECK(std::none_of(fixture.physics.balls().begin(), fixture.physics.balls().end(),
                       [](const BallState& slot) { return slot.active != 0; }));
    CHECK(frame(InputKey::quit).empty() && !fixture.rules.simulation_paused());
    fixture.rules.new_game(fixture.physics);
    CHECK(!fixture.rules.left_game() && !fixture.rules.game_over());
}

TEST_CASE("S6b neither screen exists in the simplified cycle or after the last ball") {
    using epic::game::InputKey;
    Fixture simple;
    for (const auto key : {InputKey::pause, InputKey::quit}) {
        simple.physics.set_input(epic::game::FrameInput{key});
        static_cast<void>(run_frame_events(simple.physics));
        CHECK(!simple.rules.simulation_paused());
    }
    Fixture fixture({}, true);
    for (unsigned ball = 0; ball < 3; ++ball) {
        CycleAccess::set_score(fixture.rules, 0, fixture.rules.score(0) + 10);
        static_cast<void>(end_ball(fixture));
    }
    CHECK(fixture.rules.simulation_paused());
    fixture.physics.set_input(epic::game::FrameInput{InputKey::quit});
    static_cast<void>(run_frame_events(fixture.physics));
    CHECK(fixture.rules.simulation_paused() && !fixture.rules.play_interrupted());
}

TEST_CASE("S6a players take turns and keep their own table state") {
    for (std::size_t count = 1; count <= 4; ++count) {
        Fixture fixture({}, true);
        fixture.rules.set_player_count(count);
        fixture.rules.new_game(fixture.physics);
        CHECK(fixture.rules.player_count() == count && fixture.rules.current_player() == 0);
        std::array<std::uint32_t, 4> totals{};
        for (unsigned ball = 1; ball <= 3; ++ball) {
            for (std::size_t player = 0; player < count; ++player) {
                CHECK(fixture.rules.current_player() == player && fixture.rules.balls_remaining() == 4U - ball);
                // A ball without points comes back to the same player.
                CHECK(summary(end_ball(fixture)) == "M2559:264 W ");
                CHECK(fixture.rules.current_player() == player && fixture.rules.balls_remaining() == 4U - ball);

                auto expected = fixture.rules.player_state(player);
                CHECK(expected.score == totals[player]);
                expected.score += static_cast<std::uint32_t>(player + 1U) * 10U;
                CycleAccess::set_score(fixture.rules, player, expected.score);
                if (ball == 1) {
                    // One lit lane and a hole level each; the others must not see them.
                    auto context = context_for(fixture, 0xfa, 169 + 30 * static_cast<int>(player), 31);
                    CycleAccess::set_phys_level(fixture.rules, player, static_cast<std::uint16_t>(player + 1U));
                    fixture.physics.set_ball(0, BallState{100, 200});
                    CHECK(fixture.rules.dispatch_sensor(context));
                    expected = fixture.rules.player_state(player);
                }
                totals[player] = expected.score;
                std::vector<epic::game::Ep1PlayerState> others;
                for (std::size_t other = 0; other < 4; ++other) {
                    others.push_back(fixture.rules.player_state(other));
                }
                static_cast<void>(fixture.rules.take_events());
                const auto events = summary(end_ball(fixture));
                const bool last = player + 1U == count;
                CHECK(events.find('B' + std::to_string(last ? 3U - ball : 4U - ball) + ' ') != std::string::npos);
                for (std::size_t other = 0; other < 4; ++other) {
                    CHECK(fixture.rules.player_state(other) == (other == player ? expected : others[other]));
                }
                if (ball < 3 || !last) {
                    const auto next = last ? 0U : player + 1U;
                    CHECK(fixture.rules.current_player() == next && !fixture.rules.simulation_paused());
                    CHECK(fixture.rules.ball_start_score() == fixture.rules.score(next));
                }
            }
        }
        CHECK(fixture.rules.simulation_paused() && fixture.rules.balls_remaining() == 0 &&
              fixture.rules.current_player() == count - 1U);
        fixture.rules.new_game(fixture.physics);
        CHECK(fixture.rules.player_count() == count && fixture.rules.current_player() == 0 &&
              fixture.rules.score(count - 1U) == 0 && !fixture.rules.simulation_paused());
    }
    Fixture fixture({}, true);
    CHECK_THROWS(fixture.rules.set_player_count(0));
    CHECK_THROWS(fixture.rules.set_player_count(5));
    Fixture legacy;
    legacy.rules.set_player_count(1);
    CHECK_THROWS(legacy.rules.set_player_count(2));
}

TEST_CASE("S6a gate pixels follow the launching player, not the change of player") {
    Fixture fixture({}, true);
    fixture.rules.set_player_count(2);
    fixture.rules.new_game(fixture.physics);
    CycleAccess::set_gate0_open(fixture.rules, 0, 1);
    const auto pixels = [&](const std::uint8_t value) {
        return std::all_of(epic::game::ep1_gate0_test_offsets.begin(), epic::game::ep1_gate0_test_offsets.end(),
                           [&](const auto offset) { return fixture.physics.collision_buffer()[offset] == value; });
    };
    launch(fixture);
    static_cast<void>(run_frame_events(fixture.physics));
    CHECK(pixels(0x01));
    CycleAccess::set_score(fixture.rules, 0, 10);
    static_cast<void>(end_ball(fixture));
    CHECK(fixture.rules.current_player() == 1 && pixels(0x01)); // cs:352F touches no pixel.
    launch(fixture);
    static_cast<void>(run_frame_events(fixture.physics));
    CHECK(pixels(0xeb));
    CycleAccess::set_score(fixture.rules, 1, 10);
    static_cast<void>(end_ball(fixture));
    launch(fixture);
    static_cast<void>(run_frame_events(fixture.physics));
    CHECK(fixture.rules.current_player() == 0 && pixels(0x01));
}

TEST_CASE("S1a skill lane RNG advances modulo four once per frame") {
    Fixture fixture;
    CHECK(fixture.rules.game_state().skill_lane_rng == 0);
    for (const std::uint8_t expected : {std::uint8_t{1}, std::uint8_t{2}, std::uint8_t{3},
                                        std::uint8_t{0}}) {
        fixture.rules.frame_counters(fixture.physics);
        CHECK(fixture.rules.game_state().skill_lane_rng == expected);
    }
    epic::game::Ep1RulesTestAccess::set_skill_lane_rng(fixture.rules, 0);
    fixture.physics.run_frame();
    CHECK(fixture.rules.game_state().skill_lane_rng == 1);
    fixture.physics.run_frame();
    CHECK(fixture.rules.game_state().skill_lane_rng == 2);
}

TEST_CASE("S1a new game increments game_running without resetting RNG") {
    Fixture fixture;
    epic::game::Ep1RulesTestAccess::set_skill_lane_rng(fixture.rules, 3);
    fixture.rules.new_game(fixture.physics);
    CHECK(fixture.rules.game_state().game_running == 1);
    CHECK(fixture.rules.game_state().skill_lane_rng == 3);
    fixture.rules.new_game(fixture.physics);
    CHECK(fixture.rules.game_state().game_running == 2);
    CHECK(fixture.rules.game_state().skill_lane_rng == 3);

    epic::game::Ep1RulesTestAccess::set_game_running(fixture.rules, 0xffffU);
    epic::game::Ep1RulesTestAccess::set_mode_state(fixture.rules, 7, 30, 40);
    fixture.rules.new_game(fixture.physics);
    CHECK(fixture.rules.game_state().game_running == 0);
    CHECK(fixture.rules.game_state().skill_lane_rng == 3);
    CHECK(fixture.rules.game_state().mode == 7 && fixture.rules.game_state().mode_seconds == 30 &&
          fixture.rules.game_state().mode_frame == 40);
}

TEST_CASE("S1a skill lane uses game scope with established reset behavior") {
    Fixture fixture;
    auto context = context_for(fixture, 0xfa, 169, 31);
    CHECK(fixture.rules.dispatch_sensor(context));
    CHECK(fixture.rules.game_state().skill_lane == 0xffffU);
    fixture.rules.ball_lost(fixture.physics);
    CHECK(fixture.rules.game_state().skill_lane == 0xffffU);
    fixture.rules.new_game(fixture.physics);
    CHECK(fixture.rules.game_state().skill_lane == 0);
    CHECK(fixture.rules.game_state().power_level == 0);
    CHECK(fixture.rules.game_state().game_running == 1);
}

TEST_CASE("M3k FB mode zero records kicker objective and hint without score") {
    Fixture fixture;
    auto context = context_for(fixture, 0xfb, 98, 30);
    CHECK(fixture.rules.dispatch_sensor(context));
    CHECK(fixture.rules.player_state(0).kicker_lit == 1);
    CHECK(fixture.rules.player_state(0).req_ai2 == 0x10);
    CHECK(fixture.rules.bonus_left_lanes() == 1 && fixture.rules.mode() == 0);
    CHECK(fixture.rules.score(0) == 0 && fixture.rules.score_refreshes() == 0);
    CHECK(context.lockout == 15);
    const auto events = fixture.rules.take_events();
    CHECK(events.size() == 3);
    CHECK(events[0].kind == RuleEventKind::audio_sweep && events[0].handler == "EP1.FB.left_lane" &&
          events[0].value == 13 && events[0].auxiliary == 10 && events[0].extra == 16000);
    CHECK(events[1].kind == RuleEventKind::lamp && events[1].value == 7 && events[1].auxiliary == 3);
    CHECK(events[2].kind == RuleEventKind::message && events[2].value == 910 && events[2].auxiliary == 1);
}

TEST_CASE("S5a FB scores the mode-1 jackpot and keeps the ordinary path in every other mode") {
    Fixture fixture;
    std::uint16_t lanes = 0;
    for (const std::uint16_t mode : {std::uint16_t{0}, std::uint16_t{2}, std::uint16_t{3},
                                     std::uint16_t{4}, std::uint16_t{999}}) {
        auto context = context_for(fixture, 0xfb, 98, 30);
        epic::game::Ep1RulesTestAccess::set_mode_state(fixture.rules, mode, 30, 40);
        CHECK(fixture.rules.dispatch_sensor(context));
        CHECK(fixture.rules.bonus_left_lanes() == ++lanes && fixture.rules.score(0) == 0);
        CHECK(fixture.rules.mode() == mode && fixture.rules.game_state().mode_seconds == 30 &&
              fixture.rules.game_state().mode_frame == 40 && context.lockout == 15);
        const auto events = fixture.rules.take_events();
        CHECK(events.size() == 3 && events[2].kind == RuleEventKind::message &&
              events[2].value == 910 && events[2].auxiliary == 1);
    }

    epic::game::Ep1RulesTestAccess::set_mode_state(fixture.rules, 1, 30, 40);
    auto context = context_for(fixture, 0xfb, 98, 30);
    const auto before = context;
    CHECK(fixture.rules.dispatch_sensor(context));
    CHECK(fixture.rules.score(0) == 15000000 && fixture.rules.score_refreshes() == 1);
    CHECK(fixture.rules.game_state().mode == 0 && fixture.rules.game_state().mode_seconds == 0 &&
          fixture.rules.game_state().mode_frame == 0);
    CHECK(fixture.rules.bonus_left_lanes() == lanes + 1U &&
          fixture.rules.player_state(0).kicker_lit == 1 &&
          (fixture.rules.player_state(0).req_ai2 & 0x10U) != 0);
    CHECK(context.lockout == 15 && context.writeback == 0 && context.x == before.x &&
          context.y == before.y && context.vx == before.vx && context.vy == before.vy);
    const auto events = fixture.rules.take_events();
    CHECK(events.size() == 6);
    CHECK(events[0].kind == RuleEventKind::audio_sweep && events[0].value == 13 &&
          events[0].auxiliary == 10 && events[0].extra == 16000);
    CHECK(events[1].kind == RuleEventKind::lamp && events[1].value == 7 && events[1].auxiliary == 3);
    CHECK(events[2].kind == RuleEventKind::lamp && events[2].value == 8 && events[2].auxiliary == 1);
    CHECK(events[3].kind == RuleEventKind::message && events[3].value == 2487 &&
          events[3].auxiliary == 0x0103);
    CHECK(events[4].kind == RuleEventKind::score_refresh);
    CHECK(events[5].kind == RuleEventKind::audio_sweep && events[5].value == 10 &&
          events[5].auxiliary == 15 && events[5].extra == 12000);

    fixture.rules.ball_lost(fixture.physics);
    CHECK(fixture.rules.bonus_left_lanes() == lanes + 1U);
    fixture.physics.set_tilted(true);
    fixture.rules.ball_lost(fixture.physics);
    CHECK(fixture.rules.bonus_left_lanes() == 0 && fixture.rules.mode() == 0);
}

TEST_CASE("M3j gate timer closes exact pixels only at frame 120") {
    Fixture fixture;
    const auto initial_buffer = fixture.physics.collision_buffer();
    open_gate_with_three_entries(fixture);
    auto expected_open = initial_buffer;
    for (const auto offset : epic::game::ep1_gate0_test_offsets) {
        expected_open.at(offset) = 1;
    }
    static_cast<void>(fixture.rules.take_events());

    fixture.rules.frame_timers(fixture.physics);
    CHECK(fixture.rules.gate_timer() == 0 && fixture.rules.player_state(0).gate0_open == 1);
    CHECK(fixture.rules.player_state(0).sink_count_for_gate == 3);
    CHECK(fixture.physics.collision_buffer() == expected_open);
    CHECK(fixture.rules.take_events().empty());

    auto kickback = kickback_context(fixture);
    CHECK(fixture.rules.dispatch_sensor(kickback));
    CHECK(fixture.rules.gate_timer() == 120);
    static_cast<void>(fixture.rules.take_events());

    auto perturbed = expected_open;
    for (const auto offset : epic::game::ep1_gate0_test_offsets) {
        perturbed.at(offset) = 0x5a;
    }
    perturbed.at(0) = 0x6b;
    fixture.physics.write_ep1_collision_pixels(epic::game::ep1_gate0_test_offsets, 0x5a);
    constexpr std::array<std::uint32_t, 1> sentinel{0U};
    fixture.physics.write_ep1_collision_pixels(sentinel, 0x6b);
    auto expected_closed = perturbed;
    for (const auto offset : epic::game::ep1_gate0_test_offsets) {
        expected_closed.at(offset) = 0xeb;
    }

    for (unsigned frame = 0; frame < 119; ++frame) {
        fixture.rules.frame_timers(fixture.physics);
    }
    CHECK(fixture.rules.gate_timer() == 1 && fixture.rules.player_state(0).gate0_open == 1);
    CHECK(fixture.rules.player_state(0).sink_count_for_gate == 3);
    CHECK(fixture.physics.collision_buffer() == perturbed);
    CHECK(fixture.rules.take_events().empty());

    fixture.rules.frame_timers(fixture.physics);
    CHECK(fixture.rules.gate_timer() == 0 && fixture.rules.player_state(0).gate0_open == 0);
    CHECK(fixture.rules.player_state(0).sink_count_for_gate == 0);
    CHECK(fixture.rules.right_sink_count() == 3 && fixture.rules.bonus_ramps() == 3);
    CHECK(fixture.rules.left_lane_msg_toggle() == 1 && fixture.rules.score(0) == 150000);
    CHECK(fixture.physics.collision_buffer() == expected_closed);
    auto events = fixture.rules.take_events();
    CHECK(events.size() == 1 && events[0].kind == RuleEventKind::lamp &&
          events[0].handler == "EP1.frame_timers.gate0" && events[0].value == 61 &&
          events[0].auxiliary == 1);

    fixture.rules.frame_timers(fixture.physics);
    CHECK(fixture.rules.gate_timer() == 0 && fixture.physics.collision_buffer() == expected_closed);
    CHECK(fixture.rules.take_events().empty());
}

TEST_CASE("M3j gate timer runs once per frame not once per physics step") {
    Fixture fixture;
    open_gate_with_three_entries(fixture);
    auto kickback = kickback_context(fixture);
    CHECK(fixture.rules.dispatch_sensor(kickback));
    static_cast<void>(fixture.rules.take_events());
    constexpr std::array<std::uint32_t, 1> sentinel{0U};
    fixture.physics.write_ep1_collision_pixels(sentinel, 0x6b);
    for (unsigned frame = 0; frame < 118; ++frame) {
        fixture.rules.frame_timers(fixture.physics);
    }
    CHECK(fixture.rules.gate_timer() == 2);

    fixture.physics.run_frame();
    CHECK(fixture.rules.gate_timer() == 1 && fixture.rules.player_state(0).gate0_open == 1);
    for (const auto offset : epic::game::ep1_gate0_test_offsets) {
        CHECK(fixture.physics.collision_buffer().at(offset) == 1);
    }
    fixture.physics.run_frame();
    CHECK(fixture.rules.gate_timer() == 0 && fixture.rules.player_state(0).gate0_open == 0);
    CHECK(fixture.rules.player_state(0).sink_count_for_gate == 0);
    for (const auto offset : epic::game::ep1_gate0_test_offsets) {
        CHECK(fixture.physics.collision_buffer().at(offset) == 0xeb);
    }
    CHECK(fixture.physics.collision_buffer().at(0) == 0x6b);
}

TEST_CASE("M3j gate timer survives ball ends and resets on new game") {
    Fixture fixture;
    const auto initial_buffer = fixture.physics.collision_buffer();
    open_gate_with_three_entries(fixture);
    auto kickback = kickback_context(fixture);
    CHECK(fixture.rules.dispatch_sensor(kickback));
    CHECK(fixture.rules.gate_timer() == 120);

    fixture.rules.ball_lost(fixture.physics);
    CHECK(fixture.rules.gate_timer() == 120 && fixture.rules.player_state(0).gate0_open == 1);
    CHECK(fixture.rules.player_state(0).sink_count_for_gate == 3 && fixture.rules.bonus_ramps() == 3);
    fixture.physics.set_tilted(true);
    fixture.rules.ball_lost(fixture.physics);
    CHECK(fixture.rules.gate_timer() == 120 && fixture.rules.player_state(0).gate0_open == 1);
    CHECK(fixture.rules.player_state(0).sink_count_for_gate == 3 && fixture.rules.bonus_ramps() == 0);
    CHECK(fixture.rules.right_sink_count() == 3 && fixture.rules.left_lane_msg_toggle() == 1);

    fixture.rules.new_game(fixture.physics);
    CHECK(fixture.rules.gate_timer() == 0 && fixture.rules.player_state(0).gate0_open == 0);
    CHECK(fixture.rules.player_state(0).sink_count_for_gate == 0);
    CHECK(fixture.rules.right_sink_count() == 0 && fixture.rules.bonus_ramps() == 0);
    CHECK(fixture.rules.left_lane_msg_toggle() == 0 && fixture.physics.collision_buffer() == initial_buffer);
}

TEST_CASE("M3j F8 signed y boundary and layer tilt rules are preserved") {
    Fixture hole;
    auto hole_context = kickback_context(hole, 0, false, 320);
    CHECK(hole.rules.dispatch_sensor(hole_context));
    CHECK(hole.rules.center_hole_timer() == 79 && hole.rules.gate_timer() == 0);
    CHECK(hole.rules.player_state(0).gate0_open == 0);

    Fixture negative;
    auto negative_context = kickback_context(negative, 0, false, -1);
    CHECK(negative.rules.dispatch_sensor(negative_context));
    CHECK(negative.rules.center_hole_timer() == 79 && negative.rules.gate_timer() == 0);
    CHECK(negative.rules.player_state(0).gate0_open == 0);

    Fixture layer_one;
    auto layer_one_context = kickback_context(layer_one, 1, true, 321);
    CHECK(layer_one.rules.dispatch_sensor(layer_one_context));
    CHECK(layer_one_context.layer == 1 && layer_one.rules.gate_timer() == 120);
    CHECK(layer_one.rules.player_state(0).gate0_open == 1);

    Fixture layer_zero;
    auto refused = kickback_context(layer_zero, 0, true, 321);
    const auto before_context = refused;
    const auto before_player = layer_zero.rules.player_state(0);
    const auto before_buffer = layer_zero.physics.collision_buffer();
    CHECK(!layer_zero.rules.dispatch_sensor(refused));
    CHECK(refused == before_context && layer_zero.rules.player_state(0) == before_player);
    CHECK(layer_zero.physics.collision_buffer() == before_buffer && layer_zero.rules.gate_timer() == 0);
    CHECK(layer_zero.rules.take_events().empty());
}

TEST_CASE("M3j kickback opens a closed perturbed gate without collateral writes") {
    Fixture fixture;
    auto expected = fixture.physics.collision_buffer();
    for (const auto offset : epic::game::ep1_gate0_test_offsets) {
        expected.at(offset) = 0x5a;
    }
    expected.at(0) = 0x6b;
    fixture.physics.write_ep1_collision_pixels(epic::game::ep1_gate0_test_offsets, 0x5a);
    constexpr std::array<std::uint32_t, 1> sentinel{0U};
    fixture.physics.write_ep1_collision_pixels(sentinel, 0x6b);
    CHECK(fixture.rules.player_state(0).gate0_open == 0);
    CHECK(fixture.rules.player_state(0).sink_count_for_gate == 0);
    CHECK(fixture.physics.collision_buffer() == expected);

    auto kickback = kickback_context(fixture);
    CHECK(fixture.rules.dispatch_sensor(kickback));
    CHECK(fixture.rules.gate_timer() == 120 && fixture.rules.player_state(0).gate0_open == 1);
    CHECK(fixture.rules.player_state(0).sink_count_for_gate == 0);
    CHECK(fixture.rules.right_sink_count() == 0 && fixture.rules.bonus_ramps() == 0);
    CHECK(fixture.rules.left_lane_msg_toggle() == 0 && fixture.rules.score(0) == 0);
    for (const auto offset : epic::game::ep1_gate0_test_offsets) {
        expected.at(offset) = 1;
    }
    CHECK(fixture.physics.collision_buffer() == expected);
    CHECK(fixture.physics.collision_buffer().at(0) == 0x6b);
}

TEST_CASE("M3j left kickback F8 entry opens gate with exact ordered effects") {
    Fixture fixture;
    const auto initial_buffer = fixture.physics.collision_buffer();
    auto context = right_sink_context(fixture);
    complete_right_sink_entry(fixture, context);
    complete_right_sink_entry(fixture, context);
    complete_right_sink_entry(fixture, context);
    CHECK(fixture.rules.score(0) == 150000);
    CHECK(fixture.rules.player_state(0).sink_count_for_gate == 3);
    CHECK(fixture.rules.player_state(0).gate0_open == 1);
    auto expected_buffer = initial_buffer;
    for (const auto offset : epic::game::ep1_gate0_test_offsets) {
        expected_buffer.at(offset) = 1;
    }
    CHECK(fixture.physics.collision_buffer() == expected_buffer);
    static_cast<void>(fixture.rules.take_events());

    auto kickback = context_for(fixture, 0xf8, 29, 391);
    kickback.vx = 77;
    kickback.vy = 88;
    CHECK(fixture.rules.dispatch_sensor(kickback));
    CHECK(fixture.rules.player_state(0).gate0_open == 1);
    CHECK(fixture.rules.gate_timer() == 120);
    CHECK(fixture.rules.player_state(0).sink_count_for_gate == 3);
    CHECK(fixture.rules.right_sink_count() == 3 && fixture.rules.bonus_ramps() == 3);
    CHECK(fixture.rules.left_lane_msg_toggle() == 1 && fixture.rules.score(0) == 150000);
    CHECK(kickback.writeback == 1 && kickback.x == 29 && kickback.y == 391 &&
          kickback.vx == 0 && kickback.vy == -300 && kickback.lockout == 15 && kickback.layer == 0);
    const auto events = fixture.rules.take_events();
    CHECK(events.size() == 3);
    CHECK(events[0].kind == RuleEventKind::lamp && events[0].handler == "EP1.F8.left_kickback" &&
          events[0].value == 59 && events[0].auxiliary == 2);
    CHECK(events[1].kind == RuleEventKind::lamp && events[1].handler == "EP1.F8.left_kickback" &&
          events[1].value == 61 && events[1].auxiliary == 1);
    CHECK(events[2].kind == RuleEventKind::audio && events[2].handler == "EP1.F8.left_kickback" &&
          events[2].value == 3);
    CHECK(fixture.physics.collision_buffer() == expected_buffer);
}

TEST_CASE("M3h right-sink tilt and reset scopes") {
    Fixture tilted;
    auto context = right_sink_context(tilted);
    context.tilted = true;
    CHECK(tilted.rules.dispatch_sensor(context));
    CHECK(tilted.rules.right_sink_timer() == 79);
    CHECK(tilted.rules.player_state(0).req_basic_io == 4);
    CHECK(tilted.rules.bonus_ramps() == 1);
    static_cast<void>(tilted.rules.take_events());
    advance_right_sink(tilted, context, 74);
    CHECK(tilted.rules.score(0) == 0 && tilted.rules.score_refreshes() == 0);
    CHECK(tilted.rules.left_lane_msg_toggle() == 0);
    CHECK(tilted.rules.take_events().empty());
    advance_right_sink(tilted, context, 40);
    CHECK(tilted.rules.take_events().size() == 3);
    advance_right_sink(tilted, context, 0);
    CHECK(context.x == 247 && context.y == 232 && context.vx == -120 && context.vy == 90);

    Fixture refused;
    auto refused_context = right_sink_context(refused, 0xf7);
    refused_context.tilted = true;
    CHECK(!refused.rules.dispatch_sensor(refused_context));
    CHECK(refused.rules.score(0) == 0 && refused.rules.right_sink_timer() == 0);
    CHECK(refused.rules.player_state(0).req_basic_io == 0);

    Fixture fixture;
    auto ordinary = right_sink_context(fixture);
    complete_right_sink_entry(fixture, ordinary);
    CHECK(fixture.rules.right_sink_count() == 1 && fixture.rules.bonus_ramps() == 1);
    CHECK(fixture.rules.player_state(0).sink_count_for_gate == 1);
    CHECK(fixture.rules.left_lane_msg_toggle() == 1);
    fixture.rules.ball_lost(fixture.physics);
    CHECK(fixture.rules.right_sink_count() == 1 && fixture.rules.bonus_ramps() == 1);
    CHECK(fixture.rules.player_state(0).sink_count_for_gate == 1);
    CHECK(fixture.rules.left_lane_msg_toggle() == 1);
    CHECK(fixture.rules.player_state(0).req_basic_io == 4);
    CHECK(fixture.rules.player_state(0).req_ai == 4);
    CHECK(fixture.rules.player_state(0).req_ai2 == 4);
    CHECK(fixture.rules.player_state(0).req_database == 2);
    fixture.physics.set_tilted(true);
    fixture.rules.ball_lost(fixture.physics);
    CHECK(fixture.rules.bonus_ramps() == 0 && fixture.rules.bonus_power_ups() == 0);
    CHECK(fixture.rules.right_sink_count() == 1);
    CHECK(fixture.rules.player_state(0).sink_count_for_gate == 1);
    CHECK(fixture.rules.left_lane_msg_toggle() == 1);
    CHECK(fixture.rules.player_state(0).req_basic_io == 4);
    CHECK(fixture.rules.player_state(0).req_ai == 4);
    CHECK(fixture.rules.player_state(0).req_ai2 == 4);
    CHECK(fixture.rules.player_state(0).req_database == 2);
    fixture.rules.new_game(fixture.physics);
    CHECK(fixture.rules.right_sink_timer() == 0 && fixture.rules.right_sink_count() == 0);
    CHECK(fixture.rules.bonus_ramps() == 0 && fixture.rules.left_lane_msg_toggle() == 0);
    CHECK(fixture.rules.player_state(0).req_basic_io == 0);
    CHECK(fixture.rules.player_state(0).req_ai == 0);
    CHECK(fixture.rules.player_state(0).req_ai2 == 0);
    CHECK(fixture.rules.player_state(0).req_database == 0);
    CHECK(fixture.rules.player_state(0).sink_count_for_gate == 0);
    CHECK(fixture.rules.player_state(0).kicker_lit == 0);
    CHECK(fixture.rules.player_state(0).gate0_open == 0);
}

TEST_CASE("EP1 kicker awards exact bumper and slingshot values per player") {
    Fixture fixture;
    fixture.set_only_ball(BallState{100, 100});
    fixture.rules.kicker(fixture.physics, 0, 0xcf);
    CHECK(fixture.rules.score(0) == 10000);
    CHECK(fixture.rules.score_refreshes() == 0); // Kicker marks the score dirty.
    fixture.rules.before_gravity(fixture.physics);
    CHECK(fixture.rules.score_refreshes() == 1);
    CHECK(fixture.rules.player_state(0).iq == 0);

    fixture.set_only_ball(BallState{100, 200});
    fixture.rules.kicker(fixture.physics, 0, 0xcf);
    CHECK(fixture.rules.score(0) == 15000);
    fixture.rules.before_gravity(fixture.physics);
    CHECK(fixture.rules.score_refreshes() == 2);

    fixture.set_only_ball(BallState{203, 199});
    fixture.rules.kicker(fixture.physics, 0, 0xcf);
    CHECK(fixture.rules.score(0) == 25000); // x changes lamp selection, not points.
    CHECK(fixture.rules.score(1) == 0 && fixture.rules.score(2) == 0 && fixture.rules.score(3) == 0);
    fixture.physics.set_tilted(true);
    fixture.rules.kicker(fixture.physics, 0, 0xcf);
    CHECK(fixture.rules.score(0) == 25000);
}

TEST_CASE("EP1 FA top lanes exact awards completion and anti-double-count") {
    Fixture fixture;
    auto context = context_for(fixture, 0xfa, 169, 31);
    CHECK(fixture.rules.dispatch_sensor(context));
    CHECK(fixture.rules.score(0) == 2050000); // 2,000,000 skill + 50,000 lane.
    CHECK(fixture.rules.score_refreshes() == 2);
    CHECK(fixture.rules.player_state(0).skill_value == 2000000);
    CHECK(fixture.rules.player_state(0).top_lanes[0] == 1);
    CHECK(context.lockout == 15);

    CHECK(fixture.rules.dispatch_sensor(context));
    CHECK(fixture.rules.score(0) == 2050000); // Already-made lane cannot score twice.
    CHECK(fixture.rules.score_refreshes() == 2);

    context.x = 189;
    CHECK(fixture.rules.dispatch_sensor(context));
    CHECK(fixture.rules.score(0) == 2100000);
    context.x = 220;
    CHECK(fixture.rules.dispatch_sensor(context));
    CHECK(fixture.rules.score(0) == 2150000);
    context.x = 250;
    CHECK(fixture.rules.dispatch_sensor(context));
    CHECK(fixture.rules.score(0) == 4200000); // Last lane: 2,000,000 set + 50,000.
    CHECK(fixture.rules.player_state(0).bonus_multiplier == 2);
    CHECK((fixture.rules.player_state(0).top_lanes == std::array<std::uint8_t, 4>{2, 2, 2, 2}));
    CHECK(fixture.rules.score_refreshes() == 6);

    Fixture scanned(sensor_box(0xfa, 169, 31, 1, 1));
    scanned.set_only_ball(BallState{169, 31, 0, 500});
    scanned.physics.frame_logic();
    CHECK(scanned.rules.score(0) == 2050000);
    CHECK(scanned.physics.sensor_lockout() == 15);
    for (unsigned frame = 0; frame < 18; ++frame) {
        scanned.physics.frame_logic();
        CHECK(scanned.rules.score(0) == 2050000);
    }
}

TEST_CASE("EP1 F6 centre hole awards 500000 and level-ten 10000000 once") {
    Fixture fixture;
    auto context = context_for(fixture, 0xf6, 183, 146);
    for (unsigned call = 0; call < 4; ++call) {
        CHECK(fixture.rules.dispatch_sensor(context));
    }
    CHECK(fixture.rules.score(0) == 0);
    CHECK(fixture.rules.dispatch_sensor(context)); // 46 -> 45 award, then 45 -> 44.
    CHECK(fixture.rules.score(0) == 500000);
    CHECK(fixture.rules.center_hole_timer() == 44);
    CHECK(fixture.rules.score_refreshes() == 1);
    CHECK(fixture.rules.dispatch_sensor(context));
    CHECK(fixture.rules.score(0) == 500000);

    // Finish the first entry, then reach power level 10 and its reset award.
    while (fixture.rules.center_hole_timer() != 0) {
        CHECK(fixture.rules.dispatch_sensor(context));
    }
    for (unsigned entry = 2; entry <= 10; ++entry) {
        run_center_entry(fixture, context);
        CHECK(fixture.rules.game_state().power_level == entry);
        CHECK(fixture.rules.score(0) == entry * 500000U);
    }
    run_center_entry(fixture, context);
    CHECK(fixture.rules.game_state().power_level == 0);
    CHECK(fixture.rules.score(0) == 15000000U);
    CHECK(fixture.rules.score_refreshes() == 11);
    CHECK(context.x == 178 && context.y == 150 && context.vx == -65 && context.vy == 170);
    CHECK(context.lockout == 15);

    Fixture tilted;
    auto tilted_context = context_for(tilted, 0xf6, 183, 146);
    tilted_context.tilted = true;
    for (unsigned call = 0; call < 5; ++call) {
        CHECK(tilted.rules.dispatch_sensor(tilted_context));
    }
    CHECK(tilted.rules.score(0) == 0);
    CHECK(tilted.rules.center_hole_timer() == 44);
}

TEST_CASE("EP1 M3e F6 entry records database objective and tilt-scoped bonus counter") {
    Fixture fixture;
    auto context = context_for(fixture, 0xf6, 183, 146);
    CHECK(fixture.rules.dispatch_sensor(context));
    CHECK(fixture.rules.center_hole_timer() == 49);
    CHECK(fixture.rules.player_state(0).req_database == 4);
    CHECK(fixture.rules.bonus_power_ups() == 1);
    CHECK(fixture.rules.score(0) == 0 && fixture.rules.score_refreshes() == 0);
    const auto entry_events = fixture.rules.take_events();
    CHECK(entry_events.size() == 2);
    CHECK(entry_events[0].kind == RuleEventKind::audio && entry_events[0].value == 11);
    CHECK(entry_events[1].kind == RuleEventKind::lamp && entry_events[1].value == 53 &&
          entry_events[1].auxiliary == 2);

    CHECK(fixture.rules.dispatch_sensor(context));
    CHECK(fixture.rules.center_hole_timer() == 48);
    CHECK(fixture.rules.player_state(0).req_database == 4);
    CHECK(fixture.rules.bonus_power_ups() == 1);
    CHECK(fixture.rules.take_events().empty());

    run_center_entry(fixture, context);
    CHECK(fixture.rules.score(0) == 500000);
    CHECK(fixture.rules.game_state().power_level == 1);
    CHECK(fixture.rules.player_state(0).req_database == 4);
    CHECK(fixture.rules.bonus_power_ups() == 1);
    run_center_entry(fixture, context);
    CHECK(fixture.rules.score(0) == 1000000);
    CHECK(fixture.rules.game_state().power_level == 2);
    CHECK(fixture.rules.bonus_power_ups() == 2);

    fixture.rules.ball_lost(fixture.physics);
    CHECK(fixture.rules.score(0) == 1000000);
    CHECK(fixture.rules.game_state().power_level == 0);
    CHECK(fixture.rules.player_state(0).req_database == 4);
    CHECK(fixture.rules.bonus_power_ups() == 2);
    run_center_entry(fixture, context);
    CHECK(fixture.rules.bonus_power_ups() == 3);

    fixture.physics.set_tilted(true);
    fixture.rules.ball_lost(fixture.physics);
    CHECK(fixture.rules.player_state(0).req_database == 4);
    CHECK(fixture.rules.bonus_power_ups() == 0);
    fixture.rules.new_game(fixture.physics);
    CHECK(fixture.rules.player_state(0).req_database == 0);
    CHECK(fixture.rules.bonus_power_ups() == 0);
    CHECK(fixture.rules.score(0) == 0);

    Fixture tilted;
    auto tilted_context = context_for(tilted, 0xf6, 183, 146);
    tilted_context.tilted = true;
    CHECK(tilted.rules.dispatch_sensor(tilted_context));
    CHECK(tilted.rules.center_hole_timer() == 49);
    CHECK(tilted.rules.player_state(0).req_database == 4);
    CHECK(tilted.rules.bonus_power_ups() == 1);
    CHECK(tilted.rules.score(0) == 0);
    tilted.physics.set_tilted(true);
    tilted.rules.ball_lost(tilted.physics);
    CHECK(tilted.rules.player_state(0).req_database == 4);
    CHECK(tilted.rules.bonus_power_ups() == 0);
}

TEST_CASE("S3a right-hole entry level-zero action and eject") {
    Fixture fixture;
    epic::game::Ep1RulesTestAccess::set_phys_complete(fixture.rules, 0, 1);
    epic::game::Ep1RulesTestAccess::set_phys_armed(fixture.rules, 0, 1);
    epic::game::Ep1RulesTestAccess::set_test_step(fixture.rules, 0, 12);
    epic::game::Ep1RulesTestAccess::set_diverter_state(fixture.rules, 0);
    epic::game::Ep1RulesTestAccess::set_diverter_outside_available(fixture.rules, false);
    epic::game::Ep1RulesTestAccess::set_center_hole_timer(fixture.rules, 56);
    auto context = context_for(fixture, 0xf8, 145, 999, 1);
    context.tilted = true;
    context.vx = 77;
    context.vy = 88;
    perturb_diverter(fixture);
    const auto baseline = fixture.physics.collision_buffer();

    CHECK(fixture.rules.dispatch_sensor(context));
    CHECK(fixture.rules.right_hole_timer() == 49 && fixture.rules.right_hole_count() == 1 &&
          fixture.rules.bonus_phys_holes() == 1);
    CHECK((fixture.rules.player_state(0).req_database & 1U) != 0);
    CHECK(fixture.rules.player_state(0).phys_level == 0 &&
          fixture.rules.player_state(0).phys_complete == 1 &&
          fixture.rules.player_state(0).phys_armed == 1 &&
          fixture.rules.player_state(0).test_step == 12);
    CHECK(fixture.rules.center_hole_timer() == 56 && context.layer == 1 &&
          context.x == 145 && context.y == 999 && context.writeback == 1 &&
          context.vx == 0 && context.vy == 0 && context.lockout == 1);
    CHECK(fixture.physics.collision_buffer() == baseline);
    CHECK(fixture.physics.ep1_diverter_outside_value() == 0xa5);
    CHECK(fixture.rules.player_state(0).diverter_state == 0);
    auto events = fixture.rules.take_events();
    CHECK(events.size() == 2);
    if (events.size() == 2) {
        CHECK(events[0].kind == RuleEventKind::audio && events[0].value == 11);
        CHECK(events[1].kind == RuleEventKind::lamp && events[1].value == 55 &&
              events[1].auxiliary == 2);
    }

    CHECK(fixture.rules.dispatch_sensor(context));
    CHECK(fixture.rules.right_hole_timer() == 48 && fixture.rules.right_hole_count() == 1 &&
          fixture.rules.bonus_phys_holes() == 1 && fixture.rules.take_events().empty());
    CHECK(fixture.rules.dispatch_sensor(context) && fixture.rules.right_hole_timer() == 47);
    CHECK(fixture.rules.dispatch_sensor(context) && fixture.rules.right_hole_timer() == 46);
    static_cast<void>(fixture.rules.take_events());
    CHECK(fixture.rules.dispatch_sensor(context));
    CHECK(fixture.rules.right_hole_timer() == 44);
    CHECK(fixture.rules.player_state(0).phys_level == 1 &&
          fixture.rules.player_state(0).phys_armed == 1 &&
          fixture.rules.player_state(0).phys_complete == 1 &&
          fixture.rules.player_state(0).test_step == 0);
    CHECK(fixture.rules.score(0) == 0 && fixture.rules.score_refreshes() == 0 &&
          fixture.rules.center_hole_timer() == 56);
    events = fixture.rules.take_events();
    CHECK(events.size() == 8);
    if (events.size() == 8) {
        CHECK(events[0].kind == RuleEventKind::lamp && events[0].value == 10 &&
              events[0].auxiliary == 3);
        for (std::size_t index = 0; index < 5; ++index) {
            CHECK(events[index + 1].kind == RuleEventKind::lamp &&
                  events[index + 1].value == 13U + index && events[index + 1].auxiliary == 1);
        }
        CHECK(events[6].kind == RuleEventKind::message && events[6].value == 1484 &&
              events[6].auxiliary == 9);
        CHECK(events[7].kind == RuleEventKind::audio && events[7].value == 10);
    }

    epic::game::Ep1RulesTestAccess::set_right_hole_timer(fixture.rules, 1);
    context.writeback = 0;
    context.vx = 77;
    context.vy = 88;
    context.lockout = 0;
    CHECK(fixture.rules.dispatch_sensor(context));
    CHECK(fixture.rules.right_hole_timer() == 0 && context.writeback == 1 &&
          context.x == 239 && context.y == 236 && context.vx == -190 &&
          context.vy == 90 && context.lockout == 15 && context.layer == 1);
    CHECK(fixture.rules.right_hole_count() == 1 && fixture.rules.bonus_phys_holes() == 1);
    events = fixture.rules.take_events();
    CHECK(events.size() == 2 && events[0].kind == RuleEventKind::audio &&
          events[0].value == 11 && events[1].kind == RuleEventKind::lamp &&
          events[1].value == 55 && events[1].auxiliary == 1);
}

TEST_CASE("S3a right-hole ordinary awards and atomic route refusals") {
    struct AwardCase {
        std::uint16_t level;
        std::uint32_t message_ds;
        std::uint32_t lamp;
    };
    for (const auto& test : {AwardCase{2, 1765, 42}, AwardCase{4, 1804, 44},
                             AwardCase{6, 1843, 46}}) {
        Fixture fixture;
        epic::game::Ep1RulesTestAccess::set_phys_level(fixture.rules, 0, test.level);
        epic::game::Ep1RulesTestAccess::set_test_step(fixture.rules, 0, 12);
        epic::game::Ep1RulesTestAccess::set_right_hole_timer(fixture.rules, 46);
        auto context = context_for(fixture, 0xf8, 246, 229, 1);
        context.tilted = true;
        perturb_diverter(fixture);
        const auto baseline = fixture.physics.collision_buffer();
        CHECK(fixture.rules.dispatch_sensor(context));
        CHECK(fixture.rules.right_hole_timer() == 44 &&
              fixture.rules.player_state(0).phys_level == test.level &&
              fixture.rules.player_state(0).phys_armed == 1 &&
              fixture.rules.player_state(0).test_step == 12);
        CHECK(fixture.rules.score(0) == 5000000 && fixture.rules.score_refreshes() == 1);
        CHECK(context.layer == 1 && context.writeback == 1 && context.vx == 0 &&
              context.vy == 0 && context.lockout == 1);
        CHECK(fixture.physics.collision_buffer() == baseline);
        CHECK(fixture.physics.ep1_diverter_outside_value() == 0xa5);
        const auto events = fixture.rules.take_events();
        CHECK(events.size() == 4);
        if (events.size() == 4) {
            CHECK(events[0].kind == RuleEventKind::audio_sweep && events[0].value == 7 &&
                  events[0].auxiliary == 0 && events[0].extra == 9000);
            CHECK(events[1].kind == RuleEventKind::lamp && events[1].value == test.lamp &&
                  events[1].auxiliary == 2);
            CHECK(events[2].kind == RuleEventKind::message &&
                  events[2].value == test.message_ds && events[2].auxiliary == 257);
            CHECK(events[3].kind == RuleEventKind::score_refresh &&
                  events[3].value == 5000000 && events[3].auxiliary == 1);
        }
    }

    for (const std::uint16_t level : {std::uint16_t{1}, std::uint16_t{8}}) {
        for (const std::uint8_t timer : {std::uint8_t{0}, std::uint8_t{46}}) {
            Fixture fixture;
            epic::game::Ep1RulesTestAccess::set_phys_level(fixture.rules, 0, level);
            epic::game::Ep1RulesTestAccess::set_right_hole_timer(fixture.rules, timer);
            epic::game::Ep1RulesTestAccess::set_right_hole_count(fixture.rules, 7);
            epic::game::Ep1RulesTestAccess::set_bonus_phys_holes(fixture.rules, 8);
            epic::game::Ep1RulesTestAccess::set_mode_state(fixture.rules, 6, 30, 40);
            auto context = context_for(fixture, 0xf8, 145, 229, 1);
            context.tilted = true;
            perturb_diverter(fixture);
            const auto before_context = context;
            const auto before_player = fixture.rules.player_state(0);
            const auto before_buffer = fixture.physics.collision_buffer();
            const auto before_balls = fixture.physics.balls();
            CHECK(!fixture.rules.dispatch_sensor(context));
            CHECK(context == before_context && fixture.rules.player_state(0) == before_player);
            CHECK(fixture.physics.collision_buffer() == before_buffer &&
                  fixture.physics.balls() == before_balls);
            CHECK(fixture.physics.ep1_diverter_outside_value() == 0xa5);
            CHECK(fixture.rules.right_hole_timer() == timer &&
                  fixture.rules.right_hole_count() == 7 && fixture.rules.bonus_phys_holes() == 8);
            CHECK(fixture.rules.score(0) == 0 && fixture.rules.score_refreshes() == 0 &&
                  fixture.rules.game_state().mode == 6 &&
                  fixture.rules.game_state().mode_seconds == 30 &&
                  fixture.rules.game_state().mode_frame == 40);
            const auto events = fixture.rules.take_events();
            CHECK(events.size() == 1 && events[0].kind == RuleEventKind::unsupported &&
                  events[0].handler == "EP1.F8.right_hole.state" && events[0].value == level);
        }
    }
}

TEST_CASE("S3a right-hole complete and armed hints avoid multiball") {
    for (const std::uint16_t level : {std::uint16_t{3}, std::uint16_t{5}, std::uint16_t{7}}) {
        Fixture complete;
        epic::game::Ep1RulesTestAccess::set_phys_level(complete.rules, 0, level);
        epic::game::Ep1RulesTestAccess::set_phys_complete(complete.rules, 0, 1);
        epic::game::Ep1RulesTestAccess::set_test_step(complete.rules, 0, 12);
        epic::game::Ep1RulesTestAccess::set_right_hole_timer(complete.rules, 46);
        auto complete_context = context_for(complete, 0xf8, 145, 229, 1);
        complete_context.tilted = true;
        const auto before_balls = complete.physics.balls();
        CHECK(complete.rules.dispatch_sensor(complete_context));
        CHECK(complete.rules.right_hole_timer() == 44 &&
              complete.rules.player_state(0).phys_complete == 1 &&
              complete.rules.player_state(0).phys_level == level &&
              complete.rules.player_state(0).test_step == 12 &&
              complete.rules.score(0) == 0 && complete.physics.balls() == before_balls);
        const auto complete_events = complete.rules.take_events();
        CHECK(complete_events.size() == 2 &&
              complete_events[0].kind == RuleEventKind::audio_sweep &&
              complete_events[0].value == 7 && complete_events[0].extra == 9000 &&
              complete_events[1].kind == RuleEventKind::message &&
              complete_events[1].value == 2055 && complete_events[1].auxiliary == 3);

        Fixture armed;
        epic::game::Ep1RulesTestAccess::set_phys_level(armed.rules, 0, level);
        epic::game::Ep1RulesTestAccess::set_phys_armed(armed.rules, 0, 2);
        epic::game::Ep1RulesTestAccess::set_test_step(armed.rules, 0, 12);
        epic::game::Ep1RulesTestAccess::set_right_hole_timer(armed.rules, 46);
        auto armed_context = context_for(armed, 0xf8, 145, 229, 1);
        armed_context.tilted = true;
        CHECK(armed.rules.dispatch_sensor(armed_context));
        CHECK(armed.rules.right_hole_timer() == 44 &&
              armed.rules.player_state(0).phys_armed == 2 &&
              armed.rules.player_state(0).phys_level == level &&
              armed.rules.player_state(0).test_step == 12 && armed.rules.score(0) == 0);
        const auto armed_events = armed.rules.take_events();
        CHECK(armed_events.size() == 2 &&
              armed_events[0].kind == RuleEventKind::audio_sweep &&
              armed_events[0].value == 7 && armed_events[0].extra == 9000 &&
              armed_events[1].kind == RuleEventKind::message &&
              armed_events[1].value == 1458 && armed_events[1].auxiliary == 8);
    }
}

TEST_CASE("S3a right-hole fixed branches preserve graph priority for abnormal states") {
    // Only complete==1 blocks the award: 2 still starts the multiball.
    Fixture started;
    epic::game::Ep1RulesTestAccess::set_phys_level(started.rules, 0, 3);
    epic::game::Ep1RulesTestAccess::set_phys_complete(started.rules, 0, 2);
    epic::game::Ep1RulesTestAccess::set_right_hole_timer(started.rules, 46);
    auto started_context = context_for(started, 0xf8, 145, 229, 1);
    started_context.tilted = true;
    CHECK(started.rules.dispatch_sensor(started_context));
    CHECK(started.rules.mode() == 1 && started.rules.player_state(0).phys_complete == 2);

    const auto drive_to_action = [](Fixture& fixture, SensorContext& context) {
        if (fixture.rules.right_hole_timer() == 0U) {
            CHECK(fixture.rules.dispatch_sensor(context));
            CHECK(fixture.rules.right_hole_timer() == 49);
            static_cast<void>(fixture.rules.take_events());
        }
        while (fixture.rules.right_hole_timer() > 46U) {
            CHECK(fixture.rules.dispatch_sensor(context));
            static_cast<void>(fixture.rules.take_events());
        }
        CHECK(fixture.rules.dispatch_sensor(context));
        CHECK(fixture.rules.right_hole_timer() == 44);
    };
    struct HintCase {
        std::uint16_t level;
        std::uint8_t complete;
        std::uint8_t armed;
        std::uint32_t message_ds;
        std::uint32_t effect;
    };
    for (const auto& test : {HintCase{std::uint16_t{3}, std::uint8_t{2}, std::uint8_t{2}, 1458, 8},
                             HintCase{std::uint16_t{8}, std::uint8_t{1}, std::uint8_t{0}, 2055, 3},
                             HintCase{std::uint16_t{8}, std::uint8_t{0}, std::uint8_t{2}, 1458, 8}}) {
        for (const std::uint8_t timer : {std::uint8_t{0}, std::uint8_t{46}}) {
            Fixture fixture;
            epic::game::Ep1RulesTestAccess::set_phys_level(fixture.rules, 0, test.level);
            epic::game::Ep1RulesTestAccess::set_phys_complete(fixture.rules, 0, test.complete);
            epic::game::Ep1RulesTestAccess::set_phys_armed(fixture.rules, 0, test.armed);
            epic::game::Ep1RulesTestAccess::set_right_hole_timer(fixture.rules, timer);
            auto context = context_for(fixture, 0xf8, 145, 229, 1);
            context.tilted = true;
            drive_to_action(fixture, context);
            CHECK(fixture.rules.player_state(0).phys_level == test.level &&
                  fixture.rules.player_state(0).phys_complete == test.complete &&
                  fixture.rules.player_state(0).phys_armed == test.armed &&
                  fixture.rules.score(0) == 0);
            const auto events = fixture.rules.take_events();
            CHECK(events.size() == 2 && events[0].kind == RuleEventKind::audio_sweep &&
                  events[0].value == 7 && events[0].extra == 9000 &&
                  events[1].kind == RuleEventKind::message &&
                  events[1].value == test.message_ds && events[1].auxiliary == test.effect);
        }
    }

    for (const std::uint8_t timer : {std::uint8_t{0}, std::uint8_t{46}}) {
        Fixture fixture;
        epic::game::Ep1RulesTestAccess::set_phys_complete(fixture.rules, 0, 2);
        epic::game::Ep1RulesTestAccess::set_phys_armed(fixture.rules, 0, 2);
        epic::game::Ep1RulesTestAccess::set_test_step(fixture.rules, 0, 12);
        epic::game::Ep1RulesTestAccess::set_right_hole_timer(fixture.rules, timer);
        auto context = context_for(fixture, 0xf8, 145, 229, 1);
        context.tilted = true;
        drive_to_action(fixture, context);
        CHECK(fixture.rules.player_state(0).phys_level == 1 &&
              fixture.rules.player_state(0).phys_complete == 2 &&
              fixture.rules.player_state(0).phys_armed == 1 &&
              fixture.rules.player_state(0).test_step == 0);
        const auto events = fixture.rules.take_events();
        CHECK(events.size() == 8 && events[6].kind == RuleEventKind::message &&
              events[6].value == 1484 && events[6].auxiliary == 9);
    }
}

TEST_CASE("S3a right-hole preflight timer boundaries") {
    Fixture refused;
    epic::game::Ep1RulesTestAccess::set_phys_level(refused.rules, 0, 8);
    epic::game::Ep1RulesTestAccess::set_right_hole_timer(refused.rules, 47);
    auto denied = context_for(refused, 0xf8, 145, 229, 1);
    denied.tilted = true;
    CHECK(!refused.rules.dispatch_sensor(denied) && refused.rules.right_hole_timer() == 47);
    const auto refusal_events = refused.rules.take_events();
    CHECK(refusal_events.size() == 1 &&
          refusal_events[0].handler == "EP1.F8.right_hole.state");

    Fixture held;
    epic::game::Ep1RulesTestAccess::set_phys_level(held.rules, 0, 3);
    epic::game::Ep1RulesTestAccess::set_right_hole_timer(held.rules, 45);
    auto context = context_for(held, 0xf8, 145, 229, 1);
    context.tilted = true;
    const auto before_balls = held.physics.balls();
    CHECK(held.rules.dispatch_sensor(context));
    CHECK(held.rules.right_hole_timer() == 44 && held.rules.score(0) == 0 &&
          held.rules.right_hole_count() == 0 && context.writeback == 1 &&
          context.vx == 0 && context.vy == 0 && context.lockout == 1 &&
          held.physics.balls() == before_balls && held.rules.take_events().empty());

    Fixture eject;
    epic::game::Ep1RulesTestAccess::set_phys_level(eject.rules, 0, 3);
    epic::game::Ep1RulesTestAccess::set_right_hole_timer(eject.rules, 1);
    auto eject_context = context_for(eject, 0xf8, 145, 229, 1);
    eject_context.tilted = true;
    CHECK(eject.rules.dispatch_sensor(eject_context));
    CHECK(eject.rules.right_hole_timer() == 0 && eject_context.x == 239 &&
          eject_context.y == 236 && eject_context.vx == -190 && eject_context.vy == 90 &&
          eject_context.lockout == 15 && eject.rules.score(0) == 0);
    const auto eject_events = eject.rules.take_events();
    CHECK(eject_events.size() == 2 && eject_events[0].kind == RuleEventKind::audio &&
          eject_events[0].value == 11 && eject_events[1].value == 55 &&
          eject_events[1].auxiliary == 1);
}

TEST_CASE("S3a right-hole counter wrap and simplified_port_reset_policy") {
    Fixture fixture;
    epic::game::Ep1RulesTestAccess::set_right_hole_count(fixture.rules, 255);
    epic::game::Ep1RulesTestAccess::set_bonus_phys_holes(fixture.rules, 0xffffU);
    auto context = context_for(fixture, 0xf8, 145, 229);
    CHECK(fixture.rules.dispatch_sensor(context));
    CHECK(fixture.rules.right_hole_count() == 0 && fixture.rules.bonus_phys_holes() == 0 &&
          fixture.rules.right_hole_timer() == 49);
    static_cast<void>(fixture.rules.take_events());

    epic::game::Ep1RulesTestAccess::set_right_hole_count(fixture.rules, 7);
    epic::game::Ep1RulesTestAccess::set_bonus_phys_holes(fixture.rules, 7);
    epic::game::Ep1RulesTestAccess::set_phys_level(fixture.rules, 0, 2);
    epic::game::Ep1RulesTestAccess::set_phys_armed(fixture.rules, 0, 1);
    epic::game::Ep1RulesTestAccess::set_test_step(fixture.rules, 0, 12);
    // Simplified-port policy only: ordinary timer/count/bonus preservation is
    // not proof of original serve or bonus consumption, which remain unimplemented.
    fixture.rules.ball_lost(fixture.physics);
    CHECK(fixture.rules.right_hole_timer() == 49 && fixture.rules.right_hole_count() == 7 &&
          fixture.rules.bonus_phys_holes() == 7 &&
          fixture.rules.player_state(0).phys_level == 2 &&
          fixture.rules.player_state(0).phys_armed == 1 &&
          fixture.rules.player_state(0).test_step == 12);

    // Proven L33b0 tilted path: clear the bonus counter, not player physics state.
    fixture.physics.set_tilted(true);
    fixture.rules.ball_lost(fixture.physics);
    CHECK(fixture.rules.bonus_phys_holes() == 0 &&
          fixture.rules.player_state(0).phys_level == 2 &&
          fixture.rules.player_state(0).test_step == 12);

    static_cast<void>(fixture.rules.take_events());
    epic::game::Ep1RulesTestAccess::set_test_hole_timer(fixture.rules, 66);
    auto f5 = context_for(fixture, 0xf5, 10, 16);
    const auto before_f5_player = fixture.rules.player_state(0);
    CHECK(!fixture.rules.dispatch_sensor(f5) && fixture.rules.player_state(0) == before_f5_player &&
          fixture.rules.score(0) == 0 && fixture.rules.test_hole_timer() == 66);
    const auto f5_events = fixture.rules.take_events();
    CHECK(f5_events.size() == 1 && f5_events[0].kind == RuleEventKind::unsupported &&
          f5_events[0].handler == "EP1.test_hole.dmd_strict");

    Fixture high_bit;
    epic::game::Ep1RulesTestAccess::set_bonus_phys_holes(high_bit.rules, 0x8000U);
    auto high_bit_context = context_for(high_bit, 0xf8, 145, 229);
    CHECK(high_bit.rules.dispatch_sensor(high_bit_context) &&
          high_bit.rules.bonus_phys_holes() == 0x8001U);

    fixture.rules.new_game(fixture.physics);
    CHECK(fixture.rules.right_hole_timer() == 0 && fixture.rules.right_hole_count() == 0 &&
          fixture.rules.bonus_phys_holes() == 0 &&
          fixture.rules.player_state(0).phys_level == 0 &&
          fixture.rules.player_state(0).phys_armed == 0 &&
          fixture.rules.player_state(0).test_step == 0 &&
          fixture.rules.player_state(0).phys_complete == 0 &&
          fixture.rules.player_state(0).android_level == 0);
}

TEST_CASE("S3a normal pixel scan drives ordinary right hole without extra balls") {
    Fixture fixture(sensor_box(0xf8, 246, 229, 1, 1));
    epic::game::Ep1RulesTestAccess::set_phys_level(fixture.rules, 0, 2);
    epic::game::Ep1RulesTestAccess::set_right_hole_timer(fixture.rules, 46);
    auto ball = BallState{246, 229};
    ball.layer = 1;
    fixture.set_only_ball(ball);
    fixture.physics.set_tilted(true);
    const auto before_balls = fixture.physics.balls();
    fixture.physics.frame_logic();
    CHECK(fixture.rules.right_hole_timer() == 44 && fixture.rules.score(0) == 5000000 &&
          fixture.rules.score_refreshes() == 1 &&
          fixture.rules.player_state(0).phys_armed == 1);
    CHECK(fixture.physics.sensor_candidates_total() == 1 &&
          fixture.physics.sensor_dispatched_total() == 1 &&
          fixture.physics.sensor_handled_total() == 1 && fixture.physics.sensor_lockout() == 1);
    CHECK(fixture.physics.balls()[0].layer == 1 && fixture.physics.balls()[0].vx == 0 &&
          fixture.physics.balls()[0].vy == 0);
    for (std::size_t index = 1; index < fixture.physics.balls().size(); ++index) {
        CHECK(fixture.physics.balls()[index].active == before_balls[index].active);
    }
}

TEST_CASE("S3b armed drop bank progression and exact event order") {
    Fixture fixture;
    epic::game::Ep1RulesTestAccess::set_drop_targets(fixture.rules, 0, {1, 1, 0});
    epic::game::Ep1RulesTestAccess::set_phys_level(fixture.rules, 0, 1);
    epic::game::Ep1RulesTestAccess::set_phys_armed(fixture.rules, 0, 1);
    epic::game::Ep1RulesTestAccess::set_test_step(fixture.rules, 0, 12);
    perturb_diverter(fixture);
    const auto baseline = fixture.physics.collision_buffer();
    const auto before_balls = fixture.physics.balls();
    auto context = hit_drop_target(fixture, 0xf4);
    CHECK((fixture.rules.player_state(0).drop_targets == std::array<std::uint8_t, 3>{0, 0, 0}));
    CHECK(fixture.rules.player_state(0).target_bank_count == 1 &&
          fixture.rules.player_state(0).phys_level == 2 &&
          fixture.rules.player_state(0).phys_armed == 0 &&
          fixture.rules.player_state(0).test_step == 0);
    CHECK((fixture.rules.player_state(0).req_ai & 8U) != 0 &&
          (fixture.rules.player_state(0).req_activate & 1U) != 0);
    CHECK(fixture.rules.score(0) == 1000000 && fixture.rules.score_refreshes() == 1 &&
          context.lockout == 15);
    CHECK(fixture.physics.collision_buffer() == baseline &&
          fixture.physics.balls() == before_balls &&
          fixture.physics.ep1_diverter_outside_value() == 0xa5);

    const auto events = fixture.rules.take_events();
    CHECK(events.size() == 18);
    if (events.size() == 18) {
        CHECK(events[0].kind == RuleEventKind::lamp && events[0].value == 31 &&
              events[0].auxiliary == 2);
        CHECK(events[1].kind == RuleEventKind::lamp && events[1].value == 28 &&
              events[1].auxiliary == 2);
        CHECK(events[2].value == 29 && events[2].auxiliary == 1);
        CHECK(events[3].value == 26 && events[3].auxiliary == 3);
        CHECK(events[4].value == 30 && events[4].auxiliary == 1);
        CHECK(events[5].value == 27 && events[5].auxiliary == 3);
        CHECK(events[6].value == 31 && events[6].auxiliary == 1);
        CHECK(events[7].value == 28 && events[7].auxiliary == 3);
        CHECK(events[8].kind == RuleEventKind::audio_sweep && events[8].value == 9 &&
              events[8].auxiliary == 0 && events[8].extra == 4000);
        for (std::size_t index = 0; index < 5; ++index) {
            CHECK(events[9U + index].kind == RuleEventKind::lamp &&
                  events[9U + index].value == 13U + index &&
                  events[9U + index].auxiliary == 1);
        }
        CHECK(events[14].kind == RuleEventKind::lamp && events[14].value == 42 &&
              events[14].auxiliary == 3);
        CHECK(events[15].kind == RuleEventKind::message && events[15].value == 881 &&
              events[15].auxiliary == 8);
        CHECK(events[16].kind == RuleEventKind::score_refresh &&
              events[16].value == 1000000 && events[16].auxiliary == 1);
        CHECK(events[17].kind == RuleEventKind::audio && events[17].value == 1);
    }
}

TEST_CASE("S3b armed drop boundaries and unsafe state refusal") {
    struct Result {
        std::uint16_t level;
        std::uint8_t armed;
        std::uint16_t step;
        std::uint32_t score;
        std::vector<RuleEvent> events;
    };
    const auto run = [](const std::uint16_t level, const std::uint8_t armed,
                        const std::uint16_t step) {
        Fixture fixture;
        epic::game::Ep1RulesTestAccess::set_drop_targets(fixture.rules, 0, {1, 1, 0});
        epic::game::Ep1RulesTestAccess::set_phys_level(fixture.rules, 0, level);
        epic::game::Ep1RulesTestAccess::set_phys_armed(fixture.rules, 0, armed);
        epic::game::Ep1RulesTestAccess::set_test_step(fixture.rules, 0, step);
        auto context = hit_drop_target(fixture, 0xf4);
        CHECK(context.lockout == 15);
        Result result{fixture.rules.player_state(0).phys_level,
                      fixture.rules.player_state(0).phys_armed,
                      fixture.rules.player_state(0).test_step,
                      fixture.rules.score(0), fixture.rules.take_events()};
        return result;
    };
    const auto has_lamp = [](const std::vector<RuleEvent>& events, const std::uint32_t slot) {
        return std::any_of(events.begin(), events.end(), [slot](const auto& event) {
            return event.kind == RuleEventKind::lamp && event.value == slot;
        });
    };
    const auto has_message = [](const std::vector<RuleEvent>& events) {
        return std::any_of(events.begin(), events.end(), [](const auto& event) {
            return event.kind == RuleEventKind::message && event.value == 881;
        });
    };
    const auto has_test_lamps = [&](const std::vector<RuleEvent>& events) {
        for (std::uint32_t slot = 13; slot <= 17; ++slot) {
            if (!has_lamp(events, slot)) {
                return false;
            }
        }
        return true;
    };

    const auto six = run(5, 1, 12);
    CHECK(six.level == 6 && six.armed == 0 && six.step == 0 && six.score == 1000000);
    CHECK(has_test_lamps(six.events) && has_lamp(six.events, 46) && has_message(six.events));
    const auto seven = run(6, 1, 12);
    CHECK(seven.level == 7 && seven.armed == 0 && seven.step == 0 && seven.score == 1000000);
    CHECK(has_test_lamps(seven.events) && !has_lamp(seven.events, 47) && !has_message(seven.events));
    const auto old_seven = run(7, 1, 12);
    CHECK(old_seven.level == 7 && old_seven.armed == 0 && old_seven.step == 12 &&
          old_seven.score == 1000000);
    CHECK(!has_test_lamps(old_seven.events) && !has_lamp(old_seven.events, 47) &&
          !has_message(old_seven.events));
    const auto abnormal = run(2, 2, 12);
    CHECK(abnormal.level == 2 && abnormal.armed == 2 && abnormal.step == 12 &&
          abnormal.score == 1000000);
    CHECK(!has_test_lamps(abnormal.events) && !has_message(abnormal.events));
    const auto disarmed = run(2, 0, 12);
    CHECK(disarmed.level == 2 && disarmed.armed == 0 && disarmed.step == 12 &&
          disarmed.score == 1000000);
    CHECK(!has_test_lamps(disarmed.events) && !has_message(disarmed.events));
    for (const std::uint8_t armed : {std::uint8_t{0}, std::uint8_t{2}}) {
        const auto high_base = run(8, armed, 12);
        CHECK(high_base.level == 8 && high_base.armed == armed && high_base.step == 12 &&
              high_base.score == 1000000);
        CHECK(!has_test_lamps(high_base.events) && !has_message(high_base.events));
    }

    for (const auto& bank : {std::array<std::uint8_t, 3>{1, 1, 0},
                             std::array<std::uint8_t, 3>{2, 1, 0},
                             std::array<std::uint8_t, 3>{1, 1, 2}}) {
        Fixture refused;
        epic::game::Ep1RulesTestAccess::set_drop_targets(refused.rules, 0, bank);
        epic::game::Ep1RulesTestAccess::set_phys_level(refused.rules, 0, 8);
        epic::game::Ep1RulesTestAccess::set_phys_armed(refused.rules, 0, 1);
        epic::game::Ep1RulesTestAccess::set_test_step(refused.rules, 0, 12);
        auto context = context_for(refused, 0xf4, 49, 245);
        const auto before_context = context;
        const auto before_player = refused.rules.player_state(0);
        const auto before_buffer = refused.physics.collision_buffer();
        CHECK(!refused.rules.dispatch_sensor(context));
        CHECK(context == before_context && refused.rules.player_state(0) == before_player);
        CHECK(refused.physics.collision_buffer() == before_buffer && refused.rules.score(0) == 0 &&
              refused.rules.score_refreshes() == 0);
        const auto events = refused.rules.take_events();
        CHECK(events.size() == 1 && events[0].kind == RuleEventKind::unsupported &&
              events[0].handler == "EP1.drop_targets.phys_state");
    }

    Fixture noncomplete;
    epic::game::Ep1RulesTestAccess::set_drop_targets(noncomplete.rules, 0, {2, 0, 0});
    epic::game::Ep1RulesTestAccess::set_phys_level(noncomplete.rules, 0, 8);
    epic::game::Ep1RulesTestAccess::set_phys_armed(noncomplete.rules, 0, 1);
    epic::game::Ep1RulesTestAccess::set_test_step(noncomplete.rules, 0, 12);
    auto noncomplete_context = context_for(noncomplete, 0xf4, 49, 245);
    CHECK(noncomplete.rules.dispatch_sensor(noncomplete_context));
    CHECK(noncomplete.rules.score(0) == 10000 && noncomplete.rules.score_refreshes() == 1 &&
          noncomplete.rules.player_state(0).phys_level == 8 &&
          noncomplete.rules.player_state(0).phys_armed == 1 &&
          noncomplete.rules.player_state(0).test_step == 12 &&
          (noncomplete.rules.player_state(0).drop_targets == std::array<std::uint8_t, 3>{2, 0, 1}) &&
          noncomplete_context.lockout == 15);
    const auto noncomplete_events = noncomplete.rules.take_events();
    CHECK(std::none_of(noncomplete_events.begin(), noncomplete_events.end(), [](const auto& event) {
        return event.kind == RuleEventKind::unsupported &&
               event.handler == "EP1.drop_targets.phys_state";
    }));

    Fixture already_down;
    epic::game::Ep1RulesTestAccess::set_drop_targets(already_down.rules, 0, {1, 1, 1});
    epic::game::Ep1RulesTestAccess::set_phys_level(already_down.rules, 0, 8);
    epic::game::Ep1RulesTestAccess::set_phys_armed(already_down.rules, 0, 1);
    epic::game::Ep1RulesTestAccess::set_test_step(already_down.rules, 0, 12);
    auto down_context = context_for(already_down, 0xf2, 49, 214);
    const auto before_down_player = already_down.rules.player_state(0);
    CHECK(already_down.rules.dispatch_sensor(down_context) && down_context.lockout == 1);
    CHECK(already_down.rules.player_state(0) == before_down_player &&
          already_down.rules.score(0) == 0 && already_down.rules.take_events().empty());
}

TEST_CASE("S5a normal progression reaches the first multiball") {
    Fixture fixture;
    auto right_context = context_for(fixture, 0xf8, 145, 229);
    const auto finish_right = [&]() {
        unsigned guard = 0;
        while (fixture.rules.right_hole_timer() != 0U) {
            CHECK(fixture.rules.dispatch_sensor(right_context));
            if (++guard > 100U) {
                throw std::runtime_error("right-hole acceptance timer did not eject");
            }
        }
        static_cast<void>(fixture.rules.take_events());
    };
    const auto start_right_action = [&]() {
        finish_right();
        for (const std::uint8_t expected : {std::uint8_t{49}, std::uint8_t{48}, std::uint8_t{47},
                                           std::uint8_t{46}, std::uint8_t{44}}) {
            CHECK(fixture.rules.dispatch_sensor(right_context));
            CHECK(fixture.rules.right_hole_timer() == expected);
            if (expected != 44U) {
                static_cast<void>(fixture.rules.take_events());
            }
        }
    };
    const auto complete_bank = [&]() {
        for (const std::uint8_t value : {std::uint8_t{0xf2}, std::uint8_t{0xf3}, std::uint8_t{0xf4}}) {
            auto context = hit_drop_target(fixture, value);
            static_cast<void>(context);
        }
        static_cast<void>(fixture.rules.take_events());
    };

    start_right_action();
    CHECK(fixture.rules.player_state(0).phys_level == 1 &&
          fixture.rules.player_state(0).phys_armed == 1 && fixture.rules.score(0) == 0 &&
          fixture.rules.right_hole_count() == 1 && fixture.rules.bonus_phys_holes() == 1);
    complete_bank();
    CHECK(fixture.rules.score(0) == 1020000 && fixture.rules.player_state(0).phys_level == 2 &&
          fixture.rules.player_state(0).phys_armed == 0 &&
          fixture.rules.player_state(0).test_step == 0 &&
          fixture.rules.player_state(0).target_bank_count == 1);

    start_right_action();
    CHECK(fixture.rules.score(0) == 6020000 && fixture.rules.player_state(0).phys_level == 2 &&
          fixture.rules.player_state(0).phys_armed == 1 &&
          fixture.rules.right_hole_count() == 2 && fixture.rules.bonus_phys_holes() == 2);
    complete_bank();
    CHECK(fixture.rules.score(0) == 7040000 && fixture.rules.player_state(0).phys_level == 3 &&
          fixture.rules.player_state(0).phys_armed == 0 &&
          fixture.rules.player_state(0).target_bank_count == 2 &&
          fixture.rules.right_hole_count() == 2 && fixture.rules.bonus_phys_holes() == 2);

    finish_right();
    for (unsigned visit = 0; visit < 5; ++visit) {
        CHECK(fixture.rules.mode() == 0);
        CHECK(fixture.rules.dispatch_sensor(right_context));
    }
    CHECK(fixture.rules.right_hole_timer() == 0 && fixture.rules.right_hole_count() == 3 &&
          fixture.rules.bonus_phys_holes() == 3 && fixture.rules.score(0) == 12040000 &&
          fixture.rules.game_state().mode == 1 && fixture.rules.game_state().mode_seconds == 30);
    CHECK(fixture.physics.balls()[0].active == 1 && fixture.physics.balls()[1].active == 1);

    // The next bank leaves level 3 armed, so the following visit is ordinary again.
    complete_bank();
    CHECK(fixture.rules.player_state(0).phys_level == 4 && fixture.rules.player_state(0).phys_armed == 0);
}

TEST_CASE("S5a levels 3 and 5 launch two balls from fixed slots without writeback") {
    for (const std::uint16_t level : {std::uint16_t{3}, std::uint16_t{5}}) {
        Fixture fixture;
        epic::game::Ep1RulesTestAccess::set_phys_level(fixture.rules, 0, level);
        epic::game::Ep1RulesTestAccess::set_right_hole_timer(fixture.rules, 46);
        fixture.physics.set_ball(0, BallState{50, 60, 7, 8, 9, 10, 1});
        fixture.physics.set_ball(1, BallState{70, 80, 11, 12, 13, 14, 0});
        fixture.physics.set_ball(2, BallState{246, 229, 1, 2, 3, 4, 1});
        const auto before = fixture.physics.balls();
        // The ball in the hole is slot 2: the original still writes slots 0 and 1.
        auto context = context_for(fixture, 0xf8, 246, 229, 1);
        context.ball_index = 2;
        const auto before_context = context;
        CHECK(fixture.rules.dispatch_sensor(context));
        const auto& balls = fixture.physics.balls();
        CHECK((balls[0] == BallState{284, 318, 0, -400, 9, 10, 1}));
        CHECK((balls[1] == BallState{284, 336, 0, -380, 13, 14, 0}));
        CHECK(balls[2] == before[2] && balls[3] == before[3] && balls[4] == before[4]);
        CHECK(context.writeback == 0 && context.lockout == 15 && context.x == before_context.x &&
              context.y == before_context.y && context.vx == before_context.vx &&
              context.vy == before_context.vy && context.layer == before_context.layer);
        CHECK(fixture.rules.right_hole_timer() == 0 && fixture.rules.score(0) == 5000000 &&
              fixture.rules.player_state(0).phys_armed == 1 &&
              fixture.rules.player_state(0).phys_complete == 0 &&
              fixture.rules.player_state(0).phys_level == level);
        CHECK(fixture.rules.game_state().mode == 1 && fixture.rules.game_state().mode_seconds == 30 &&
              fixture.rules.game_state().mode_frame == 0);
        const auto events = fixture.rules.take_events();
        CHECK(events.size() == 7);
        CHECK(events[0].kind == RuleEventKind::audio_sweep && events[0].value == 7 &&
              events[0].extra == 9000);
        CHECK(events[1].kind == RuleEventKind::lamp && events[1].value == 40U + level &&
              events[1].auxiliary == 2);
        CHECK(events[2].kind == RuleEventKind::message &&
              events[2].value == (level == 3 ? 1784U : 1823U) && events[2].auxiliary == 0x0101);
        CHECK(events[3].kind == RuleEventKind::score_refresh);
        CHECK(events[4].kind == RuleEventKind::audio && events[4].value == 11);
        CHECK(events[5].kind == RuleEventKind::lamp && events[5].value == 55 &&
              events[5].auxiliary == 1);
        CHECK(events[6].kind == RuleEventKind::lamp && events[6].value == 8 &&
              events[6].auxiliary == 3);
    }
}

TEST_CASE("S5a level 7 launches three balls and still holds the ball in the hole") {
    Fixture fixture;
    epic::game::Ep1RulesTestAccess::set_phys_level(fixture.rules, 0, 7);
    epic::game::Ep1RulesTestAccess::set_right_hole_timer(fixture.rules, 46);
    fixture.physics.set_ball(0, BallState{50, 60, 7, 8, 9, 10, 1});
    fixture.physics.set_ball(1, BallState{});
    fixture.physics.set_ball(2, BallState{});
    auto context = context_for(fixture, 0xf8, 246, 229, 1);
    CHECK(fixture.rules.dispatch_sensor(context));
    const auto& balls = fixture.physics.balls();
    CHECK((balls[0] == BallState{239, 236, 7, 8, 9, 10, 1}));
    CHECK((balls[1] == BallState{284, 336, 0, -400}));
    CHECK((balls[2] == BallState{178, 150, 0, 0}));
    CHECK(balls[3].active == 0 && balls[4].active == 0);
    CHECK(context.writeback == 1 && context.vx == 0 && context.vy == 0 && context.lockout == 1 &&
          context.x == 246 && context.y == 229);
    CHECK(fixture.rules.right_hole_timer() == 44 && fixture.rules.score(0) == 5000000 &&
          fixture.rules.player_state(0).phys_armed == 1 &&
          fixture.rules.player_state(0).phys_complete == 1);
    CHECK(fixture.rules.game_state().mode == 2 && fixture.rules.game_state().mode_seconds == 30 &&
          fixture.rules.game_state().mode_frame == 0);
    auto events = fixture.rules.take_events();
    CHECK(events.size() == 5);
    CHECK(events[1].kind == RuleEventKind::lamp && events[1].value == 47 && events[1].auxiliary == 2);
    CHECK(events[2].kind == RuleEventKind::message && events[2].value == 1858);
    CHECK(events[3].kind == RuleEventKind::score_refresh);
    CHECK(events[4].kind == RuleEventKind::audio_sweep && events[4].value == 16 &&
          events[4].auxiliary == 0 && events[4].extra == 16000);

    for (unsigned timer = 44; timer-- > 0;) {
        CHECK(fixture.rules.dispatch_sensor(context) && fixture.rules.right_hole_timer() == timer);
    }
    CHECK(context.x == 239 && context.y == 236 && context.vx == -190 && context.vy == 90 &&
          fixture.rules.mode() == 2);
    static_cast<void>(fixture.rules.take_events());

    // complete==1: every later visit only shows the completion hint.
    while (fixture.rules.right_hole_timer() != 44U) {
        CHECK(fixture.rules.dispatch_sensor(context));
    }
    events = fixture.rules.take_events();
    CHECK(events.back().kind == RuleEventKind::message && events.back().value == 2055 &&
          fixture.rules.score(0) == 5000000);
}

TEST_CASE("S5a a scanned multiball start moves both balls in the same frame") {
    Fixture fixture(sensor_box(0xf8, 246, 229));
    epic::game::Ep1RulesTestAccess::set_phys_level(fixture.rules, 0, 3);
    epic::game::Ep1RulesTestAccess::set_right_hole_timer(fixture.rules, 46);
    fixture.set_only_ball(BallState{246, 229});
    fixture.physics.set_sensor_lockout(0);
    static_cast<void>(run_frame_events(fixture.physics));
    const auto& balls = fixture.physics.balls();
    CHECK(fixture.rules.mode() == 1);
    CHECK(balls[0].active == 1 && balls[1].active == 1 && balls[2].active == 0);
    CHECK(balls[0].x == 284 && balls[0].y < 318 && balls[0].vy < 0);
    CHECK(balls[1].x == 284 && balls[1].y < 336 && balls[1].vy < 0);
    // Slot 1 is visited after slot 0 in the same gravity loop: exactly one gravity
    // step separates it from a slot launched before that loop.
    CHECK(balls[1].vy > -380);
}

TEST_CASE("S5a mode timer counts whole seconds, clamps and expires with its lamps") {
    Fixture fixture;
    const auto tick = [&](const unsigned frames) {
        for (unsigned frame = 0; frame < frames; ++frame) {
            fixture.rules.mode_timer(fixture.physics);
        }
        return fixture.rules.take_events();
    };
    epic::game::Ep1RulesTestAccess::set_game_running(fixture.rules, 0);
    epic::game::Ep1RulesTestAccess::set_mode_state(fixture.rules, 1, 30, 0);
    CHECK(tick(120).empty() && fixture.rules.game_state().mode_frame == 0);

    epic::game::Ep1RulesTestAccess::set_game_running(fixture.rules, 1);
    CHECK(tick(59).empty() && fixture.rules.game_state().mode_seconds == 30);
    constexpr std::array<std::uint32_t, 5> texts{1657, 1657, 1685, 1714, 1734};
    for (std::uint16_t mode = 0; mode < texts.size(); ++mode) {
        epic::game::Ep1RulesTestAccess::set_mode_state(fixture.rules, mode, 30, 59);
        const auto events = tick(1);
        CHECK(events.size() == 1 && events[0].kind == RuleEventKind::message &&
              events[0].handler == "EP1.mode_timer" && events[0].value == texts[mode] &&
              events[0].auxiliary == 1);
        CHECK(fixture.rules.game_state().mode_seconds == 29 &&
              fixture.rules.game_state().mode_frame == 0 && fixture.rules.mode() == mode);
    }
    epic::game::Ep1RulesTestAccess::set_mode_state(fixture.rules, 1, 500, 59);
    static_cast<void>(tick(1));
    CHECK(fixture.rules.game_state().mode_seconds == 99);

    epic::game::Ep1RulesTestAccess::set_mode_state(fixture.rules, 1, 30, 0);
    auto events = tick(1799);
    CHECK(events.size() == 29 && fixture.rules.mode() == 1);
    events = tick(1);
    CHECK(events.size() == 1 && events[0].kind == RuleEventKind::lamp && events[0].value == 8 &&
          events[0].auxiliary == 1);
    CHECK(fixture.rules.mode() == 0 && fixture.rules.game_state().mode_seconds == 0);
    CHECK(tick(120).empty());

    using Lamps = std::vector<std::pair<std::uint32_t, std::uint32_t>>;
    const auto expire = [&](const std::uint16_t mode) {
        epic::game::Ep1RulesTestAccess::set_mode_state(fixture.rules, mode, 1, 59);
        Lamps lamps;
        for (const auto& event : tick(1)) {
            CHECK(event.kind == RuleEventKind::lamp);
            lamps.emplace_back(event.value, event.auxiliary);
        }
        return lamps;
    };
    CHECK((expire(2) == Lamps{{8, 1}}));
    CHECK((expire(3) == Lamps{{8, 1}, {48, 2}}));
    CHECK((expire(4) == Lamps{{8, 1}, {20, 1}, {19, 3}}));
}

TEST_CASE("S5a the mode timer runs once per frame before the drain test") {
    Fixture fixture;
    epic::game::Ep1RulesTestAccess::set_game_running(fixture.rules, 1);
    fixture.set_only_ball(BallState{100, 100});
    epic::game::Ep1RulesTestAccess::set_mode_state(fixture.rules, 2, 30, 0);
    static_cast<void>(run_frame_events(fixture.physics));
    CHECK(fixture.rules.game_state().mode_frame == 1);

    fixture.set_only_ball(BallState{100, 399});
    fixture.physics.set_ball(1, BallState{200, 100});
    epic::game::Ep1RulesTestAccess::set_mode_state(fixture.rules, 1, 30, 59);
    const auto events = run_frame_events(fixture.physics);
    CHECK(!events.empty() && events[0].kind == RuleEventKind::message && events[0].value == 1657);
    CHECK(fixture.rules.mode() == 0 && fixture.rules.game_state().mode_seconds == 0);
}

namespace {

using F9Access = epic::game::Ep1RulesTestAccess;

std::string f9_events(Fixture& fixture) {
    // One readable token per event, in order.
    std::string text;
    for (const auto& event : fixture.rules.take_events()) {
        const auto value = std::to_string(event.value);
        const auto aux = std::to_string(event.auxiliary);
        switch (event.kind) {
            case RuleEventKind::audio_sweep: text += "W" + value + "/" + aux + "@" + std::to_string(event.extra); break;
            case RuleEventKind::message: text += "M" + value + ":" + aux; break;
            case RuleEventKind::lamp: text += "L" + value + "=" + aux; break;
            case RuleEventKind::number_text: text += "N" + value; break;
            case RuleEventKind::score_refresh: text += "S"; break;
            case RuleEventKind::audio: text += "A" + value; break;
            default: text += "?" + std::string(event.handler); break;
        }
        text += ' ';
    }
    return text;
}

std::string f9_shot(Fixture& fixture, const int x, const std::uint8_t lockout = 35) {
    auto context = context_for(fixture, 0xf9, x, 52, 1);
    const auto before = context;
    CHECK(fixture.rules.dispatch_sensor(context));
    CHECK(context.lockout == lockout && context.writeback == 0 && context.x == before.x &&
          context.y == before.y && context.vx == before.vx && context.vy == before.vy &&
          context.layer == 1);
    return f9_events(fixture);
}

} // namespace

TEST_CASE("S5b F9 zones follow unsigned x limits and record their objective bit") {
    struct Zone {
        int x;
        std::uint8_t bit;
        std::uint16_t ramps;
    };
    for (const auto& zone : {Zone{0, 1, 1}, Zone{74, 1, 1}, Zone{75, 4, 0}, Zone{280, 4, 0},
                             Zone{281, 2, 1}, Zone{-1, 2, 1}}) {
        Fixture fixture;
        F9Access::set_android_level(fixture.rules, 0, 6);
        F9Access::set_req_ai(fixture.rules, 0, 0x40);
        static_cast<void>(f9_shot(fixture, zone.x));
        const auto& state = fixture.rules.player_state(0);
        CHECK(state.req_basic_io == zone.bit && state.req_ai == (0x40 | zone.bit) &&
              state.req_ai2 == zone.bit && state.req_database == 0 && state.req_activate == 0);
        CHECK(fixture.rules.bonus_ramps() == zone.ramps);
    }
}

TEST_CASE("S5b F9 plays the whole android progression in original order") {
    Fixture fixture;
    const auto& state = fixture.rules.player_state(0);
    std::uint32_t score = 0;
    const auto left = [&](const std::uint8_t level, const std::uint32_t points, const std::string& expected,
                          const std::uint8_t lockout = 35) {
        CHECK(f9_shot(fixture, 38, lockout) == expected);
        score += points;
        CHECK(state.android_level == level && fixture.rules.score(0) == score);
    };

    left(0, 100000, "W9/8@6000 M2498:11 S ");
    CHECK(f9_shot(fixture, 290) == "W0/8@16000 L21=3 L18=2 L19=3 M1621:8 ");
    CHECK(state.android_level == 1 && state.iq == 99 && state.req_basic_io == 0 &&
          fixture.rules.score(0) == score);

    // Level 1: all three ramps since the link.
    left(1, 0, "W9/8@6000 M1237:1 ");
    CHECK(f9_shot(fixture, 290) == "W0/8@16000 M1608:265 N99 S ");
    score += 990000;
    CHECK(f9_shot(fixture, 100).empty() && state.req_basic_io == 7);
    left(2, 5000000, "W9/8@6000 L21=2 L22=3 M1087:1 S ");
    CHECK(state.req_ai == 0 && fixture.rules.mode() == 0);

    left(2, 0, "W9/8@6000 M1264:1 ");
    F9Access::set_req_ai(fixture.rules, 0, 0x0e);
    left(3, 10000000, "W9/8@6000 L22=2 L23=3 L20=3 L19=1 M1110:1 S ");
    CHECK(state.req_ai2 == 0 && fixture.rules.mode() == 4 && fixture.rules.game_state().mode_seconds == 10 &&
          fixture.rules.game_state().mode_frame == 0xffd8);

    // The virus: the first second lasts 100 frames, then the right ramp flushes it.
    F9Access::set_game_running(fixture.rules, 1);
    for (unsigned frame = 0; frame < 99; ++frame) {
        fixture.rules.mode_timer(fixture.physics);
    }
    CHECK(f9_events(fixture).empty());
    fixture.rules.mode_timer(fixture.physics);
    CHECK(f9_events(fixture) == "M1734:1 " && fixture.rules.game_state().mode_seconds == 9);
    CHECK(f9_shot(fixture, 290) == "W0/8@16000 L20=1 L19=3 M2416:11 S W16/5@16000 ");
    score += 15000000;
    CHECK(fixture.rules.mode() == 0 && fixture.rules.game_state().mode_seconds == 0 &&
          fixture.rules.score(0) == score && state.android_level == 3);

    left(3, 0, "W9/8@6000 M1294:1 ");
    F9Access::set_req_ai2(fixture.rules, 0, 0x1e);
    left(4, 20000000, "W9/8@6000 L23=2 L24=3 M1128:1 S ");
    CHECK(state.req_database == 0 && fixture.rules.mode() == 0);

    left(4, 0, "W9/8@6000 M1323:1 ");
    F9Access::set_req_database(fixture.rules, 0, 0x0f);
    F9Access::set_req_activate(fixture.rules, 0, 1);
    left(5, 35000000, "W9/8@6000 L24=2 L25=3 L20=3 L19=1 M1147:1 S ");
    CHECK(state.req_activate == 0 && fixture.rules.mode() == 4 &&
          fixture.rules.game_state().mode_frame == 0xffce);

    left(5, 0, "W9/8@6000 M1352:1 ");
    F9Access::set_req_activate(fixture.rules, 0, 1);
    left(6, 0, "W9/8@6000 L48=1 A11 L25=1 L24=1 L23=1 L22=1 L21=1 L12=2 L11=2 W18/0@8500 M1171:1 S ");
    CHECK(fixture.rules.mode() == 3 && fixture.rules.game_state().mode_seconds == 30 &&
          fixture.rules.game_state().mode_frame == 0xffe2);

    // Super jackpot, which does not count as a ramp and locks out for 15 frames only.
    const auto ramps = fixture.rules.bonus_ramps();
    left(6, 100000000, "W9/8@6000 S M1217:257 L48=2 W7/13@3000 ", 15);
    CHECK(fixture.rules.bonus_ramps() == ramps && fixture.rules.mode() == 0 &&
          fixture.rules.game_state().mode_seconds == 0 && fixture.rules.game_state().mode_frame == 0);
    left(6, 0, "W9/8@6000 ");
    CHECK(fixture.rules.bonus_ramps() == ramps + 1U);
}

TEST_CASE("S5b I.Q. is announced from 100 on every change and feeds the right ramp") {
    Fixture fixture;
    fixture.rules.before_gravity(fixture.physics);
    CHECK(f9_events(fixture).empty());
    static_cast<void>(f9_shot(fixture, 290));
    fixture.rules.before_gravity(fixture.physics);
    CHECK(f9_events(fixture).empty()); // 99 stays silent.

    fixture.physics.set_ball(0, BallState{150, 100});
    for (const std::uint16_t iq : {std::uint16_t{100}, std::uint16_t{101}}) {
        fixture.rules.kicker(fixture.physics, 0, 0);
        static_cast<void>(f9_events(fixture));
        fixture.rules.before_gravity(fixture.physics);
        CHECK(f9_events(fixture) == "S M2043:1 N" + std::to_string(iq) + " ");
        CHECK(fixture.rules.player_state(0).iq == iq && fixture.rules.player_state(0).iq_shown == iq);
        fixture.rules.before_gravity(fixture.physics);
        CHECK(f9_events(fixture).empty());
    }
    const auto before = fixture.rules.score(0);
    CHECK(f9_shot(fixture, 290) == "W0/8@16000 M1608:265 N101 S ");
    CHECK(fixture.rules.score(0) == before + 1010000U);
}

TEST_CASE("S5a losing one multiball ball costs nothing until the table is empty") {
    for (const bool original_cycle : {false, true}) {
        Fixture fixture({}, original_cycle);
        fixture.set_only_ball(BallState{100, 399});
        fixture.physics.set_ball(1, BallState{200, 100});
        fixture.physics.set_ball(2, BallState{60, 100});
        epic::game::Ep1RulesTestAccess::set_mode_state(fixture.rules, 2, 30, 0);
        epic::game::Ep1RulesTestAccess::set_score(fixture.rules, 0, 5000);
        static_cast<void>(run_frame_events(fixture.physics));
        // Mode 2 survives a drain; only mode 1 ends there.
        CHECK(fixture.rules.mode() == 2 && fixture.rules.balls_remaining() == 3);
        CHECK(fixture.physics.balls()[0].active == 0 && fixture.physics.balls()[1].active == 1 &&
              fixture.physics.balls()[2].active == 1);

        fixture.physics.set_ball(1, BallState{200, 399});
        fixture.physics.set_ball(2, BallState{60, 399});
        static_cast<void>(run_frame_events(fixture.physics));
        CHECK(fixture.physics.balls()[0].active == 1 && fixture.physics.serve_delay() == 6);
        for (unsigned frame = 0; frame < 5; ++frame) {
            static_cast<void>(run_frame_events(fixture.physics));
        }
        CHECK(fixture.physics.serve_delay() == 1 && fixture.rules.balls_remaining() == 2);
        CHECK(fixture.rules.mode() == 0 && fixture.rules.game_state().mode_seconds == 0);
    }
}

TEST_CASE("S4a F5 entry timer 35 and eject") {
    Fixture fixture;
    auto context = context_for(fixture, 0xf5, 10, 16);
    CHECK(fixture.rules.dispatch_sensor(context));
    CHECK(fixture.rules.test_hole_timer() == 69 && fixture.rules.test_hole_count() == 1 &&
          fixture.rules.bonus_tests() == 1);
    CHECK((fixture.rules.player_state(0).req_database & 8U) != 0 &&
          (fixture.rules.player_state(0).req_ai2 & 8U) != 0);
    CHECK(fixture.rules.score(0) == 0 && context.x == 10 && context.y == 16 &&
          context.layer == 0 && context.writeback == 1 && context.vx == 0 &&
          context.vy == 0 && context.lockout == 1);
    auto events = fixture.rules.take_events();
    CHECK(events.size() == 2 && events[0].kind == RuleEventKind::audio &&
          events[0].value == 11 && events[1].kind == RuleEventKind::lamp &&
          events[1].value == 52 && events[1].auxiliary == 2);

    CHECK(fixture.rules.dispatch_sensor(context));
    CHECK(fixture.rules.test_hole_timer() == 68 && fixture.rules.test_hole_count() == 1 &&
          fixture.rules.bonus_tests() == 1 && fixture.rules.take_events().empty());

    context.writeback = 0;
    context.vx = 77;
    context.vy = 88;
    context.lockout = 0;
    epic::game::Ep1RulesTestAccess::set_test_hole_timer(fixture.rules, 36);
    CHECK(fixture.rules.dispatch_sensor(context));
    CHECK(fixture.rules.test_hole_timer() == 35 && fixture.rules.test_hole_count() == 1 &&
          fixture.rules.bonus_tests() == 1 && context.writeback == 1 && context.vx == 0 &&
          context.vy == 0 && context.lockout == 1);
    events = fixture.rules.take_events();
    CHECK(events.size() == 3 && events[0].kind == RuleEventKind::lamp &&
          events[0].value == 52 && events[0].auxiliary == 1 &&
          events[1].kind == RuleEventKind::lamp && events[1].value == 53 &&
          events[1].auxiliary == 2 && events[2].kind == RuleEventKind::audio &&
          events[2].value == 11);
    CHECK(fixture.rules.dispatch_sensor(context));
    CHECK(fixture.rules.test_hole_timer() == 34 && context.writeback == 1 && context.vx == 0 &&
          context.vy == 0 && context.lockout == 1 && fixture.rules.take_events().empty());

    epic::game::Ep1RulesTestAccess::set_test_hole_timer(fixture.rules, 1);
    context.writeback = 0;
    context.vx = 77;
    context.vy = 88;
    context.lockout = 0;
    CHECK(fixture.rules.dispatch_sensor(context));
    CHECK(fixture.rules.test_hole_timer() == 0 && context.writeback == 1 &&
          context.x == 178 && context.y == 150 && context.vx == -65 &&
          context.vy == 170 && context.lockout == 15);
    events = fixture.rules.take_events();
    CHECK(events.size() == 2 && events[0].kind == RuleEventKind::audio &&
          events[0].value == 11 && events[1].kind == RuleEventKind::lamp &&
          events[1].value == 53 && events[1].auxiliary == 1);
}

TEST_CASE("S4a F5 strict DMD refusal and post-action boundary") {
    for (const std::uint8_t timer : {std::uint8_t{66}}) {
        Fixture fixture;
        epic::game::Ep1RulesTestAccess::set_test_hole_timer(fixture.rules, timer);
        epic::game::Ep1RulesTestAccess::set_test_hole_count(fixture.rules, 7);
        epic::game::Ep1RulesTestAccess::set_bonus_tests(fixture.rules, 8);
        epic::game::Ep1RulesTestAccess::set_mode_state(fixture.rules, 2, 30, 40);
        auto context = context_for(fixture, 0xf5, 10, 16);
        const auto before_context = context;
        const auto before_player = fixture.rules.player_state(0);
        const auto before_buffer = fixture.physics.collision_buffer();
        const auto before_balls = fixture.physics.balls();
        CHECK(!fixture.rules.dispatch_sensor(context));
        CHECK(context == before_context && fixture.rules.player_state(0) == before_player);
        CHECK(fixture.physics.collision_buffer() == before_buffer &&
              fixture.physics.balls() == before_balls);
        CHECK(fixture.rules.test_hole_timer() == timer && fixture.rules.test_hole_count() == 7 &&
              fixture.rules.bonus_tests() == 8 && fixture.rules.score(0) == 0 &&
              fixture.rules.game_state().mode == 2 &&
              fixture.rules.game_state().mode_seconds == 30 &&
              fixture.rules.game_state().mode_frame == 40);
        const auto events = fixture.rules.take_events();
        CHECK(events.size() == 1 && events[0].kind == RuleEventKind::unsupported &&
              events[0].handler == "EP1.test_hole.dmd_strict");
    }

    for (const std::uint8_t timer : {std::uint8_t{67}, std::uint8_t{68}, std::uint8_t{69},
                                     std::uint8_t{70}}) {
        Fixture early;
        epic::game::Ep1RulesTestAccess::set_test_hole_timer(early.rules, timer);
        auto early_context = context_for(early, 0xf5, 10, 16);
        CHECK(early.rules.dispatch_sensor(early_context));
        CHECK(early.rules.test_hole_timer() == static_cast<std::uint8_t>(timer - 1U) &&
              early.rules.take_events().empty());
    }

    Fixture post_action;
    epic::game::Ep1RulesTestAccess::set_test_hole_timer(post_action.rules, 65);
    epic::game::Ep1RulesTestAccess::set_mode_state(post_action.rules, 2, 30, 40);
    auto context = context_for(post_action, 0xf5, 10, 16);
    CHECK(post_action.rules.dispatch_sensor(context));
    CHECK(post_action.rules.test_hole_timer() == 64 && post_action.rules.score(0) == 0 &&
          post_action.rules.game_state().mode == 2 &&
          post_action.rules.game_state().mode_seconds == 30 &&
          post_action.rules.game_state().mode_frame == 40 && context.writeback == 1 &&
          context.vx == 0 && context.vy == 0 && context.lockout == 1 &&
          post_action.rules.take_events().empty());
}

TEST_CASE("S4a F5 layer and tilt filters precede strict refusal") {
    for (const std::uint8_t timer : {std::uint8_t{0}, std::uint8_t{66}}) {
        Fixture layer_one;
        epic::game::Ep1RulesTestAccess::set_test_hole_timer(layer_one.rules, timer);
        auto layer_context = context_for(layer_one, 0xf5, 10, 16, 1);
        const auto before_layer_context = layer_context;
        const auto before_layer_player = layer_one.rules.player_state(0);
        CHECK(!layer_one.rules.dispatch_sensor(layer_context));
        CHECK(layer_context == before_layer_context &&
              layer_one.rules.player_state(0) == before_layer_player &&
              layer_one.rules.test_hole_timer() == timer && layer_one.rules.test_hole_count() == 0 &&
              layer_one.rules.bonus_tests() == 0 && layer_one.rules.take_events().empty());

        Fixture tilted;
        epic::game::Ep1RulesTestAccess::set_test_hole_timer(tilted.rules, timer);
        auto tilted_context = context_for(tilted, 0xf5, 10, 16);
        tilted_context.tilted = true;
        const auto before_tilted_context = tilted_context;
        const auto before_tilted_player = tilted.rules.player_state(0);
        CHECK(!tilted.rules.dispatch_sensor(tilted_context));
        CHECK(tilted_context == before_tilted_context &&
              tilted.rules.player_state(0) == before_tilted_player &&
              tilted.rules.test_hole_timer() == timer && tilted.rules.test_hole_count() == 0 &&
              tilted.rules.bonus_tests() == 0 && tilted.rules.take_events().empty());
    }
}

TEST_CASE("S4a F5 counter wrap reset policy and pixel scan") {
    Fixture fixture;
    epic::game::Ep1RulesTestAccess::set_test_hole_count(fixture.rules, 255);
    epic::game::Ep1RulesTestAccess::set_bonus_tests(fixture.rules, 0xffffU);
    auto context = context_for(fixture, 0xf5, 10, 16);
    CHECK(fixture.rules.dispatch_sensor(context));
    CHECK(fixture.rules.test_hole_count() == 0 && fixture.rules.bonus_tests() == 0 &&
          fixture.rules.test_hole_timer() == 69);
    static_cast<void>(fixture.rules.take_events());

    epic::game::Ep1RulesTestAccess::set_test_hole_count(fixture.rules, 7);
    epic::game::Ep1RulesTestAccess::set_bonus_tests(fixture.rules, 7);
    // Simplified-port policy only: ordinary preservation is not original bonus consumption.
    fixture.rules.ball_lost(fixture.physics);
    CHECK(fixture.rules.test_hole_timer() == 69 && fixture.rules.test_hole_count() == 7 &&
          fixture.rules.bonus_tests() == 7);
    fixture.physics.set_tilted(true);
    fixture.rules.ball_lost(fixture.physics);
    CHECK(fixture.rules.bonus_tests() == 0 && fixture.rules.test_hole_count() == 7 &&
          fixture.rules.test_hole_timer() == 69);

    fixture.rules.new_game(fixture.physics);
    CHECK(fixture.rules.test_hole_timer() == 0 && fixture.rules.test_hole_count() == 0 &&
          fixture.rules.bonus_tests() == 0 && fixture.rules.player_state(0).req_database == 0 &&
          fixture.rules.player_state(0).req_ai2 == 0);

    Fixture high_bit;
    epic::game::Ep1RulesTestAccess::set_bonus_tests(high_bit.rules, 0x8000U);
    auto high_bit_context = context_for(high_bit, 0xf5, 10, 16);
    CHECK(high_bit.rules.dispatch_sensor(high_bit_context) &&
          high_bit.rules.bonus_tests() == 0x8001U);

    Fixture scanned(sensor_box(0xf5, 10, 16, 1, 1));
    scanned.set_only_ball(BallState{10, 16});
    scanned.physics.frame_logic();
    CHECK(scanned.rules.test_hole_timer() == 69 && scanned.rules.test_hole_count() == 1 &&
          scanned.rules.bonus_tests() == 1 && scanned.physics.sensor_candidates_total() == 1 &&
          scanned.physics.sensor_dispatched_total() == 1 &&
          scanned.physics.sensor_handled_total() == 1 && scanned.physics.sensor_lockout() == 1);
}

TEST_CASE("S2 left-hole timer 55 writes all 15 targets once and decrements twice") {
    Fixture fixture;
    epic::game::Ep1RulesTestAccess::set_center_hole_timer(fixture.rules, 56);
    epic::game::Ep1RulesTestAccess::set_millions_count(fixture.rules, 2);
    epic::game::Ep1RulesTestAccess::set_diverter_state(fixture.rules, 0);
    auto context = context_for(fixture, 0xf8, 10, 252, 1);
    context.tilted = true;
    context.vx = 77;
    context.vy = 88;
    perturb_diverter(fixture);
    const auto baseline = fixture.physics.collision_buffer();
    epic::game::Ep1RulesTestAccess::enable_diverter_journal(fixture.physics, true);
    static_cast<void>(fixture.rules.take_events());

    CHECK(fixture.rules.dispatch_sensor(context));
    CHECK(fixture.rules.center_hole_timer() == 54);
    CHECK(fixture.rules.millions_count() == 2 && fixture.rules.score(0) == 0 &&
          fixture.rules.score_refreshes() == 0);
    CHECK(fixture.rules.player_state(0).diverter_state == 1);
    CHECK(context.layer == 0 && context.writeback == 1 && context.vx == 0 &&
          context.vy == 0 && context.lockout == 1);
    CHECK(fixture.physics.collision_buffer() == expected_diverter_buffer(baseline, 0x00));
    check_diverter_sentinels(fixture);
    CHECK(fixture.physics.ep1_diverter_outside_value() == 0x00);
    CHECK(epic::game::Ep1RulesTestAccess::diverter_journal_count(fixture.physics) == 15U);
    CHECK(epic::game::Ep1RulesTestAccess::diverter_journal(fixture.physics) ==
          epic::game::ep1_expected_diverter_journal());

    const auto events = fixture.rules.take_events();
    CHECK(events.size() == 5);
    if (events.size() >= 5) {
        CHECK(events[0].kind == RuleEventKind::audio && events[0].value == 11);
        CHECK(events[1].kind == RuleEventKind::lamp && events[1].value == 58 &&
              events[1].auxiliary == 1);
        CHECK(events[2].kind == RuleEventKind::lamp && events[2].value == 53 &&
              events[2].auxiliary == 2);
        CHECK(events[3].kind == RuleEventKind::lamp && events[3].value == 57 &&
              events[3].auxiliary == 2);
        CHECK(events[4].kind == RuleEventKind::lamp && events[4].value == 60 &&
              events[4].auxiliary == 2);
    }

    perturb_diverter(fixture);
    const auto held_buffer = fixture.physics.collision_buffer();
    context.layer = 1;
    context.lockout = 0;
    CHECK(fixture.rules.dispatch_sensor(context));
    CHECK(fixture.rules.center_hole_timer() == 53);
    CHECK(fixture.physics.collision_buffer() == held_buffer);
    CHECK(fixture.physics.ep1_diverter_outside_value() == 0xa5);
    CHECK(epic::game::Ep1RulesTestAccess::diverter_journal_count(fixture.physics) == 15U);
    CHECK(epic::game::Ep1RulesTestAccess::diverter_journal(fixture.physics) ==
          epic::game::ep1_expected_diverter_journal());
    CHECK(fixture.rules.take_events().empty());
}

TEST_CASE("S2 middle F8 diverter toggles both directions with exact events and pixels") {
    Fixture fixture;
    auto context = context_for(fixture, 0xf8, 83, 268, 1);
    context.tilted = true;
    context.vx = 77;
    context.vy = 88;
    epic::game::Ep1RulesTestAccess::set_diverter_state(fixture.rules, 0);
    perturb_diverter(fixture);
    const auto baseline = fixture.physics.collision_buffer();
    epic::game::Ep1RulesTestAccess::enable_diverter_journal(fixture.physics, true);

    CHECK(fixture.rules.dispatch_sensor(context));
    CHECK(fixture.rules.player_state(0).diverter_state == 1);
    CHECK(context.layer == 1 && context.writeback == 0 && context.vx == 77 &&
          context.vy == 88 && context.lockout == 20);
    CHECK(fixture.rules.center_hole_timer() == 0 && fixture.rules.score(0) == 0 &&
          fixture.rules.score_refreshes() == 0);
    CHECK(fixture.physics.collision_buffer() == expected_diverter_buffer(baseline, 0x01));
    check_diverter_sentinels(fixture);
    CHECK(fixture.physics.ep1_diverter_outside_value() == 0x01);
    CHECK(epic::game::Ep1RulesTestAccess::diverter_journal_count(fixture.physics) == 15U);
    CHECK(epic::game::Ep1RulesTestAccess::diverter_journal(fixture.physics) ==
          epic::game::ep1_expected_diverter_journal());

    auto events = fixture.rules.take_events();
    CHECK(events.size() == 4);
    if (events.size() == 4) {
        CHECK(events[0].kind == RuleEventKind::audio_rate &&
              events[0].handler == "EP1.F8.diverter" && events[0].value == 22000);
        CHECK(events[1].kind == RuleEventKind::audio && events[1].value == 10 &&
              events[1].auxiliary == 22000);
        CHECK(events[2].kind == RuleEventKind::lamp && events[2].value == 60 &&
              events[2].auxiliary == 2);
        CHECK(events[3].kind == RuleEventKind::lamp && events[3].value == 57 &&
              events[3].auxiliary == 2);
        epic::game::StepReport report;
        report.rule_events = events;
        const auto record = epic::game::trace_record(0, 0, fixture.physics, report);
        CHECK(record.find("\"kind\":\"audio_rate\",\"handler\":\"EP1.F8.diverter\","
                          "\"value\":22000") != std::string::npos);
    }

    epic::game::Ep1RulesTestAccess::set_diverter_state(fixture.rules, 1);
    perturb_diverter(fixture);
    const auto second_baseline = fixture.physics.collision_buffer();
    context.lockout = 0;
    CHECK(fixture.rules.dispatch_sensor(context));
    CHECK(fixture.rules.player_state(0).diverter_state == 0 && context.lockout == 20);
    CHECK(fixture.physics.collision_buffer() == expected_diverter_buffer(second_baseline, 0xc0));
    check_diverter_sentinels(fixture);
    CHECK(fixture.physics.ep1_diverter_outside_value() == 0xc0);
    CHECK(epic::game::Ep1RulesTestAccess::diverter_journal_count(fixture.physics) == 15U);
    CHECK(epic::game::Ep1RulesTestAccess::diverter_journal(fixture.physics) ==
          epic::game::ep1_expected_diverter_journal());
    events = fixture.rules.take_events();
    CHECK(events.size() == 4);
    if (events.size() == 4) {
        CHECK(events[0].kind == RuleEventKind::audio_rate && events[0].value == 22000);
        CHECK(events[1].kind == RuleEventKind::audio && events[1].value == 10 &&
              events[1].auxiliary == 22000);
        CHECK(events[2].kind == RuleEventKind::lamp && events[2].value == 60 &&
              events[2].auxiliary == 1);
        CHECK(events[3].kind == RuleEventKind::lamp && events[3].value == 57 &&
              events[3].auxiliary == 1);
    }
}

TEST_CASE("S2 F8 routing preserves unsigned and signed boundaries") {
    for (const int x : {51, 144}) {
        Fixture fixture;
        epic::game::Ep1RulesTestAccess::set_diverter_state(fixture.rules, 0);
        auto context = context_for(fixture, 0xf8, x, 268, 1);
        context.tilted = true;
        CHECK(fixture.rules.dispatch_sensor(context));
        CHECK(fixture.rules.player_state(0).diverter_state == 1 && context.lockout == 20);
    }
    for (const int x : {145, -1}) {
        Fixture fixture;
        epic::game::Ep1RulesTestAccess::set_diverter_state(fixture.rules, 0);
        epic::game::Ep1RulesTestAccess::set_diverter_outside_available(fixture.rules, false);
        auto context = context_for(fixture, 0xf8, x, 268, 1);
        context.tilted = true;
        perturb_diverter(fixture);
        const auto baseline = fixture.physics.collision_buffer();
        CHECK(fixture.rules.dispatch_sensor(context));
        CHECK(fixture.rules.right_hole_timer() == 49 && context.layer == 1 &&
              fixture.rules.player_state(0).diverter_state == 0);
        CHECK(fixture.physics.collision_buffer() == baseline);
        CHECK(fixture.physics.ep1_diverter_outside_value() == 0xa5);
    }

    Fixture left;
    auto left_context = context_for(left, 0xf8, 50, 320, 1);
    left_context.tilted = true;
    CHECK(left.rules.dispatch_sensor(left_context));
    CHECK(left.rules.center_hole_timer() == 79 && left_context.layer == 0);

    Fixture kickback;
    auto kickback_context = context_for(kickback, 0xf8, 50, 321, 1);
    kickback_context.tilted = true;
    CHECK(kickback.rules.dispatch_sensor(kickback_context));
    CHECK(kickback.rules.gate_timer() == 120 && kickback_context.vy == -300);
}

TEST_CASE("S2 diverter preflight refusals leave all port state unchanged") {
    for (const std::uint8_t timer : {std::uint8_t{0}, std::uint8_t{56}}) {
        Fixture fixture;
        epic::game::Ep1RulesTestAccess::set_diverter_outside_available(fixture.rules, false);
        epic::game::Ep1RulesTestAccess::set_center_hole_timer(fixture.rules, timer);
        epic::game::Ep1RulesTestAccess::set_millions_count(fixture.rules, 2);
        epic::game::Ep1RulesTestAccess::set_diverter_state(fixture.rules, 0);
        auto context = context_for(fixture, 0xf8, 10, 252, 1);
        context.tilted = true;
        perturb_diverter(fixture);
        const auto before_context = context;
        const auto before_player = fixture.rules.player_state(0);
        const auto before_buffer = fixture.physics.collision_buffer();

        CHECK(!fixture.rules.dispatch_sensor(context));
        CHECK(context == before_context && fixture.rules.player_state(0) == before_player);
        CHECK(fixture.physics.collision_buffer() == before_buffer);
        CHECK(fixture.physics.ep1_diverter_outside_value() == 0xa5);
        CHECK(fixture.rules.center_hole_timer() == timer && fixture.rules.millions_count() == 2);
        CHECK(fixture.rules.score(0) == 0 && fixture.rules.score_refreshes() == 0);
        const auto events = fixture.rules.take_events();
        CHECK(events.size() == 1 && events[0].kind == RuleEventKind::unsupported &&
              events[0].handler == "EP1.F8.left_hole.diverter_pixels");
    }

    for (const std::uint8_t initial_state : {std::uint8_t{0}, std::uint8_t{2}}) {
        Fixture fixture;
        epic::game::Ep1RulesTestAccess::set_diverter_state(fixture.rules, initial_state);
        epic::game::Ep1RulesTestAccess::set_diverter_outside_available(fixture.rules,
                                                                       initial_state == 2);
        auto context = context_for(fixture, 0xf8, 83, 268, 1);
        context.tilted = true;
        perturb_diverter(fixture);
        const auto before_context = context;
        const auto before_player = fixture.rules.player_state(0);
        const auto before_buffer = fixture.physics.collision_buffer();

        CHECK(!fixture.rules.dispatch_sensor(context));
        CHECK(context == before_context && fixture.rules.player_state(0) == before_player);
        CHECK(fixture.physics.collision_buffer() == before_buffer);
        CHECK(fixture.physics.ep1_diverter_outside_value() == 0xa5);
        const auto events = fixture.rules.take_events();
        CHECK(events.size() == 1 && events[0].kind == RuleEventKind::unsupported &&
              events[0].handler == "EP1.F8.diverter.pixels");
    }
}

TEST_CASE("S2 left-hole timer 75 and eject preserve exact award and payload boundaries") {
    {
        Fixture fixture;
        epic::game::Ep1RulesTestAccess::set_center_hole_timer(fixture.rules, 76);
        epic::game::Ep1RulesTestAccess::set_millions_count(fixture.rules, 2);
        auto context = context_for(fixture, 0xf8, 10, 252);
        perturb_diverter(fixture);
        const auto baseline = fixture.physics.collision_buffer();
        CHECK(fixture.rules.dispatch_sensor(context));
        CHECK(fixture.rules.center_hole_timer() == 74 && fixture.rules.millions_count() == 2);
        CHECK(fixture.rules.score(0) == 2000000 && fixture.rules.score_refreshes() == 1);
        CHECK(context.writeback == 1 && context.vx == 0 && context.vy == 0 && context.lockout == 1);
        CHECK(fixture.physics.collision_buffer() == baseline);
        CHECK(fixture.physics.ep1_diverter_outside_value() == 0xa5);
        check_diverter_sentinels(fixture);
        const auto events = fixture.rules.take_events();
        CHECK(events.size() == 2 && events[0].kind == RuleEventKind::message &&
              events[0].value == 1192 && events[0].auxiliary == 1 &&
              events[1].kind == RuleEventKind::score_refresh &&
              events[1].value == 2000000 && events[1].auxiliary == 1);
    }
    {
        Fixture fixture;
        epic::game::Ep1RulesTestAccess::set_center_hole_timer(fixture.rules, 76);
        epic::game::Ep1RulesTestAccess::set_millions_count(fixture.rules, 2);
        auto context = context_for(fixture, 0xf8, 10, 252, 1);
        context.tilted = true;
        perturb_diverter(fixture);
        const auto baseline = fixture.physics.collision_buffer();
        CHECK(fixture.rules.dispatch_sensor(context));
        CHECK(fixture.rules.center_hole_timer() == 74 && fixture.rules.score(0) == 0 &&
              fixture.rules.score_refreshes() == 0 && context.layer == 0);
        CHECK(fixture.physics.collision_buffer() == baseline);
        CHECK(fixture.physics.ep1_diverter_outside_value() == 0xa5);
        CHECK(fixture.rules.take_events().empty());
    }
    {
        Fixture fixture;
        epic::game::Ep1RulesTestAccess::set_center_hole_timer(fixture.rules, 1);
        epic::game::Ep1RulesTestAccess::set_millions_count(fixture.rules, 2);
        auto context = context_for(fixture, 0xf8, 10, 252, 1);
        context.tilted = true;
        perturb_diverter(fixture);
        const auto baseline = fixture.physics.collision_buffer();
        CHECK(fixture.rules.dispatch_sensor(context));
        CHECK(fixture.rules.center_hole_timer() == 0 && context.writeback == 1 &&
              context.x == 178 && context.y == 150 && context.vx == -65 &&
              context.vy == 170 && context.lockout == 15 && context.layer == 0);
        CHECK(fixture.physics.collision_buffer() == baseline);
        CHECK(fixture.physics.ep1_diverter_outside_value() == 0xa5);
        const auto events = fixture.rules.take_events();
        CHECK(events.size() == 2 && events[0].kind == RuleEventKind::audio &&
              events[0].value == 11 && events[1].kind == RuleEventKind::lamp &&
              events[1].value == 53 && events[1].auxiliary == 1);
    }
}

TEST_CASE("S2 normal pixel scan drives AH-zero left hole and middle diverter") {
    Fixture left(sensor_box(0xf8, 10, 252, 1, 1));
    epic::game::Ep1RulesTestAccess::set_center_hole_timer(left.rules, 56);
    epic::game::Ep1RulesTestAccess::set_millions_count(left.rules, 2);
    epic::game::Ep1RulesTestAccess::set_diverter_state(left.rules, 0);
    perturb_diverter(left);
    const auto left_baseline = left.physics.collision_buffer();
    left.set_only_ball(BallState{10, 252});
    left.physics.frame_logic();
    CHECK(left.rules.center_hole_timer() == 54 && left.rules.millions_count() == 2);
    CHECK(left.physics.collision_buffer() == expected_diverter_buffer(left_baseline, 0x00));
    CHECK(left.physics.ep1_diverter_outside_value() == 0x00);
    CHECK(left.physics.sensor_candidates_total() == 1 && left.physics.sensor_dispatched_total() == 1 &&
          left.physics.sensor_handled_total() == 1 && left.physics.sensor_lockout() == 1);
    check_diverter_sentinels(left);

    Fixture middle(sensor_box(0xf8, 83, 268, 1, 1));
    epic::game::Ep1RulesTestAccess::set_diverter_state(middle.rules, 0);
    perturb_diverter(middle);
    const auto middle_baseline = middle.physics.collision_buffer();
    auto ball = BallState{83, 268};
    ball.layer = 1;
    middle.set_only_ball(ball);
    middle.physics.set_tilted(true);
    middle.physics.frame_logic();
    CHECK(middle.rules.player_state(0).diverter_state == 1 && middle.physics.balls()[0].layer == 1);
    CHECK(middle.physics.collision_buffer() == expected_diverter_buffer(middle_baseline, 0x01));
    CHECK(middle.physics.ep1_diverter_outside_value() == 0x01);
    CHECK(middle.physics.sensor_candidates_total() == 1 && middle.physics.sensor_dispatched_total() == 1 &&
          middle.physics.sensor_handled_total() == 1 && middle.physics.sensor_lockout() == 20);
    check_diverter_sentinels(middle);
}

TEST_CASE("EP1 F8 left hole awards millions count with one refresh per entry") {
    Fixture fixture;
    auto context = context_for(fixture, 0xf8, 10, 252);
    run_left_entry(fixture, context);
    CHECK(fixture.rules.millions_count() == 1);
    CHECK(fixture.rules.score(0) == 1000000);
    CHECK(fixture.rules.score_refreshes() == 1);

    run_left_entry(fixture, context);
    CHECK(fixture.rules.millions_count() == 2);
    CHECK(fixture.rules.score(0) == 3000000); // Second entry awards 2 x 1,000,000.
    CHECK(fixture.rules.score_refreshes() == 2);
    const auto events = fixture.rules.take_events();
    CHECK(std::none_of(events.begin(), events.end(), [](const auto& event) {
        return event.kind == RuleEventKind::unsupported &&
               event.handler == "EP1.F8.left_hole.diverter_pixels";
    }));
}

TEST_CASE("EP1 simplified drain game over and new game preserve score until reset") {
    Fixture fixture;
    fixture.rules.new_game(fixture.physics);
    CHECK(fixture.rules.balls_remaining() == 3);
    CHECK(fixture.physics.balls()[0].active == 1);
    CHECK(!fixture.physics.serve_on_empty());
    auto context = context_for(fixture, 0xfa, 169, 31);
    CHECK(fixture.rules.dispatch_sensor(context));
    CHECK(fixture.rules.score(0) == 2050000);

    for (const unsigned expected : {2U, 1U, 0U}) {
        auto ball = fixture.physics.balls()[0];
        ball.active = 1;
        ball.y = static_cast<std::int16_t>(fixture.physics.data().drain_y);
        fixture.physics.set_ball(0, ball);
        fixture.physics.frame_logic();
        CHECK(fixture.rules.balls_remaining() == expected);
        CHECK(fixture.rules.score(0) == 2050000); // No fabricated bonus payout.
        if (expected != 0) {
            CHECK(!fixture.rules.game_over());
            CHECK(fixture.physics.balls()[0].active == 1);
            CHECK(fixture.physics.balls()[0].y == fixture.physics.data().serve.y);
        } else {
            CHECK(fixture.rules.game_over());
            CHECK(fixture.physics.balls()[0].active == 0);
        }
    }

    fixture.physics.set_input(FrameInput{InputBit::space});
    fixture.physics.frame_logic();
    CHECK(!fixture.rules.game_over());
    CHECK(fixture.rules.balls_remaining() == 3);
    CHECK(fixture.rules.score(0) == 0);
    CHECK(fixture.physics.balls()[0].active == 1);
}

TEST_CASE("EP1 rules traces are conditional deterministic and scenario pokes reach scan state") {
    auto scenario = epic::game::parse_scenario(
        "{\"table\":1,\"ball\":{\"x\":100,\"y\":100},\"pokes\":{\"sensor_lockout\":7,"
        "\"sensor_cooldown\":9,\"extra_gravity\":13,\"tilted\":true}}");
    Fixture poked;
    epic::game::apply_scenario_pokes(poked.physics, scenario.pokes);
    CHECK(poked.physics.sensor_lockout() == 7);
    CHECK(poked.physics.sensor_cooldown() == 9);
    CHECK(poked.physics.extra_gravity() == 13);
    CHECK(poked.physics.tilted());

    Fixture first(sensor_box(0xfa, 169, 31, 1, 1));
    Fixture second(sensor_box(0xfa, 169, 31, 1, 1));
    first.set_only_ball(BallState{169, 31, 0, 500});
    second.set_only_ball(BallState{169, 31, 0, 500});
    std::vector<std::string> first_records;
    std::vector<std::string> second_records;
    const auto run = [](Fixture& fixture, std::vector<std::string>& records) {
        fixture.physics.run_frame([&](const std::uint64_t frame, const unsigned step,
                                      const epic::game::StepReport& report) {
            records.push_back(epic::game::trace_record(frame, step, fixture.physics, report));
        });
    };
    run(first, first_records);
    run(second, second_records);
    CHECK(first_records == second_records);
    CHECK(first.rules.score(0) == second.rules.score(0));
    CHECK(first_records.size() == 3);
    CHECK(first_records[0].find("\"score\":2050000") != std::string::npos);
    CHECK(first_records[0].find("\"candidates\":1") != std::string::npos);
    CHECK(first_records[0].find("\"dispatched\":1") != std::string::npos);
    CHECK(first_records[0].find("\"score_refreshes\":2") != std::string::npos);
    CHECK(first_records[0].find("epic-physics-game-m3a-v1") != std::string::npos);
}

TEST_CASE("EP1 F2 F3 F4 base drop bank scores lamps objectives and repeat rate") {
    Fixture fixture;
    auto context = hit_drop_target(fixture, 0xf2);
    CHECK(context.lockout == 15);
    CHECK(fixture.rules.score(0) == 10000);
    CHECK(fixture.rules.score_refreshes() == 1);
    CHECK((fixture.rules.player_state(0).drop_targets == std::array<std::uint8_t, 3>{1, 0, 0}));
    const std::vector<RuleEvent> expected_first{
        {RuleEventKind::lamp, "EP1.drop_targets", 29, 2, 0},
        {RuleEventKind::lamp, "EP1.drop_targets", 26, 2, 0},
        {RuleEventKind::score_refresh, "EP1.drop_targets", 10000, 1, 0},
        {RuleEventKind::audio, "EP1.drop_targets", 1, 0, 0},
    };
    CHECK(fixture.rules.take_events() == expected_first);

    context = hit_drop_target(fixture, 0xf2);
    CHECK(context.lockout == 1);
    CHECK(fixture.rules.score(0) == 10000);
    CHECK(fixture.rules.score_refreshes() == 1);
    CHECK(fixture.rules.take_events().empty());

    static_cast<void>(hit_drop_target(fixture, 0xf3));
    CHECK(fixture.rules.score(0) == 20000);
    CHECK(fixture.rules.score_refreshes() == 2);
    static_cast<void>(fixture.rules.take_events());

    context = hit_drop_target(fixture, 0xf4);
    CHECK(context.lockout == 15);
    CHECK(fixture.rules.score(0) == 1020000);
    CHECK(fixture.rules.score_refreshes() == 3);
    CHECK(fixture.rules.player_state(0).target_bank_count == 1);
    CHECK(fixture.rules.player_state(0).req_ai == 8);
    CHECK(fixture.rules.player_state(0).req_activate == 1);
    CHECK((fixture.rules.player_state(0).drop_targets == std::array<std::uint8_t, 3>{0, 0, 0}));
    const std::vector<RuleEvent> expected_completion{
        {RuleEventKind::lamp, "EP1.drop_targets", 31, 2, 0},
        {RuleEventKind::lamp, "EP1.drop_targets", 28, 2, 0},
        {RuleEventKind::lamp, "EP1.drop_targets", 29, 1, 0},
        {RuleEventKind::lamp, "EP1.drop_targets", 26, 3, 0},
        {RuleEventKind::lamp, "EP1.drop_targets", 30, 1, 0},
        {RuleEventKind::lamp, "EP1.drop_targets", 27, 3, 0},
        {RuleEventKind::lamp, "EP1.drop_targets", 31, 1, 0},
        {RuleEventKind::lamp, "EP1.drop_targets", 28, 3, 0},
        {RuleEventKind::audio_sweep, "EP1.drop_targets", 9, 0, 4000},
        {RuleEventKind::score_refresh, "EP1.drop_targets", 1020000, 3, 0},
        {RuleEventKind::audio, "EP1.drop_targets", 1, 0, 0},
    };
    CHECK(fixture.rules.take_events() == expected_completion);

    auto ramp = context_for(fixture, 0xf9, 100, 100);
    CHECK(fixture.rules.dispatch_sensor(ramp)); // The middle shot only records its bit.
    CHECK(fixture.rules.score(0) == 1020000);
    CHECK(fixture.rules.player_state(0).req_ai == (8 | 4));
    CHECK(fixture.rules.player_state(0).req_activate == 1);
    CHECK(fixture.rules.take_events().empty());

    // Colour selects the target, not hit order. The second completion raises
    // the sweep from 4000 to 5000 Hz and brings the total to 2,040,000.
    const constexpr std::array<std::uint8_t, 3> reverse_order{0xf4, 0xf2, 0xf3};
    std::vector<RuleEvent> final_events;
    for (const auto value : reverse_order) {
        static_cast<void>(hit_drop_target(fixture, value));
        final_events = fixture.rules.take_events();
    }
    CHECK(fixture.rules.score(0) == 2040000);
    CHECK(fixture.rules.score_refreshes() == 6);
    CHECK(fixture.rules.player_state(0).target_bank_count == 2);
    CHECK(std::any_of(final_events.begin(), final_events.end(), [](const RuleEvent& event) {
        return event.kind == RuleEventKind::audio_sweep && event.extra == 5000;
    }));

    const constexpr std::array<std::uint8_t, 3> order{0xf2, 0xf3, 0xf4};
    for (unsigned bank = 2; bank < 31; ++bank) {
        for (const auto value : order) {
            static_cast<void>(hit_drop_target(fixture, value));
            final_events = fixture.rules.take_events();
        }
    }
    CHECK(fixture.rules.player_state(0).target_bank_count == 31);
    CHECK(fixture.rules.score(0) == 31U * 1020000U);
    CHECK(fixture.rules.score_refreshes() == 93);
    CHECK(std::any_of(final_events.begin(), final_events.end(), [](const RuleEvent& event) {
        return event.kind == RuleEventKind::audio_sweep && event.extra == 33000;
    }));

    // Exercise the actual 16-bit counter boundary rather than adding a mutable
    // test-only state API. Completion 65,536 wraps the count to zero and the
    // rate back to 3000 Hz; score and refresh totals retain their own widths.
    for (unsigned bank = 31; bank < 65536; ++bank) {
        for (const auto value : order) {
            static_cast<void>(hit_drop_target(fixture, value));
            final_events = fixture.rules.take_events();
        }
    }
    CHECK(fixture.rules.player_state(0).target_bank_count == 0);
    CHECK(fixture.rules.score(0) == static_cast<std::uint32_t>(65536ULL * 1020000ULL));
    CHECK(fixture.rules.score_refreshes() == 196608);
    CHECK(std::any_of(final_events.begin(), final_events.end(), [](const RuleEvent& event) {
        return event.kind == RuleEventKind::audio_sweep && event.extra == 3000;
    }));
}

TEST_CASE("EP1 drop targets persist across balls reset on new game and obey filters") {
    Fixture fixture;
    static_cast<void>(hit_drop_target(fixture, 0xf2));
    fixture.rules.ball_lost(fixture.physics);
    CHECK(fixture.rules.score(0) == 10000);
    CHECK(fixture.rules.player_state(0).drop_targets[0] == 1);
    static_cast<void>(hit_drop_target(fixture, 0xf3));
    static_cast<void>(hit_drop_target(fixture, 0xf4));
    CHECK(fixture.rules.score(0) == 1020000);
    CHECK(fixture.rules.player_state(0).target_bank_count == 1);
    CHECK(fixture.rules.player_state(0).req_ai == 8);
    CHECK(fixture.rules.player_state(0).req_activate == 1);

    fixture.rules.new_game(fixture.physics);
    CHECK(fixture.rules.score(0) == 0);
    CHECK(fixture.rules.player_state(0).target_bank_count == 0);
    CHECK(fixture.rules.player_state(0).req_ai == 0);
    CHECK(fixture.rules.player_state(0).req_activate == 0);
    CHECK((fixture.rules.player_state(0).drop_targets == std::array<std::uint8_t, 3>{0, 0, 0}));

    Fixture completed;
    static_cast<void>(hit_drop_target(completed, 0xf2));
    static_cast<void>(hit_drop_target(completed, 0xf3));
    static_cast<void>(hit_drop_target(completed, 0xf4));
    static_cast<void>(completed.rules.take_events());
    completed.rules.ball_lost(completed.physics);
    CHECK(completed.rules.score(0) == 1020000);
    CHECK(completed.rules.player_state(0).target_bank_count == 1);
    CHECK(completed.rules.player_state(0).req_ai == 8);
    CHECK(completed.rules.player_state(0).req_activate == 1);
    CHECK((completed.rules.player_state(0).drop_targets == std::array<std::uint8_t, 3>{0, 0, 0}));
    static_cast<void>(hit_drop_target(completed, 0xf2));
    CHECK(completed.rules.score(0) == 1030000);
    CHECK(completed.rules.player_state(0).target_bank_count == 1);
    completed.rules.new_game(completed.physics);
    CHECK(completed.rules.score(0) == 0);
    CHECK(completed.rules.player_state(0).target_bank_count == 0);
    CHECK(completed.rules.player_state(0).req_ai == 0);
    CHECK(completed.rules.player_state(0).req_activate == 0);

    Fixture filtered;
    auto layer = context_for(filtered, 0xf2, 49, 214, 1);
    CHECK(!filtered.rules.dispatch_sensor(layer));
    auto tilted = context_for(filtered, 0xf2, 49, 214);
    tilted.tilted = true;
    CHECK(!filtered.rules.dispatch_sensor(tilted));
    CHECK(filtered.rules.score(0) == 0);
    CHECK(filtered.rules.take_events().empty());
}

TEST_CASE("EP1 F2 F3 F4 one-pixel scans dispatch their own target index") {
    const constexpr std::array<std::uint8_t, 3> values{0xf2, 0xf3, 0xf4};
    const constexpr std::array<int, 3> rows{214, 230, 245};
    for (std::size_t index = 0; index < values.size(); ++index) {
        Fixture scanned(sensor_box(values[index], 49, rows[index], 1, 1));
        scanned.set_only_ball(BallState{49, static_cast<std::int16_t>(rows[index]), 0, 500});
        std::array<epic::game::StepReport, 3> reports{};
        std::size_t count = 0;
        scanned.physics.run_frame([&](const std::uint64_t, const unsigned step,
                                      const epic::game::StepReport& report) {
            CHECK(step < reports.size());
            reports[step] = report;
            ++count;
        });
        CHECK(count == reports.size());
        CHECK(scanned.rules.score(0) == 10000);
        CHECK(scanned.rules.score_refreshes() == 1);
        CHECK(scanned.physics.sensor_handled_total() == 1);
        CHECK(scanned.physics.sensor_lockout() == 15);
        CHECK(scanned.rules.player_state(0).drop_targets[index] == 1);
        const auto& events = reports[0].rule_events;
        CHECK(events.size() == 4);
        CHECK(events[0].kind == RuleEventKind::lamp && events[0].value == 29U + index);
        CHECK(events[1].kind == RuleEventKind::lamp && events[1].value == 26U + index);
        CHECK(scanned.rules.take_events().empty());
    }
}

namespace {

using epic::game::SoundPlay;
using SoundAccess = epic::game::Ep1RulesTestAccess;

std::vector<SoundPlay> sound_frame(Fixture& fixture) {
    fixture.rules.frame_counters(fixture.physics);
    return fixture.rules.take_sound_plays();
}

// Frame and sound of the first play at another rate than the queue's 11000 Hz.
std::pair<unsigned, SoundPlay> first_step(Fixture& fixture) {
    for (unsigned frame = 1; frame <= 40; ++frame) {
        for (const auto& play : sound_frame(fixture)) {
            if (play.rate_hz != 11000) {
                return {frame, play};
            }
        }
    }
    return {};
}

} // namespace

TEST_CASE("EP1 handlers start each sweep in the original direction") {
    // Up: +2000 Hz after 8 frames. Down: -1000 Hz after 16.
    {
        Fixture fixture; // cs:2EAC.
        auto context = context_for(fixture, 0xfb, 98, 30);
        CHECK(fixture.rules.dispatch_sensor(context));
        CHECK(first_step(fixture) == std::pair(8U, SoundPlay{13, 0, 18000}));
    }
    {
        Fixture fixture; // cs:2590.
        auto context = right_sink_context(fixture);
        CHECK(fixture.rules.dispatch_sensor(context));
        advance_right_sink(fixture, context, 74);
        CHECK(first_step(fixture) == std::pair(8U, SoundPlay{10, 0, 16000}));
    }
    {
        Fixture fixture; // cs:24B2.
        SoundAccess::set_center_hole_timer(fixture.rules, 46);
        for (unsigned level = 1; level <= 10; ++level) {
            auto context = context_for(fixture, 0xf6, 219, 212);
            CHECK(fixture.rules.dispatch_sensor(context));
            // cs:2440: one-shot sound 7 at 4000 + 1000 * level.
            CHECK(sound_frame(fixture) ==
                  (std::vector<SoundPlay>{{7, 0, static_cast<std::uint16_t>(4000U + level * 1000U)}}));
            SoundAccess::set_center_hole_timer(fixture.rules, 46);
        }
        auto context = context_for(fixture, 0xf6, 219, 212);
        CHECK(fixture.rules.dispatch_sensor(context));
        CHECK(first_step(fixture) == std::pair(8U, SoundPlay{13, 0, 6000}));
    }
    for (const int branch : {0, 1, 2}) {
        Fixture fixture; // cs:293F: ordinary, armed and complete.
        SoundAccess::set_phys_level(fixture.rules, 0, 2);
        SoundAccess::set_phys_armed(fixture.rules, 0, branch == 1 ? 2 : 0);
        SoundAccess::set_phys_complete(fixture.rules, 0, branch == 2 ? 1 : 0);
        SoundAccess::set_right_hole_timer(fixture.rules, 46);
        auto context = context_for(fixture, 0xf8, 246, 229, 1);
        CHECK(fixture.rules.dispatch_sensor(context));
        CHECK(first_step(fixture) == std::pair(16U, SoundPlay{7, 0, 8000}));
    }
    {
        Fixture fixture; // cs:2126, third completed bank: 6000 Hz.
        SoundAccess::set_target_bank_count(fixture.rules, 0, 2);
        SoundAccess::set_drop_targets(fixture.rules, 0, {0, 1, 1});
        static_cast<void>(hit_drop_target(fixture, 0xf2));
        CHECK(first_step(fixture) == std::pair(16U, SoundPlay{9, 0, 5000}));
    }
}

TEST_CASE("EP1 flippers plunger fast walls and ball start are audible but untraced") {
    Fixture fixture;
    fixture.set_only_ball(BallState{205, 100});
    auto& groups = fixture.data.flipper_groups;
    CHECK(groups.size() == 1 && groups[0].left);
    fixture.physics.set_flipper_angle(0, 9);
    fixture.physics.set_input(epic::game::FrameInput(epic::game::InputBit::left));
    fixture.physics.flipper_update();
    CHECK(sound_frame(fixture) == (std::vector<SoundPlay>{{4, 1, 11000}}));
    fixture.physics.flipper_update(); // Already moving: silent.
    CHECK(sound_frame(fixture).empty());
    fixture.physics.set_flipper_angle(0, 9);
    fixture.physics.set_tilted(true);
    fixture.physics.flipper_update();
    CHECK(sound_frame(fixture).empty());
    fixture.physics.set_tilted(false);
    fixture.rules.flipper_leaves_rest(false);
    CHECK(sound_frame(fixture) == (std::vector<SoundPlay>{{4, 15, 11000}}));

    const auto after = [&](const unsigned frames) {
        std::vector<SoundPlay> plays;
        for (unsigned frame = 0; frame < frames; ++frame) {
            const auto next = sound_frame(fixture);
            plays.insert(plays.end(), next.begin(), next.end());
        }
        return plays;
    };
    fixture.rules.plunger_released(fixture.physics);
    CHECK(after(5) == (std::vector<SoundPlay>{{6, 15, 11000}}));

    fixture.rules.wall_contact(8, -900);
    fixture.rules.wall_contact(10, -900);
    fixture.rules.wall_contact(9, -500);
    fixture.rules.wall_contact(9, 900);
    CHECK(after(5).empty());
    fixture.rules.wall_contact(9, -501);
    fixture.rules.wall_contact(9, -900);
    CHECK(after(5) == (std::vector<SoundPlay>{{3, 10, 11000}})); // Pan 205 / 20.
    fixture.rules.plunger_released(fixture.physics);
    fixture.rules.wall_contact(9, -900); // Never replaces a waiting sound.
    CHECK(after(5) == (std::vector<SoundPlay>{{6, 15, 11000}}));

    fixture.rules.serve_delay(fixture.physics, 2);
    CHECK(after(5) == (std::vector<SoundPlay>{{5, 10, 11000}}));
    fixture.rules.serve_delay(fixture.physics, 1);
    CHECK(first_step(fixture) == std::pair(8U, SoundPlay{15, 10, 7000}));
    CHECK(fixture.rules.take_events().empty());
}

TEST_CASE("EP1 sound plays travel in the step report through a real frame") {
    Fixture fixture;
    fixture.set_only_ball(BallState{100, 100});
    fixture.physics.set_flipper_angle(0, 9);
    fixture.physics.set_input(epic::game::FrameInput(epic::game::InputBit::left));
    std::vector<std::vector<SoundPlay>> frames;
    for (unsigned frame = 0; frame < 3; ++frame) {
        frames.emplace_back();
        fixture.physics.run_frame([&](std::uint64_t, unsigned, const epic::game::StepReport& report) {
            frames.back().insert(frames.back().end(), report.sound_plays.begin(), report.sound_plays.end());
        });
    }
    // Pressed during frame 0's physics steps, heard at the start of frame 1.
    CHECK(frames[0].empty() && frames[1] == (std::vector<SoundPlay>{{4, 1, 11000}}) && frames[2].empty());
}
