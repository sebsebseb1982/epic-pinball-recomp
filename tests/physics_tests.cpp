#include "test_framework.h"
#include "ep1_test_access.h"

#include "engine/physics_data.h"
#include "game/classic_physics.h"
#include "game/json.h"
#include "game/scenario.h"
#include "game/trace.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <limits>
#include <span>
#include <stdexcept>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

namespace {

using epic::engine::PhysicsData;
using epic::engine::WallClass;
using epic::game::BallState;
using epic::game::ClassicPhysics;
using epic::game::FrameInput;
using epic::game::InputBit;

constexpr std::uint8_t wall_index = 200;
constexpr std::uint8_t active_index = 201;
constexpr std::uint8_t flipper_index = 202;
constexpr std::uint8_t occluder_index = 150;

PhysicsData synthetic_data() {
    PhysicsData data;
    data.source_sha256 = "synthetic-not-an-executable";
    data.initial_collision_buffer.assign(epic::engine::physics_playfield_size, 0);
    data.parameters = {16, 18, 7, 3, 6, 1, 5, 2, 4, 5};
    data.integration.x_negative_cap = 4;

    // Made-up rectangular 15x14 perimeter: 12 points on each side. No original
    // table numbers are embedded in this fixture.
    for (std::size_t index = 0; index < epic::engine::physics_probe_count; ++index) {
        const std::size_t side = index / 12U;
        const std::size_t part = index % 12U;
        std::size_t x = 0;
        std::size_t y = 0;
        switch (side) {
            case 0: x = part; y = 0; break;
            case 1: x = 14; y = part; break;
            case 2: x = 14U - part; y = 13; break;
            default: x = 0; y = 13U - part; break;
        }
        data.probe_offsets[index] = static_cast<std::uint16_t>(y * 320U + x);
        data.normals[index].x = static_cast<std::int16_t>(
            side == 1 ? 61 : (side == 3 ? -61 : (part % 2U == 0 ? 2 : -2)));
        data.normals[index].y = static_cast<std::int16_t>(
            side == 0 ? -40 : (side == 2 ? 40 : (part % 2U == 0 ? 1 : -1)));
        if (side == 0) {
            data.pushout[index] = {0, 1};
        } else if (side == 1) {
            data.pushout[index] = {1, 0};
        } else if (side == 2) {
            data.pushout[index] = {0, -1};
        } else {
            data.pushout[index] = {-1, 0};
        }
    }

    data.flipper_kick.fx = {-2, -2, -1, 0, 1, 1, 2, 3, 3, 4};
    data.flipper_kick.fy = {40, 41, 42, 42, 41, 41, 40, 39, 38, 38};
    data.flipper_groups.resize(2);
    data.flipper_groups[0].left = true;
    data.flipper_groups[1].left = false;
    for (auto& group : data.flipper_groups) {
        group.value = flipper_index;
    }
    data.flippers.resize(2);
    for (std::size_t group = 0; group < 2; ++group) {
        data.flippers[group].group = group;
        data.flippers[group].value = flipper_index;
        for (std::size_t angle = 0; angle < 10; ++angle) {
            for (std::size_t pixel = 0; pixel < 6; ++pixel) {
                const std::uint32_t x = static_cast<std::uint32_t>((group == 0 ? 100U : 180U) + angle * 3U + pixel);
                data.flippers[group].outlines[angle].push_back(390U * 320U + x);
            }
        }
    }
    data.flipper_map = {0, 1, 0, 1};
    data.plunger.step = 10;
    data.plunger.maximum = 50;
    data.ball_ball.divisor = 30;
    data.ball.pixels.resize(15U * 14U);
    for (std::size_t index = 0; index < data.ball.pixels.size(); ++index) {
        data.ball.pixels[index] = index % 15U == 0 ? 0 : 9;
    }
    data.wall_classes[0][wall_index] = WallClass::wall;
    data.wall_classes[0][active_index] = WallClass::active;
    data.wall_classes[0][flipper_index] = WallClass::flipper;
    data.wall_classes[1][wall_index + 10U] = WallClass::wall;
    data.occlusion_classes[0][occluder_index] = epic::engine::OcclusionClass::occludes;
    data.occlusion_classes[0][250] = epic::engine::OcclusionClass::sensor_conditional;
    epic::engine::validate_physics_data(data);
    return data;
}

ClassicPhysics synthetic_engine(std::vector<std::uint8_t> buffer = {}) {
    auto data = synthetic_data();
    if (!buffer.empty()) {
        if (buffer.size() != epic::engine::physics_playfield_size) {
            throw std::invalid_argument("bad synthetic buffer size");
        }
        data.initial_collision_buffer = std::move(buffer);
    }
    return ClassicPhysics(std::move(data));
}

PhysicsData explicit_synthetic_data(const int table) {
    auto data = synthetic_data();
    data.table = table;
    data.capabilities = epic::engine::physics_capabilities_for_table(table);
    data.loaded_data = {
        "playfield", "parameters", "integration", "gravity", "timing", "probe_ring", "normals",
        "pushout", "wall_luts", "occlusion_luts", "ball", "flippers", "flipper_contact",
        "flipper_kick", "nudge_impulse", "kicker", "plunger.charge", "plunger.lane",
        "plunger.lane_layer_test", "serve", "drain", "drain.slots", "drain.serve_when_empty",
        "nudge", "nudge.lane", "ball_ball", "ball_slots", "provenance"};
    data.provenance = {"synthetic"};
    data.kicker_path.available = true;
    data.plunger.lane_layer_test = table == 1;
    data.plunger.lane_layer_test_known = true;
    if (table == 8) {
        const auto remove_loaded = [&](const std::string_view field) {
            data.loaded_data.erase(
                std::remove_if(data.loaded_data.begin(), data.loaded_data.end(), [&](const std::string& candidate) {
                    return std::string_view(candidate) == field;
                }),
                data.loaded_data.end());
        };
        for (const std::string_view field : {"plunger.charge", "plunger.lane", "plunger.lane_layer_test",
                                             "serve", "nudge.lane"}) {
            remove_loaded(field);
        }
        data.plunger.kind = epic::engine::PlungerKind::launch_flag;
        data.plunger.charge_available = false;
        data.plunger.lane_available = false;
        data.plunger.lane_layer_test_known = false;
        data.plunger.step = 0;
        data.plunger.maximum = 0;
        data.plunger.charge_variable = 0;
        data.plunger.lane_minimum_x = 0;
        data.plunger.lane_minimum_y = 0;
        data.serve.available = false;
        data.serve.x = 0;
        data.serve.y = 0;
        data.serve.vx = 0;
        data.serve.vy = 0;
        data.serve.delay = 0;
        data.serve.delay_variable = 0;
        data.serve.active_variable = 0;
        data.serve.has_layer_override = false;
        data.serve.layer = 0;
        data.nudge.lane_available = false;
        data.nudge.lane_minimum_x = 0;
        data.nudge.lane_maximum_y = 0;
    }
    if (table == 2) {
        for (const std::string_view field : {"serve.layer", "drain.transfer", "drain.rule_variables",
                                             "kicker.requires_layer0", "kicker.kick_constant_when_y_at_least"}) {
            data.loaded_data.emplace_back(field);
        }
        data.serve.has_layer_override = true;
        data.serve.layer = 1;
        data.serve.skip_ball_lost_fade = true;
        data.drain.transfer.available = true;
        data.drain.transfer.from_slots = {1, 2};
        data.drain.transfer.to_slot = 0;
        data.drain.transfer.has_rule_variable = true;
        data.drain.transfer.rule_variable = 0x0171;
        data.rule_variables = {{0x0171, 1, 0}};
        data.kicker_hit.requires_layer0 = true;
        data.kicker_hit.has_kick_constant_when_y_at_least = true;
        data.kicker_hit.kick_constant_y = 200;
        data.kicker_hit.kick_constant = 6;
    }
    if (table == 7) {
        for (const std::string_view field : {"gravity.slots", "serve.layer"}) {
            data.loaded_data.emplace_back(field);
        }
        data.gravity_slots = 5;
        data.gravity_extra_decay = false;
        data.has_extra_gravity = false;
        data.gravity_terms.clear();
        data.rule_variables.clear();
        data.has_gravity_slot_bonus = false;
        data.integration.collision_y_limit = 384;
        data.drain_y = 399;
        data.drain.slots = 5;
        data.drain.serve_when_empty_present = true;
        data.drain.serve_when_empty = 5;
        data.drain.transfer.available = false;
        data.serve.has_layer_override = true;
        data.serve.layer = 0;
        data.serve.skip_ball_lost_fade = false;
        data.plunger.lane_layer_test = true;
        data.plunger.lane_layer_test_known = true;
        data.plunger.step = 12;
        data.plunger.maximum = 700;
        data.plunger.add_while_equal = true;
    }
    if (table == 13) {
        for (const std::string_view field : {"gravity.slots", "gravity.extra_decay", "gravity.rule_variables",
                                             "flippers.second_row_outlines"}) {
            data.loaded_data.emplace_back(field);
        }
        data.gravity_slots = 3;
        data.gravity_extra_decay = true;
        data.has_extra_gravity = true;
        data.extra_gravity_variable = 0x377d;
        data.extra_gravity_initial = 0;
        data.gravity_terms = {{epic::engine::GravityTermOp::add, 0x377d, 0}};
        data.rule_variables = {{0x377d, 2, 0}};
        data.integration.collision_y_limit = 381;
        data.drain_y = 399;
        data.plunger.step = 20;
        data.plunger.maximum = 800;
        data.plunger.add_while_equal = false;
        data.serve.skip_ball_lost_fade = true;
        for (auto& flipper : data.flippers) {
            flipper.has_second_row = true;
            flipper.second_row = 320;
            for (auto& outline : flipper.outlines) {
                const auto first_row = outline;
                for (const std::uint32_t offset : first_row) {
                    outline.push_back(offset + 320U);
                }
            }
        }
    }
    return data;
}

void clear_balls(ClassicPhysics& engine) {
    for (std::size_t index = 0; index < engine.balls().size(); ++index) {
        engine.set_ball(index, BallState{});
    }
}

void set_only_ball(ClassicPhysics& engine, const BallState& ball) {
    clear_balls(engine);
    engine.set_ball(0, ball);
}

std::tuple<std::int16_t, std::int16_t, bool> integration_step(
    const std::int16_t position, const std::int16_t accumulator, const std::int16_t velocity,
    const int positive_cap = 5, const int negative_cap = 5) {
    std::int16_t p = position;
    std::int16_t a = accumulator;
    const bool negative = ClassicPhysics::integrate_axis(p, a, velocity, positive_cap, negative_cap, 2000, -2000);
    return {p, a, negative};
}

std::uint8_t direction(std::initializer_list<std::uint8_t> hits) {
    return ClassicPhysics::contact_direction(
        std::span<const std::uint8_t>(hits.begin(), hits.size()));
}

std::vector<std::uint8_t> filled_buffer(const std::uint8_t value) {
    return std::vector<std::uint8_t>(epic::engine::physics_playfield_size, value);
}

using IntegrationResult = std::tuple<std::int16_t, std::int16_t, bool>;

void expect_integration(const std::int16_t position, const std::int16_t accumulator,
                        const std::int16_t velocity, const std::int16_t expected_position,
                        const std::int16_t expected_accumulator, const bool expected_negative,
                        const int positive_cap = 5, const int negative_cap = 5) {
    const auto actual = integration_step(position, accumulator, velocity, positive_cap, negative_cap);
    CHECK(actual == IntegrationResult(expected_position, expected_accumulator, expected_negative));
}

} // namespace

TEST_CASE("physics integration positive negative caps and clamps") {
    expect_integration(10, 0, 100, 10, 100, false);
    expect_integration(10, 100, 100, 11, 72, false);
    expect_integration(10, 0, 2000, 15, 1360, false);
    expect_integration(10, 0, 3000, 15, 1360, false);
    expect_integration(10, 0, -129, 9, -1, true);
    expect_integration(10, 0, -3000, 5, -1360, true);
    expect_integration(10, 0, -3000, 6, -1488, true, 4, 4);
    expect_integration(10, 32000, 1000, 5, -1360, true);
}

TEST_CASE("physics explicit signed 16-bit wrap") {
    CHECK(epic::game::wrap_add16(32767, 1) == std::numeric_limits<std::int16_t>::min());
    CHECK(epic::game::wrap_sub16(std::numeric_limits<std::int16_t>::min(), 1) == 32767);
    CHECK(epic::game::wrap_neg16(std::numeric_limits<std::int16_t>::min()) ==
          std::numeric_limits<std::int16_t>::min());
    expect_integration(32767, 0, 128, std::numeric_limits<std::int16_t>::min(), 0, false);
    expect_integration(std::numeric_limits<std::int16_t>::min(), 0, -128, 32767, 0, true);
}

TEST_CASE("physics contact direction wrap and span goldens") {
    CHECK(direction({13}) == 13);
    CHECK(direction({14, 13, 12}) == 13);
    CHECK(direction({15, 14, 13, 12}) == 13);
    CHECK(direction({25, 1}) == 13);
    CHECK(direction({40, 5}) == 46);
    CHECK(direction({47, 20}) == 9);
    CHECK(direction({48, 1}) == 48);
    CHECK(direction({48, 47, 2, 1}) == 48);
    CHECK(direction({48, 30, 1}) == 48);
    CHECK(direction({48, 47, 46, 45, 44, 1}) == 48);
    CHECK_THROWS(direction({}));
    CHECK_THROWS(direction({0}));
    CHECK_THROWS(direction({49}));
}

TEST_CASE("physics reflection reference goldens") {
    const auto floor = ClassicPhysics::reflect(100, 300, 3, -40, 17, 17);
    CHECK(floor.a == -4 && floor.p == 18800 && floor.b == -853 && floor.d == -857);
    CHECK(floor.wx == 21 && floor.e == 64 && floor.wy == -293);
    CHECK(floor.dvx == 24 && floor.dvy == -344 && floor.faults == 0);

    const auto special = ClassicPhysics::reflect(200, -50, -61, 1, 17, 17);
    CHECK(special.e == 0x7ff8 && special.p == -784000 && special.d == -3905);
    CHECK(special.wx == -200 && special.wy == 23 && special.dvx == -235 && special.dvy == 27);

    const auto quirk = ClassicPhysics::reflect(0, 256, 30, 30, 17, 17);
    CHECK(quirk.d == 128 && quirk.wx == -128);
    CHECK(quirk.e == 80 && quirk.wy == -204 && quirk.dvx == -150 && quirk.dvy == -240);

    const auto divisors = ClassicPhysics::reflect(-500, 120, 45, -20, 20, 17);
    CHECK(divisors.a == -144 && divisors.p == 79680 && divisors.b == -28 && divisors.e == 145);
    CHECK(divisors.wx == 463 && divisors.wy == -549 && divisors.dvx == 463 && divisors.dvy == -645);
}

TEST_CASE("physics division truncation and divide faults") {
    CHECK((ClassicPhysics::idiv16(-7, 2) == ClassicPhysics::DivisionResult{-3, false}));
    CHECK((ClassicPhysics::idiv16(7, -2) == ClassicPhysics::DivisionResult{-3, false}));
    CHECK((ClassicPhysics::idiv16(-7, -2) == ClassicPhysics::DivisionResult{3, false}));
    CHECK(!ClassicPhysics::idiv16(65534, 2).fault);
    CHECK(ClassicPhysics::idiv16(65536, 2).fault);
    CHECK(ClassicPhysics::idiv16(5, 0).fault);
    CHECK(ClassicPhysics::idiv16(std::numeric_limits<std::int32_t>::min(), -1).fault);
    CHECK(ClassicPhysics::reflect(30000, 0, -61, 1, 1, 17).faults > 0);
}

TEST_CASE("physics gravity once per frame and collision skip") {
    auto engine = synthetic_engine();
    engine.reset_to_rest();
    set_only_ball(engine, BallState{50, 100});
    engine.run_frame();
    CHECK(engine.step_count() == 3);
    CHECK(engine.balls()[0].vy == 5);
    CHECK(engine.balls()[0].accy == 15);
    engine.run_frame();
    CHECK(engine.balls()[0].vy == 10);
    CHECK(engine.balls()[0].accy == 45);

    auto skipped = synthetic_engine(filled_buffer(wall_index));
    skipped.reset_to_rest();
    set_only_ball(skipped, BallState{50, 0x180});
    skipped.physics_step();
    CHECK(skipped.last_step().probe_calls == 0);
    CHECK(skipped.last_step().responses == 0);
}

TEST_CASE("physics y reset only on upward integration") {
    auto engine = synthetic_engine();
    engine.reset_to_rest();
    set_only_ball(engine, BallState{0, 2, 0, -300});
    engine.physics_step();
    CHECK(engine.balls()[0].x == 1);
    CHECK(engine.balls()[0].y == 3);
    CHECK(engine.balls()[0].vy == 0);
    set_only_ball(engine, BallState{50, -5, 0, 10});
    engine.physics_step();
    CHECK(engine.balls()[0].y == -5);
}

TEST_CASE("physics floor response and bounded push-out") {
    auto buffer = filled_buffer(0);
    for (std::size_t y = 213; y < 260; ++y) {
        for (std::size_t x = 0; x < 320; ++x) {
            buffer[y * 320U + x] = wall_index;
        }
    }
    auto engine = synthetic_engine(std::move(buffer));
    engine.reset_to_rest();
    set_only_ball(engine, BallState{100, 197, 40, 400});
    engine.physics_step();
    CHECK(!engine.last_step().log.empty());
    CHECK(engine.last_step().log.front().first);
    for (std::size_t index = 1; index < engine.last_step().log.size(); ++index) {
        CHECK(!engine.last_step().log[index].first);
    }
    CHECK(engine.last_step().collided);
    CHECK(engine.balls()[0].vy < 400);
    const auto& ball = engine.balls()[0];
    for (const std::uint16_t offset : engine.data().probe_offsets) {
        const std::size_t linear = static_cast<std::size_t>(ball.y) * 320U + ball.x + offset;
        CHECK(linear >= engine.collision_buffer().size() || engine.collision_buffer()[linear] == 0);
    }
}

TEST_CASE("physics push-out loop guard is exactly 10000 by default") {
    auto data = synthetic_data();
    data.initial_collision_buffer = filled_buffer(wall_index);
    for (auto& pushout : data.pushout) {
        pushout = {0, 0};
    }
    ClassicPhysics engine(std::move(data));
    engine.reset_to_rest();
    set_only_ball(engine, BallState{100, 100});
    CHECK(engine.max_response_iterations() == 10000);
    engine.physics_step();
    CHECK(engine.last_step().responses == 10000);
    CHECK(engine.last_step().log.size() == 10000);
    CHECK(engine.last_step().loop_guard_trips == 1);
    CHECK(engine.loop_guard_trips() == 1);
    CHECK_THROWS(engine.set_max_response_iterations(10001));
    CHECK_THROWS(engine.set_max_response_iterations(0));
}

TEST_CASE("physics divide faults reach step and cumulative counters") {
    auto buffer = filled_buffer(0);
    for (std::size_t y = 213; y < 230; ++y) {
        for (std::size_t x = 0; x < 320; ++x) {
            buffer[y * 320U + x] = wall_index;
        }
    }
    auto engine = synthetic_engine(std::move(buffer));
    engine.reset_to_rest();
    auto parameters = engine.parameters();
    parameters[0] = 0;
    engine.set_parameters(parameters);
    set_only_ball(engine, BallState{100, 197, 0, 400});
    engine.physics_step();
    CHECK(engine.last_step().divide_faults >= 1);
    CHECK(engine.divide_faults() >= engine.last_step().divide_faults);
}

TEST_CASE("physics kicker kick and cooldown") {
    auto buffer = filled_buffer(0);
    for (std::size_t y = 213; y < 220; ++y) {
        for (std::size_t x = 0; x < 320; ++x) {
            buffer[y * 320U + x] = active_index;
        }
    }
    auto engine = synthetic_engine(std::move(buffer));
    engine.reset_to_rest();
    set_only_ball(engine, BallState{100, 197, 0, 400});
    engine.physics_step();
    CHECK(!engine.last_step().log.empty());
    const auto first = engine.last_step().log.front();
    CHECK(first.kick == 7);
    const auto& normal = engine.data().normals[first.direction - 1U];
    CHECK(engine.balls()[0].vx == 7 * -normal.x);
    CHECK(engine.balls()[0].vy == 400 + 7 * normal.y);
    CHECK(engine.kicker_cooldown() == 3);
    engine.frame_logic();
    CHECK(engine.kicker_cooldown() == 2);
    engine.set_tilted(true);
    engine.set_kicker_cooldown(0);
    set_only_ball(engine, BallState{100, 197, 0, 400});
    engine.physics_step();
    CHECK(!engine.last_step().log.empty());
    CHECK(engine.last_step().log.front().kick == 0);
}

TEST_CASE("physics flipper angles moving flags and outlines") {
    auto engine = synthetic_engine();
    engine.reset_to_power_on();
    CHECK(engine.flippers()[0].angle == 2);
    for (int step = 1; step <= 7; ++step) {
        engine.flipper_update();
        CHECK(engine.flippers()[0].angle == 2 + step);
        CHECK(!engine.flippers()[0].moving);
    }
    for (const std::uint32_t offset : engine.data().flippers[0].outlines[9]) {
        CHECK(engine.collision_buffer()[offset] == flipper_index);
    }
    for (const std::uint32_t offset : engine.data().flippers[0].outlines[2]) {
        const auto& rest = engine.data().flippers[0].outlines[9];
        if (std::find(rest.begin(), rest.end(), offset) == rest.end()) {
            CHECK(engine.collision_buffer()[offset] == 0x2a);
        }
    }

    engine.set_input(FrameInput{InputBit::left});
    for (int step = 1; step <= 9; ++step) {
        engine.flipper_update();
        CHECK(engine.flippers()[0].angle == 9 - step);
        CHECK(engine.flippers()[0].moving);
        for (const std::uint32_t offset : engine.data().flippers[0].outlines[9 - step]) {
            CHECK(engine.collision_buffer()[offset] == flipper_index);
        }
    }
    engine.flipper_update();
    CHECK(engine.flippers()[0].angle == 0 && !engine.flippers()[0].moving);
    engine.set_input(FrameInput{});
    for (int step = 1; step <= 9; ++step) {
        engine.flipper_update();
        CHECK(engine.flippers()[0].angle == step);
        CHECK(!engine.flippers()[0].moving);
    }
    engine.set_input(FrameInput{InputBit::left});
    engine.run_frame();
    CHECK(engine.flippers()[0].angle == 6);
    engine.set_tilted(true);
    engine.flipper_update();
    CHECK(engine.flippers()[0].angle == 9 && engine.flippers()[1].angle == 9);
    CHECK(!engine.flippers()[0].moving && !engine.flippers()[1].moving);

    const std::array<int, 10> expected{0, 1, 1, 1, 2, 2, 2, 3, 3, 3};
    for (int angle = 0; angle < 10; ++angle) {
        CHECK(ClassicPhysics::sprite_frame(angle, 4) == expected[static_cast<std::size_t>(angle)]);
    }
}

TEST_CASE("physics plunger charge release and lane vx") {
    auto engine = synthetic_engine();
    engine.reset_to_rest();
    set_only_ball(engine, BallState{284, 336, 55, 0});
    engine.set_input(FrameInput{InputBit::plunger});
    for (unsigned frame = 0; frame < 10; ++frame) {
        engine.frame_logic();
    }
    CHECK(engine.plunger_charge() == 60);
    CHECK(engine.balls()[0].vx == 55);
    const std::int16_t old_vy = engine.balls()[0].vy;
    engine.set_input(FrameInput{});
    engine.frame_logic();
    CHECK(engine.balls()[0].vx == 0);
    CHECK(engine.balls()[0].y == 335);
    CHECK(engine.balls()[0].vy == old_vy - 60 + 5);
    CHECK(engine.plunger_charge() == 0);
}

TEST_CASE("physics drain serves and preserves accumulators") {
    auto engine = synthetic_engine();
    engine.reset_to_rest();
    set_only_ball(engine, BallState{150, 399, 10, 10, 5, 6});
    engine.frame_logic();
    CHECK(engine.balls()[0].active == 1);
    CHECK(engine.balls()[0].x == 284 && engine.balls()[0].y == 336);
    CHECK(engine.balls()[0].vx == 0);
    CHECK(engine.balls()[0].accx == 5 && engine.balls()[0].accy == 6);
    CHECK(engine.serve_delay() == 6);
}

TEST_CASE("physics nudge tilt meter and plunger-lane exemption") {
    auto engine = synthetic_engine();
    engine.reset_to_rest();
    set_only_ball(engine, BallState{100, 100});
    engine.set_input(FrameInput{InputBit::nudge_a});
    engine.frame_logic();
    CHECK(engine.nudge_timer() == 9 && engine.tilt_meter() == 34);
    engine.frame_logic();
    CHECK(engine.tilt_meter() == 33);
    for (unsigned index = 0; index < 8; ++index) {
        engine.frame_logic();
    }
    engine.frame_logic();
    CHECK(engine.tilt_meter() > 50);
    for (unsigned index = 0; index < 10; ++index) {
        engine.frame_logic();
    }
    CHECK(engine.tilted());

    auto lane = synthetic_engine();
    lane.reset_to_rest();
    set_only_ball(lane, BallState{284, 336});
    lane.set_input(FrameInput{InputBit::space});
    lane.frame_logic();
    CHECK(lane.plunger_charge() == 10);
    CHECK(lane.nudge_timer() == 0 && lane.tilt_meter() == 0);
}

TEST_CASE("physics occlusion composite uses existing ball template") {
    auto buffer = filled_buffer(0);
    buffer[52U * 320U + 43U] = occluder_index;
    auto engine = synthetic_engine(std::move(buffer));
    engine.reset_to_rest();
    set_only_ball(engine, BallState{40, 50});
    const auto pixels = engine.composited_ball_pixels(0);
    CHECK(pixels[2U * 15U + 3U] == occluder_index);
    CHECK(pixels[0] == 0 && pixels[1] == 9);
}

TEST_CASE("physics limited EP1 ball-ball pairs execute and restore divisors") {
    auto engine = synthetic_engine();
    engine.reset_to_rest();
    clear_balls(engine);
    engine.set_ball(0, BallState{100, 100, 100, 0});
    engine.set_ball(1, BallState{110, 100, -100, 0});
    engine.physics_step();
    CHECK(engine.last_step().ball_ball_responses == 2);
    CHECK(engine.parameters()[0] == 16 && engine.parameters()[1] == 18);
}

TEST_CASE("physics scenario parser inputs params and bounded rejection") {
    const auto scenario = epic::game::parse_scenario(R"json(
        {"table":1,"frames":4,"ball":{"x":100,"y":100,"vx":10,"vy":-20},
         "balls":[{"active":0,"x":1,"y":2}],
         "inputs":[1,{"right":true,"nudgeA":true},4,{"space":1}],
         "params":{"rest_x":20,"gravity":7},"max_response_iterations":99,
         "on_drain":"stop","mode":"physics"}
    )json");
    CHECK(scenario.frames == 4 && scenario.frames_present);
    CHECK(scenario.balls[0].x == 100 && scenario.balls[0].vy == -20);
    CHECK(scenario.balls[1].active == 0 && scenario.ball_present[1]);
    CHECK(scenario.input(0).contains(InputBit::left));
    CHECK(scenario.input(1).contains(InputBit::right));
    CHECK(scenario.input(1).contains(InputBit::nudge_a));
    CHECK(scenario.input(2).contains(InputBit::plunger));
    CHECK(scenario.input(3).contains(InputBit::space));
    CHECK(!scenario.input(4).contains(InputBit::left));
    CHECK(scenario.parameter_overrides[0] == 20 && scenario.parameter_overrides[9] == 7);
    CHECK(scenario.response_limit == 99U);
    CHECK(scenario.drain_mode == epic::game::DrainMode::stop);
    CHECK_THROWS(epic::game::parse_scenario(R"({"ball":{"x":1,"y":2},"unknown":0})"));
    CHECK(epic::game::parse_scenario(R"({"table":2,"ball":{"x":1,"y":2}})").table == 2);
    CHECK(epic::game::parse_scenario(R"({"table":7,"ball":{"x":1,"y":2}})").table == 7);
    CHECK(epic::game::parse_scenario(R"({"table":13,"ball":{"x":1,"y":2}})").table == 13);
    CHECK_THROWS(epic::game::parse_scenario(R"({"table":14,"ball":{"x":1,"y":2}})"));
    CHECK_THROWS(epic::game::parse_scenario(R"({"ball":{"x":1,"y":2},"params":[1,2]})"));
    CHECK_THROWS(epic::game::parse_scenario(R"({"ball":{"x":1,"y":2},"mode":"rules"})"));
    CHECK_THROWS(epic::game::parse_scenario("{"));
}

TEST_CASE("physics repeated runs and JSONL traces are deterministic") {
    auto first = synthetic_engine();
    auto second = synthetic_engine();
    first.reset_to_rest();
    second.reset_to_rest();
    for (auto* engine : {&first, &second}) {
        set_only_ball(*engine, BallState{284, 336, 0, 0});
    }
    std::string first_trace;
    std::string second_trace;
    for (std::uint32_t frame = 0; frame < 12; ++frame) {
        const std::uint8_t bits = frame < 4 ? 4U : (frame < 8 ? 1U : (frame == 8 ? 2U : 8U));
        for (auto* engine : {&first, &second}) {
            engine->set_input(FrameInput{bits});
        }
        first.run_frame([&](const std::uint64_t f, const unsigned step, const epic::game::StepReport& report) {
            first_trace += epic::game::trace_record(f, step, first, report);
        });
        second.run_frame([&](const std::uint64_t f, const unsigned step, const epic::game::StepReport& report) {
            second_trace += epic::game::trace_record(f, step, second, report);
        });
    }
    CHECK(first_trace == second_trace);
    CHECK(first.balls() == second.balls());
    CHECK(first.flippers() == second.flippers());
    CHECK(first.collision_buffer() == second.collision_buffer());
    CHECK(first.step_count() == 36 && second.step_count() == 36);
    CHECK(std::count(first_trace.begin(), first_trace.end(), '\n') == 36);
    std::size_t position = 0;
    unsigned lines = 0;
    while (position < first_trace.size()) {
        const std::size_t end = first_trace.find('\n', position);
        CHECK(end != std::string::npos);
        const auto record = epic::game::json::parse(
            std::string_view(first_trace).substr(position, end - position));
        CHECK(record.find("frame") != nullptr && record.find("step") != nullptr);
        CHECK(record.find("ball") != nullptr && record.find("extra") != nullptr);
        CHECK(record.find("sandbox") != nullptr);
        position = end + 1U;
        ++lines;
    }
    CHECK(lines == 36);
}

TEST_CASE("physics data validation rejects malformed synthetic input") {
    auto data = synthetic_data();
    data.table = 2;
    CHECK_THROWS(epic::engine::validate_physics_data(data));
    data = synthetic_data();
    data.ball.pixels.pop_back();
    CHECK_THROWS(epic::engine::validate_physics_data(data));
    data = synthetic_data();
    data.flippers[0].outlines[0][0] = epic::engine::physics_playfield_size;
    CHECK_THROWS(epic::engine::validate_physics_data(data));
}

TEST_CASE("physics table metadata and common validation cover tables 1 through 13") {
    for (int table = 1; table <= 13; ++table) {
        auto data = explicit_synthetic_data(table);
        const bool sandbox = table == 2 || table == 7 || table == 13;
        const auto expected = table == 1 ? epic::engine::PhysicsValidationLevel::ep1_validated
                                         : (sandbox ? epic::engine::PhysicsValidationLevel::sandbox_validated
                                                    : epic::engine::PhysicsValidationLevel::data_only);
        CHECK(data.capabilities.level == expected);
        CHECK(data.capabilities.validated_table == (table == 1 || sandbox ? table : 0));
        CHECK(std::string_view(epic::engine::physics_validation_level_name(expected)) ==
              (table == 1 ? "ep1_validated" : (sandbox ? "sandbox_validated" : "data_only")));
        if (table != 1) {
            CHECK(!data.capabilities.required_unvalidated_features.empty());
        }
        epic::engine::validate_physics_data(data);
    }
    CHECK_THROWS(epic::engine::physics_capabilities_for_table(0));
    CHECK_THROWS(epic::engine::physics_capabilities_for_table(14));

    const auto ep8 = epic::engine::physics_capabilities_for_table(8);
    CHECK(ep8.unavailable_data.size() == 5);
    for (const auto& limitation : ep8.unavailable_data) {
        CHECK(!limitation.feature.empty() && !limitation.reason.empty());
    }
    const auto ep13 = epic::engine::physics_capabilities_for_table(13);
    const auto has_ep13_feature = [&](const std::string_view feature) {
        return std::any_of(ep13.required_unvalidated_features.begin(),
                           ep13.required_unvalidated_features.end(), [&](const std::string& candidate) {
                               return std::string_view(candidate) == feature;
                           });
    };
    CHECK(has_ep13_feature("sensors.lockout_per_ball"));
    CHECK(has_ep13_feature("sensors.and.table_rules"));
    CHECK(!has_ep13_feature("gravity.slots"));
    CHECK(!has_ep13_feature("gravity.extra_decay"));
    CHECK(!has_ep13_feature("flippers.second_row_outlines"));
    CHECK(has_ep13_feature("flipper_kick.side_and_top_gates"));
    CHECK(has_ep13_feature("flipper_kick.upper_kick"));
    CHECK(has_ep13_feature("flipper_kick.upper_kick.unreachable"));
    CHECK(has_ep13_feature("kicker.kick_override"));
    CHECK(has_ep13_feature("kicker.kick_override.unreachable"));
    CHECK(has_ep13_feature("classic.main_loop.other_effects"));
    CHECK(!ep13.validated_scope.empty());
    const auto ep7 = epic::engine::physics_capabilities_for_table(7);
    CHECK(ep7.level == epic::engine::PhysicsValidationLevel::sandbox_validated);
    CHECK(ep7.validated_table == 7);
    CHECK(std::string_view(ep7.validated_scope) == epic::engine::ep7_flat_wall_scope);
    CHECK(std::any_of(ep7.required_unvalidated_features.begin(), ep7.required_unvalidated_features.end(),
                      [](const std::string& feature) {
                          return feature == "drain.rule_side_effects.50EE_50F0_50F6";
                      }));
}

TEST_CASE("ClassicPhysics refuses data_only with reasons while data inspection remains valid") {
    auto sandbox = explicit_synthetic_data(2);
    epic::engine::validate_physics_data(sandbox);
    ClassicPhysics accepted(sandbox);
    CHECK(accepted.data().capabilities.level == epic::engine::PhysicsValidationLevel::sandbox_validated);
    CHECK(accepted.data().capabilities.validated_table == 2);
    auto ep13 = explicit_synthetic_data(13);
    epic::engine::validate_physics_data(ep13);
    ClassicPhysics accepted_ep13(ep13);
    CHECK(accepted_ep13.data().capabilities.validated_table == 13);
    CHECK(!accepted_ep13.data().capabilities.validated_scope.empty());
    for (const int table : {3, 4, 5, 6, 8, 9, 10, 11, 12}) {
        auto data = explicit_synthetic_data(table);
        epic::engine::validate_physics_data(data);
        CHECK(data.has_loaded_data("playfield"));
        std::string message;
        try {
            static_cast<void>(ClassicPhysics(data));
        } catch (const std::invalid_argument& error) {
            message = error.what();
        }
        CHECK(message.find("data_only") != std::string::npos);
        CHECK(message.find("Required capabilities not validated") != std::string::npos);
        CHECK(message.find(data.capabilities.required_unvalidated_features.front()) != std::string::npos);
        epic::engine::validate_physics_data(data);
    }
}

TEST_CASE("physics keeps one sensor lockout or one per ball, down to the table's last row") {
    class Counter final : public epic::game::RulesRuntime {
    public:
        std::array<unsigned, epic::engine::physics_ball_slot_count> hits{};
        bool dispatch_sensor(epic::game::SensorContext& context) override {
            ++hits[context.ball_index];
            context.lockout = 5;
            return true;
        }
    };
    const auto hits = [](const bool per_ball, const std::uint16_t last_row, const std::int16_t y) {
        auto data = synthetic_data();
        data.sensor_lockout_per_ball = per_ball;
        data.scan_last_row = last_row;
        data.drain_y = 1000;
        for (const std::size_t x : {60U, 120U}) {
            data.initial_collision_buffer[static_cast<std::size_t>(y + 13) * 320U + x + 5U] = 250;
        }
        ClassicPhysics physics(data);
        Counter rules;
        physics.attach_rules(&rules);
        physics.set_ball(0, BallState(60, y));
        physics.set_ball(1, BallState(120, y));
        physics.run_frame();
        return std::pair{rules.hits[0], rules.hits[1]};
    };
    CHECK(hits(false, 0x190, 100) == (std::pair{1U, 0U}));
    CHECK(hits(true, 0x190, 100) == (std::pair{1U, 1U}));
    // The original counts a row ahead: the sensor, on the ball's last row, is its row 114.
    CHECK(hits(true, 114, 100) == (std::pair{1U, 1U}));
    CHECK(hits(true, 113, 100) == (std::pair{0U, 0U}));
}

TEST_CASE("EP1 collision pixel writes are scoped bounded and all-or-nothing") {
    auto engine = synthetic_engine();
    constexpr std::array<std::uint32_t, 3> offsets{0U, 117142U, 127999U};
    engine.write_ep1_collision_pixels(offsets, 1);
    CHECK(engine.collision_buffer()[0] == 1);
    CHECK(engine.collision_buffer()[117142] == 1);
    CHECK(engine.collision_buffer()[127999] == 1);
    CHECK(engine.collision_buffer()[1] == 0 && engine.collision_buffer()[117141] == 0 &&
          engine.collision_buffer()[117143] == 0);

    const auto before = engine.collision_buffer();
    constexpr std::array<std::uint32_t, 2> invalid{
        42U, static_cast<std::uint32_t>(epic::engine::physics_playfield_size)};
    CHECK_THROWS_AS(engine.write_ep1_collision_pixels(invalid, 7), std::out_of_range);
    CHECK(engine.collision_buffer() == before);
    constexpr std::array<std::uint32_t, 65> excessive{};
    CHECK_THROWS_AS(engine.write_ep1_collision_pixels(excessive, 7), std::invalid_argument);
    CHECK(engine.collision_buffer() == before);
    engine.write_ep1_collision_pixels(std::span<const std::uint32_t>{}, 7);
    CHECK(engine.collision_buffer() == before);

    auto data = explicit_synthetic_data(2);
    epic::engine::validate_physics_data(data);
    ClassicPhysics ep2(data);
    constexpr std::array<std::uint32_t, 1> one{0U};
    CHECK_THROWS_AS(ep2.write_ep1_collision_pixels(one, 1), std::invalid_argument);
    CHECK(ep2.collision_buffer() == data.initial_collision_buffer);
}

TEST_CASE("EP1 diverter write plan models the outside byte and refuses atomically") {
    auto engine = synthetic_engine();
    CHECK(engine.ep1_diverter_outside_value() == 0x67);
    engine.write_ep1_collision_pixels(epic::game::ep1_diverter_test_offsets, 0x5a);
    engine.write_ep1_collision_pixels(epic::game::ep1_diverter_test_sentinels, 0x6b);
    epic::game::Ep1RulesTestAccess::set_diverter_outside(engine, 0xa5);

    auto plan = epic::game::Ep1DiverterWritePlan::make(
        engine, epic::game::ep1_diverter_test_offsets,
        epic::game::ep1_diverter_outside_after,
        epic::game::Ep1OutsideWriteTarget::graphics_bit_reverse_e6);
    CHECK(plan.has_value());
    auto expected = engine.collision_buffer();
    for (const auto offset : epic::game::ep1_diverter_test_offsets) {
        expected.at(offset) = 0xc0;
    }
    epic::game::Ep1RulesTestAccess::enable_diverter_journal(engine, true);
    plan->commit(0xc0);
    CHECK(engine.collision_buffer() == expected);
    CHECK(engine.collision_buffer()[epic::game::ep1_diverter_raw_alias_sentinel] == 0x6b);
    CHECK(engine.ep1_diverter_outside_value() == 0xc0);
    CHECK(epic::game::Ep1RulesTestAccess::diverter_journal_count(engine) == 15U);
    std::vector<epic::game::Ep1DiverterJournalEntry> expected_journal;
    for (std::size_t index = 0; index < epic::game::ep1_diverter_test_offsets.size(); ++index) {
        if (index == epic::game::ep1_diverter_outside_after) {
            expected_journal.push_back({epic::game::ep1_diverter_outside_linear_key, true});
        }
        expected_journal.push_back({epic::game::ep1_diverter_test_offsets[index], false});
    }
    CHECK(epic::game::Ep1RulesTestAccess::diverter_journal(engine) == expected_journal);
    CHECK(epic::game::Ep1DiverterWritePlan::outside_half == epic::game::ep1_diverter_outside_half);
    CHECK(epic::game::Ep1DiverterWritePlan::outside_raw_offset == epic::game::ep1_diverter_outside_raw);
    CHECK(epic::game::Ep1DiverterWritePlan::outside_linear_key ==
          epic::game::ep1_diverter_outside_linear_key);

    const auto before = engine.collision_buffer();
    auto invalid_offsets = epic::game::ep1_diverter_test_offsets;
    invalid_offsets.back() = epic::engine::physics_playfield_size;
    CHECK(!epic::game::Ep1DiverterWritePlan::make(
               engine, invalid_offsets, epic::game::ep1_diverter_outside_after,
               epic::game::Ep1OutsideWriteTarget::graphics_bit_reverse_e6)
               .has_value());
    CHECK(!epic::game::Ep1DiverterWritePlan::make(
               engine, epic::game::ep1_diverter_test_offsets, 15U,
               epic::game::Ep1OutsideWriteTarget::graphics_bit_reverse_e6)
               .has_value());
    CHECK(!epic::game::Ep1DiverterWritePlan::make(
               engine, epic::game::ep1_diverter_test_offsets,
               epic::game::ep1_diverter_outside_after,
               epic::game::Ep1OutsideWriteTarget::unavailable)
               .has_value());
    CHECK(!epic::game::Ep1DiverterWritePlan::make(
               engine,
               std::span<const std::uint32_t>(epic::game::ep1_diverter_test_offsets).first(13),
               epic::game::ep1_diverter_outside_after,
               epic::game::Ep1OutsideWriteTarget::graphics_bit_reverse_e6)
               .has_value());
    auto invalid_target_plan = epic::game::Ep1DiverterWritePlan::make(
        engine, epic::game::ep1_diverter_test_offsets,
        epic::game::ep1_diverter_outside_after,
        static_cast<epic::game::Ep1OutsideWriteTarget>(0xffU));
    CHECK(!invalid_target_plan.has_value());
    if (invalid_target_plan.has_value()) {
        invalid_target_plan->commit(0x5a);
    }
    CHECK(engine.collision_buffer() == before && engine.ep1_diverter_outside_value() == 0xc0);

    auto data = explicit_synthetic_data(2);
    epic::engine::validate_physics_data(data);
    ClassicPhysics ep2(data);
    CHECK(!epic::game::Ep1DiverterWritePlan::make(
               ep2, epic::game::ep1_diverter_test_offsets,
               epic::game::ep1_diverter_outside_after,
               epic::game::Ep1OutsideWriteTarget::graphics_bit_reverse_e6)
               .has_value());

    const auto initial_buffer = engine.data().initial_collision_buffer;
    engine.reset_to_power_on();
    CHECK(engine.collision_buffer() == initial_buffer);
    CHECK(engine.ep1_diverter_outside_value() == 0xc0);
}

TEST_CASE("EP7 flat-wall scope requires explicit opt-in and provenance markers") {
    auto data = explicit_synthetic_data(7);
    epic::engine::validate_physics_data(data);
    CHECK(data.capabilities.level == epic::engine::PhysicsValidationLevel::sandbox_validated);
    CHECK(data.capabilities.validated_table == 7);
    CHECK(std::string_view(data.capabilities.validated_scope) == epic::engine::ep7_flat_wall_scope);
    std::string refusal;
    try {
        static_cast<void>(ClassicPhysics(data));
    } catch (const std::invalid_argument& error) {
        refusal = error.what();
    }
    CHECK(refusal.find("flat_wall_only") != std::string::npos);
    ClassicPhysics accepted(data, ClassicPhysics::ExecutionScope::flat_wall_only);
    CHECK(accepted.execution_scope() == ClassicPhysics::ExecutionScope::flat_wall_only);
    for (const int table : {1, 2, 3, 8, 12, 13}) {
        CHECK_THROWS(static_cast<void>(ClassicPhysics(
            explicit_synthetic_data(table), ClassicPhysics::ExecutionScope::flat_wall_only)));
    }

    auto missing = data;
    missing.loaded_data.erase(
        std::remove(missing.loaded_data.begin(), missing.loaded_data.end(), "gravity.slots"),
        missing.loaded_data.end());
    CHECK(missing.gravity_slots == 5);
    CHECK_THROWS(epic::engine::validate_physics_data(missing));
    auto legacy = data;
    legacy.loaded_data.clear();
    legacy.provenance.clear();
    CHECK_THROWS(epic::engine::validate_physics_data(legacy));
    CHECK_THROWS(static_cast<void>(ClassicPhysics(
        legacy, ClassicPhysics::ExecutionScope::flat_wall_only)));
    auto invalid = data;
    invalid.gravity_extra_decay = true;
    CHECK_THROWS(epic::engine::validate_physics_data(invalid));
    invalid = data;
    invalid.rule_variables = {{0x50ee, 1, 0}};
    CHECK_THROWS(epic::engine::validate_physics_data(invalid));
    invalid = data;
    invalid.drain.transfer.available = true;
    CHECK_THROWS(epic::engine::validate_physics_data(invalid));
    invalid = data;
    invalid.capabilities.validated_scope.clear();
    CHECK_THROWS(epic::engine::validate_physics_data(invalid));
}

TEST_CASE("EP7 flat-wall runtime refuses out-of-scope state and emits scoped traces") {
    auto data = explicit_synthetic_data(7);
    ClassicPhysics engine(data, ClassicPhysics::ExecutionScope::flat_wall_only);
    engine.reset_to_rest();
    engine.set_serve_on_empty(false);
    set_only_ball(engine, BallState{90, 76, -300, 0});
    std::vector<std::string> records;
    for (unsigned frame = 0; frame < 2; ++frame) {
        engine.run_frame([&](const std::uint64_t current, const unsigned step,
                             const epic::game::StepReport& report) {
            records.push_back(epic::game::trace_record(current, step, engine, report));
        });
    }
    CHECK(records.size() == 6);
    for (const auto& record : records) {
        CHECK(record.find("\"table\":7") != std::string::npos);
        CHECK(record.find("\"validated_table\":7") != std::string::npos);
        CHECK(record.find("\"scope\":\"EP7 M2f headless flat-wall-only") != std::string::npos);
        CHECK(record.find("rule_vars") == std::string::npos);
    }
    CHECK(engine.divide_faults() == 0 && engine.loop_guard_trips() == 0);
    for (const auto& group : engine.flippers()) {
        CHECK(group.angle == 9);
    }

    CHECK_THROWS(engine.serve_ball());
    const auto buffer_before_flipper_call = engine.collision_buffer();
    engine.set_input(FrameInput{InputBit::left});
    CHECK_THROWS(engine.flipper_update());
    CHECK(engine.collision_buffer() == buffer_before_flipper_call);
    CHECK_THROWS(engine.frame_logic());
    engine.set_input(FrameInput{});
    engine.set_ball(1, BallState{100, 100});
    CHECK_THROWS(engine.physics_step());
    engine.set_ball(1, BallState{});
    set_only_ball(engine, BallState{284, 336, -300, 0});
    CHECK_THROWS(engine.frame_logic());
    set_only_ball(engine, BallState{90, 76, -300, 0});
    CHECK_THROWS(engine.set_serve_on_empty(true));
    auto changed_parameters = engine.parameters();
    ++changed_parameters[0];
    CHECK_THROWS(engine.set_parameters(changed_parameters));
    CHECK_THROWS(engine.set_max_response_iterations(99));
    CHECK_THROWS(engine.set_flipper_angle(0, 0));
    CHECK_THROWS(engine.set_extra_gravity(1));
    engine.set_tilted(true);
    CHECK_THROWS(engine.frame_logic());
    engine.set_tilted(false);
    epic::game::RulesRuntime rules;
    CHECK_THROWS(engine.attach_rules(&rules));
    for (const std::uint16_t address : std::array<std::uint16_t, 3>{0x50ee, 0x50f0, 0x50f6}) {
        CHECK_THROWS(engine.set_rule_variable(address, 1));
    }
    CHECK(engine.rule_variables().empty());
}

TEST_CASE("EP7 flat-wall drain stop is clean at every step phase") {
    for (const auto& [start_y, expected_records] : std::array<std::pair<int, std::size_t>, 5>{{
             {398, 1U}, {393, 2U}, {388, 3U}, {399, 0U}, {-1, 0U}}}) {
        auto data = explicit_synthetic_data(7);
        ClassicPhysics engine(data, ClassicPhysics::ExecutionScope::flat_wall_only);
        engine.reset_to_rest();
        engine.set_serve_on_empty(false);
        set_only_ball(engine, BallState{90, static_cast<std::int16_t>(start_y), -300, 500});
        std::vector<std::string> records;
        engine.run_frame([&](const std::uint64_t frame, const unsigned step,
                             const epic::game::StepReport& report) {
            records.push_back(epic::game::trace_record(frame, step, engine, report));
        });
        CHECK(engine.flat_wall_drained());
        CHECK(records.size() == expected_records);
        CHECK(engine.frame_count() == (expected_records == 0U ? 0U : 1U));
        CHECK(engine.divide_faults() == 0 && engine.loop_guard_trips() == 0);
    }
}

TEST_CASE("EP7 flat-wall probe refuses active conditional and flipper classes") {
    for (const std::uint8_t value : {active_index, flipper_index, static_cast<std::uint8_t>(203)}) {
        auto data = explicit_synthetic_data(7);
        if (value == 203) {
            data.wall_classes[0][value] = WallClass::wall_conditional;
        }
        std::fill(data.initial_collision_buffer.begin(), data.initial_collision_buffer.end(), value);
        ClassicPhysics engine(data, ClassicPhysics::ExecutionScope::flat_wall_only);
        engine.reset_to_rest();
        engine.set_serve_on_empty(false);
        set_only_ball(engine, BallState{90, 76, -300, 0});
        CHECK_THROWS(engine.physics_step());
    }
}

TEST_CASE("physics unavailable fields cannot retain EP1 fallback values") {
    auto data = synthetic_data();
    data.table = 8;
    data.capabilities.level = epic::engine::PhysicsValidationLevel::data_only;
    data.capabilities.unavailable_data = {{"serve", "synthetic unavailable serve"}};
    data.loaded_data = {"playfield"};
    data.serve.available = false;
    data.serve.x = 0;
    data.serve.y = 0;
    data.serve.vx = 0;
    data.serve.vy = 0;
    data.serve.delay = 0;
    data.serve.delay_variable = 0;
    data.serve.active_variable = 0;
    data.serve.has_layer_override = false;
    epic::engine::validate_physics_data(data);
    data.serve.x = 1;
    CHECK_THROWS(epic::engine::validate_physics_data(data));

    data = synthetic_data();
    data.table = 0;
    CHECK_THROWS(epic::engine::validate_physics_data(data));
    data.table = 14;
    CHECK_THROWS(epic::engine::validate_physics_data(data));
}
