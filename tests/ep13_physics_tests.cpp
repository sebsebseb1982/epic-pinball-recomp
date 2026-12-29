#include "test_framework.h"

#include "engine/physics_data.h"
#include "game/classic_physics.h"
#include "game/scenario.h"
#include "game/trace.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <set>
#include <string>
#include <vector>

namespace {

using epic::engine::GravityTermOp;
using epic::engine::PhysicsData;
using epic::engine::WallClass;
using epic::game::BallState;
using epic::game::ClassicPhysics;
using epic::game::FrameInput;
using epic::game::InputBit;

constexpr std::uint16_t extra_address = 0x377d;
constexpr std::uint16_t subtract_address = 0x377f;
constexpr std::uint8_t wall_color = 200;
constexpr std::uint8_t flipper_color = 202;
constexpr std::uint8_t erase_color = 0x2a;
constexpr std::uint8_t sentinel_color = 0x11;

PhysicsData ep13_synthetic_data() {
    PhysicsData data;
    data.table = 13;
    data.capabilities = epic::engine::physics_capabilities_for_table(13);
    data.source_sha256 = "synthetic-ep13-limited-sandbox-not-an-executable";
    data.initial_collision_buffer.assign(epic::engine::physics_playfield_size, 0);
    data.parameters = {17, 17, 5, 2, 2, 2, 2, 3, 3, 4};
    data.integration.x_positive_cap = 4;
    data.integration.x_negative_cap = 4;
    data.integration.y_positive_cap = 5;
    data.integration.y_negative_cap = 5;
    data.integration.collision_y_limit = 381;

    data.gravity_cutoff = 320;
    data.gravity_slots = 3;
    data.gravity_extra_decay = true;
    data.has_extra_gravity = true;
    data.extra_gravity_variable = extra_address;
    data.extra_gravity_initial = 0;
    data.gravity_terms = {
        {GravityTermOp::add, extra_address, 0},
        {GravityTermOp::subtract, subtract_address, 0},
    };
    data.rule_variables = {{extra_address, 2, 0}, {subtract_address, 2, 0}};

    data.drain_y = 399;
    data.drain.slots = 5;
    data.drain.serve_when_empty = 5;
    data.drain.serve_when_empty_present = true;
    data.serve.x = 284;
    data.serve.y = 336;
    data.serve.delay = 7;
    data.serve.skip_ball_lost_fade = true;
    data.plunger.step = 20;
    data.plunger.maximum = 800;
    data.plunger.add_while_equal = false; // jae: charge < maximum before the add.
    data.plunger.lane_minimum_x = 280;
    data.plunger.lane_minimum_y = 220;
    data.plunger.lane_layer_test = true;
    data.plunger.lane_layer_test_known = true;

    data.flipper_groups.resize(2);
    data.flipper_groups[0].left = true;
    data.flipper_groups[1].left = false;
    for (auto& group : data.flipper_groups) {
        group.value = flipper_color;
        group.rest_angle = 9;
        group.initial_angle = 2;
        group.initial_drawn = 2;
    }
    data.flippers.resize(2);
    for (std::size_t group = 0; group < data.flippers.size(); ++group) {
        auto& flipper = data.flippers[group];
        flipper.group = group;
        flipper.value = flipper_color;
        flipper.has_second_row = true;
        flipper.second_row = 320;
        for (std::size_t angle = 0; angle < flipper.outlines.size(); ++angle) {
            const std::uint32_t base = 350U * 320U + static_cast<std::uint32_t>(40U + group * 120U + angle);
            flipper.outlines[angle] = {base, base + 320U, base + 1U, base + 321U, base + 2U, base + 322U};
        }
    }
    data.flipper_map = {0, 1, 0, 1};
    data.flipper_erase_value = erase_color;

    data.probe_offsets.fill(0);
    data.normals.fill({61, 1});
    data.pushout.fill({0, 0});
    data.wall_classes[0][wall_color] = WallClass::wall;
    data.wall_classes[0][flipper_color] = WallClass::flipper;
    data.kicker_path.available = true;
    data.ball.width = 15;
    data.ball.height = 14;
    data.ball.pixels.assign(15U * 14U, 9);
    data.ball_ball.divisor = 35;
    epic::engine::validate_physics_data(data);
    return data;
}

void clear_balls(ClassicPhysics& physics) {
    for (std::size_t index = 0; index < physics.balls().size(); ++index) {
        physics.set_ball(index, BallState{});
    }
}

void set_only_ball(ClassicPhysics& physics, const BallState& ball) {
    clear_balls(physics);
    physics.set_ball(0, ball);
}

void disable_gravity(ClassicPhysics& physics) {
    auto parameters = physics.parameters();
    parameters[9] = 0;
    physics.set_parameters(parameters);
}

bool has_feature(const epic::engine::PhysicsCapabilities& capabilities, const std::string_view feature) {
    return std::any_of(capabilities.required_unvalidated_features.begin(),
                       capabilities.required_unvalidated_features.end(), [&](const std::string& candidate) {
                           return candidate == feature;
                       });
}

} // namespace

TEST_CASE("EP13 gravity is limited to slots 0..2 without limiting integration or probes") {
    ClassicPhysics physics(ep13_synthetic_data());
    clear_balls(physics);
    for (std::size_t index = 0; index < physics.balls().size(); ++index) {
        physics.set_ball(index, BallState{static_cast<std::int16_t>(50 + index * 20), 100});
    }
    physics.frame_logic();
    for (std::size_t index = 0; index < physics.balls().size(); ++index) {
        CHECK(physics.balls()[index].vy == (index < 3 ? 4 : 0));
    }

    // A separate step proves that the three-slot gravity loop did not narrow the
    // five-slot integration/collision loops. Empty pixels still call one probe
    // per active slot; every slot moves by one pixel with velocity 128.
    for (std::size_t index = 0; index < physics.balls().size(); ++index) {
        physics.set_ball(index, BallState{static_cast<std::int16_t>(50 + index * 20), 100, 128, 128});
    }
    physics.physics_step();
    CHECK(physics.last_step().probe_calls == 5);
    for (std::size_t index = 0; index < physics.balls().size(); ++index) {
        CHECK(physics.balls()[index].x == static_cast<std::int16_t>(51 + index * 20));
        CHECK(physics.balls()[index].y == 101);
    }
}

TEST_CASE("EP13 scenario rule_vars drive ordered add sub terms and once-per-frame decay") {
    const auto scenario = epic::game::parse_scenario(R"json(
        {"table":13,"frames":1,"ball":{"x":91,"y":324},
         "pokes":{"rule_vars":{"0x377d":2,"0x377f":3}}}
    )json");
    ClassicPhysics physics(ep13_synthetic_data());
    set_only_ball(physics, BallState{91, 324});
    epic::game::apply_scenario_pokes(physics, scenario.pokes);

    // Decay is before gravity and happens once per frame, not in each of the
    // three steps: extra 2->1, then vy = 0 + (4+1) - 3 = 2.
    physics.run_frame();
    CHECK(physics.step_count() == 3);
    CHECK(physics.balls()[0].vy == 2);
    CHECK(physics.extra_gravity() == 1);
    CHECK(physics.rule_variable(extra_address) == 1);
    CHECK(physics.rule_variable(subtract_address) == 3);

    physics.frame_logic(); // extra 1->0: vy = 2 + 4 - 3 = 3.
    CHECK(physics.balls()[0].vy == 3);
    CHECK(physics.extra_gravity() == 0);
    CHECK(physics.rule_variable(extra_address) == 0);
    physics.frame_logic(); // Zero stays zero: vy = 3 + 4 - 3 = 4.
    CHECK(physics.balls()[0].vy == 4);
    CHECK(physics.rule_variable(subtract_address) == 3);
}

TEST_CASE("EP13 gravity terms and extra decay use wrapping signed 16-bit arithmetic") {
    auto addition_data = ep13_synthetic_data();
    addition_data.gravity_terms.resize(1); // Only the extra add term.
    addition_data.parameters[9] = 0;
    addition_data.gravity_cutoff = std::numeric_limits<std::int16_t>::max();
    ClassicPhysics addition(std::move(addition_data));
    set_only_ball(addition, BallState{91, 324, 0, 1});
    addition.set_rule_variable(extra_address, 0x8000); // INT16_MIN.
    addition.frame_logic();
    // INT16_MIN-1 wraps to INT16_MAX before gravity; 1+INT16_MAX wraps to MIN.
    CHECK(addition.extra_gravity() == std::numeric_limits<std::int16_t>::max());
    CHECK(addition.rule_variable(extra_address) == 0x7fff);
    CHECK(addition.balls()[0].vy == std::numeric_limits<std::int16_t>::min());

    auto subtraction_data = ep13_synthetic_data();
    subtraction_data.parameters[9] = 0;
    subtraction_data.gravity_cutoff = std::numeric_limits<std::int16_t>::max();
    ClassicPhysics subtraction(std::move(subtraction_data));
    set_only_ball(subtraction, BallState{91, 324, 0, std::numeric_limits<std::int16_t>::max()});
    subtraction.set_rule_variable(extra_address, 0);
    subtraction.set_rule_variable(subtract_address, 0xffff); // Signed -1.
    subtraction.frame_logic();
    // INT16_MAX-(-1) wraps to INT16_MIN; the auxiliary word itself is unchanged.
    CHECK(subtraction.balls()[0].vy == std::numeric_limits<std::int16_t>::min());
    CHECK(subtraction.rule_variable(subtract_address) == 0xffff);
}

TEST_CASE("EP13 plunger reaches exactly 800 with jae and releases in the lane") {
    ClassicPhysics physics(ep13_synthetic_data());
    disable_gravity(physics);
    set_only_ball(physics, BallState{284, 336, 55, 0});
    physics.set_input(FrameInput{InputBit::plunger});
    for (unsigned frame = 0; frame < 40; ++frame) {
        physics.frame_logic();
    }
    CHECK(physics.plunger_charge() == 800);
    for (unsigned frame = 0; frame < 5; ++frame) {
        physics.frame_logic();
        CHECK(physics.plunger_charge() == 800);
    }
    physics.set_input(FrameInput{});
    physics.frame_logic();
    CHECK(physics.plunger_charge() == 0);
    CHECK(physics.balls()[0].vx == 0);
    CHECK(physics.balls()[0].vy == -800);
    CHECK(physics.balls()[0].y == 335);

    const auto charge_at = [](BallState ball) {
        ClassicPhysics lane(ep13_synthetic_data());
        disable_gravity(lane);
        lane.set_serve_on_empty(false);
        set_only_ball(lane, ball);
        lane.set_input(FrameInput{InputBit::plunger});
        lane.frame_logic();
        return lane.plunger_charge();
    };
    CHECK(charge_at(BallState{279, 336}) == 0);
    CHECK(charge_at(BallState{280, 219}) == 0);
    CHECK(charge_at(BallState{280, 220}) == 20);
    CHECK(charge_at(BallState{284, 336, 0, 0, 0, 0, 1}) == 0);
    BallState inactive{284, 336};
    inactive.active = 0;
    CHECK(charge_at(inactive) == 0);
}

TEST_CASE("EP1 and EP2 plunger saturation remains 708") {
    for (const int table : {1, 2}) {
        auto data = ep13_synthetic_data();
        data.table = table;
        data.capabilities = epic::engine::physics_capabilities_for_table(table);
        data.gravity_slots = 5;
        data.gravity_terms.clear();
        data.rule_variables.clear();
        data.has_extra_gravity = false;
        data.extra_gravity_variable = 0;
        data.gravity_extra_decay = table == 1;
        data.integration.collision_y_limit = 384;
        data.plunger.step = 12;
        data.plunger.maximum = 700;
        data.plunger.add_while_equal = true;
        data.plunger.lane_layer_test = table == 1;
        ClassicPhysics physics(std::move(data));
        disable_gravity(physics);
        set_only_ball(physics, BallState{284, 336});
        physics.set_input(FrameInput{InputBit::plunger});
        for (unsigned frame = 0; frame < 60; ++frame) {
            physics.frame_logic();
        }
        CHECK(physics.plunger_charge() == 708);
    }
}

TEST_CASE("EP13 collision 380 381 and drain 398 399 boundaries are exact") {
    const auto collision_at = [](const std::int16_t y) {
        auto data = ep13_synthetic_data();
        std::fill(data.initial_collision_buffer.begin(), data.initial_collision_buffer.end(), wall_color);
        ClassicPhysics physics(std::move(data));
        physics.set_max_response_iterations(1);
        set_only_ball(physics, BallState{100, y});
        physics.physics_step();
        return std::pair<std::uint32_t, std::uint32_t>{physics.last_step().probe_calls,
                                                       physics.last_step().responses};
    };
    const auto at380 = collision_at(380);
    const auto at381 = collision_at(381);
    const auto at399 = collision_at(399);
    CHECK(at380.first == 1 && at380.second == 1);
    CHECK(at381.first == 0 && at381.second == 0);
    CHECK(at399.first == 0 && at399.second == 0);

    ClassicPhysics drain(ep13_synthetic_data());
    disable_gravity(drain);
    drain.set_serve_on_empty(false);
    set_only_ball(drain, BallState{100, 398});
    drain.frame_logic();
    CHECK(drain.balls()[0].active == 1);
    drain.set_ball(0, BallState{100, 399});
    drain.frame_logic();
    CHECK(drain.balls()[0].active == 0);

    clear_balls(drain);
    for (std::size_t index = 0; index < drain.balls().size(); ++index) {
        drain.set_ball(index, BallState{static_cast<std::int16_t>(100 + index * 20), 399});
    }
    drain.frame_logic();
    for (const auto& ball : drain.balls()) {
        CHECK(ball.active == 0); // All five slots, not only gravity slots 0..2.
    }
    drain.set_serve_on_empty(true);
    drain.frame_logic();
    CHECK(drain.balls()[0].active == 1);
    CHECK(drain.balls()[0].x == 284 && drain.balls()[0].y == 336);
    for (std::size_t index = 1; index < drain.balls().size(); ++index) {
        CHECK(drain.balls()[index].active == 0);
    }
}

TEST_CASE("EP13 two-row outlines redraw and erase both rows for every angle") {
    for (std::size_t group = 0; group < 2; ++group) {
        for (std::size_t angle = 0; angle < epic::engine::physics_flipper_angle_count; ++angle) {
            auto data = ep13_synthetic_data();
            std::fill(data.initial_collision_buffer.begin(), data.initial_collision_buffer.end(), sentinel_color);
            ClassicPhysics physics(data);
            auto expected = data.initial_collision_buffer;
            const std::size_t old_angle = static_cast<std::size_t>(data.flipper_groups[group].initial_drawn);
            for (const auto& flipper : data.flippers) {
                if (flipper.group != group) {
                    continue;
                }
                for (const auto& outline : flipper.outlines) {
                    CHECK(outline.size() % 2 == 0);
                    const std::set<std::uint32_t> unique(outline.begin(), outline.end());
                    CHECK(unique.size() == outline.size());
                    for (std::size_t index = 0; index < outline.size(); index += 2) {
                        CHECK(outline[index + 1] == outline[index] + 320U);
                        CHECK(outline[index] < expected.size() && outline[index + 1] < expected.size());
                    }
                }
                for (const std::uint32_t offset : flipper.outlines[old_angle]) {
                    expected[offset] = erase_color;
                }
                for (const std::uint32_t offset : flipper.outlines[angle]) {
                    expected[offset] = flipper.value;
                }
            }
            physics.set_flipper_angle(group, static_cast<int>(angle));
            // Whole-buffer equality proves both rows changed and no other byte
            // (including guards around the outline) was written.
            CHECK(physics.collision_buffer() == expected);
        }
    }
}

TEST_CASE("EP13 limited identity traces are deterministic and limitations stay explicit") {
    const auto capabilities = epic::engine::physics_capabilities_for_table(13);
    CHECK(capabilities.level == epic::engine::PhysicsValidationLevel::sandbox_validated);
    CHECK(capabilities.validated_table == 13);
    CHECK(!capabilities.validated_scope.empty());
    CHECK(has_feature(capabilities, "sensors.lockout_per_ball"));
    CHECK(has_feature(capabilities, "sensors.and.table_rules"));
    CHECK(has_feature(capabilities, "flipper_kick.side_and_top_gates"));
    CHECK(has_feature(capabilities, "flipper_kick.upper_kick.unreachable"));
    CHECK(has_feature(capabilities, "kicker.kick_override.unreachable"));
    CHECK(!has_feature(capabilities, "gravity.slots"));
    CHECK(!has_feature(capabilities, "gravity.extra_decay"));
    CHECK(!has_feature(capabilities, "flippers.second_row_outlines"));
    CHECK_THROWS(epic::game::parse_scenario(R"({"table":0,"ball":{"x":1,"y":2}})"));
    CHECK_THROWS(epic::game::parse_scenario(R"({"table":14,"ball":{"x":1,"y":2}})"));
    CHECK(epic::game::parse_scenario(R"({"table":3,"ball":{"x":1,"y":2}})").table == 3);

    const auto scenario = epic::game::parse_scenario(R"json(
        {"table":13,"frames":2,"ball":{"x":91,"y":324},
         "pokes":{"rule_vars":{"0x377d":2,"0x377f":3}}}
    )json");
    ClassicPhysics first(ep13_synthetic_data());
    ClassicPhysics second(ep13_synthetic_data());
    std::string first_trace;
    std::string second_trace;
    for (auto* physics : {&first, &second}) {
        set_only_ball(*physics, BallState{91, 324});
        epic::game::apply_scenario_pokes(*physics, scenario.pokes);
    }
    for (unsigned frame = 0; frame < 2; ++frame) {
        first.run_frame([&](const std::uint64_t current, const unsigned step,
                            const epic::game::StepReport& report) {
            first_trace += epic::game::trace_record(current, step, first, report);
        });
        second.run_frame([&](const std::uint64_t current, const unsigned step,
                             const epic::game::StepReport& report) {
            second_trace += epic::game::trace_record(current, step, second, report);
        });
    }
    CHECK(first_trace == second_trace);
    CHECK(std::count(first_trace.begin(), first_trace.end(), '\n') == 6);
    CHECK(first_trace.find("\"table\":13") != std::string::npos);
    CHECK(first_trace.find("\"validated_table\":13") != std::string::npos);
    CHECK(first_trace.find("\"scope\":\"EP13 limited sandbox:") != std::string::npos);
    CHECK(first_trace.find("\"address\":14205,\"size\":2") != std::string::npos);
}
