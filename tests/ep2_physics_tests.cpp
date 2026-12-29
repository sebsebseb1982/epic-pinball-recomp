#include "test_framework.h"

#include "engine/physics_data.h"
#include "game/classic_physics.h"
#include "game/scenario.h"
#include "game/trace.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace {

using epic::engine::KickerWindow;
using epic::engine::KickerWindowBranch;
using epic::engine::KickerWindowCoord;
using epic::engine::PhysicsData;
using epic::engine::WallClass;
using epic::game::BallState;
using epic::game::ClassicPhysics;
using epic::game::FrameInput;
using epic::game::InputBit;

constexpr std::uint8_t active_color = 207;
constexpr std::uint8_t active_max_color = 208;
constexpr std::uint8_t above_active_max_color = 209;
constexpr std::uint16_t drain_rule_variable = 0x0171;

// Synthetic limits derived from the cited EP2 code path, not an extracted table
// or an oracle file. loaded_data stays empty to use the legacy synthetic fixture
// form; real-loader provenance and required fields are tested separately.
PhysicsData ep2_synthetic_data() {
    PhysicsData data;
    data.table = 2;
    data.capabilities = epic::engine::physics_capabilities_for_table(2);
    data.source_sha256 = "synthetic-ep2-sandbox-not-an-executable";
    data.initial_collision_buffer.assign(epic::engine::physics_playfield_size, 0);
    data.parameters = {17, 17, 3, 4, 5, 2, 4, 3, 3, 4};
    data.integration.x_positive_cap = 4;
    data.integration.x_negative_cap = 4;
    data.integration.y_positive_cap = 4;
    data.integration.y_negative_cap = 4;
    data.integration.collision_y_limit = 384;
    data.drain_y = 399;
    data.drain.slots = 5;
    data.drain.serve_when_empty = 5;
    data.drain.serve_when_empty_present = true;
    data.drain.clear_layer_on_drain = false;
    data.drain.transfer.available = true;
    data.drain.transfer.from_slots = {1, 2};
    data.drain.transfer.to_slot = 0;
    data.drain.transfer.copy_x = true;
    data.drain.transfer.copy_y = true;
    data.drain.transfer.copy_vx = true;
    data.drain.transfer.copy_vy = true;
    data.drain.transfer.source_active_after = 0;
    data.drain.transfer.has_rule_variable = true;
    data.drain.transfer.rule_variable = drain_rule_variable;
    data.rule_variables = {{drain_rule_variable, 1, 0}};

    data.serve.x = 284;
    data.serve.y = 338;
    data.serve.delay = 7;
    data.serve.has_layer_override = true;
    data.serve.layer = 1;
    data.serve.skip_ball_lost_fade = true;
    data.plunger.step = 12;
    data.plunger.maximum = 700;
    data.plunger.lane_minimum_x = 280;
    data.plunger.lane_minimum_y = 220;
    data.plunger.lane_layer_test = false;
    data.plunger.lane_layer_test_known = true;
    data.initial_balls[0].active = 1;
    data.initial_balls[0].x = 284;
    data.initial_balls[0].y = 338;
    data.initial_balls[0].vx = 2;
    data.initial_balls[0].layer = 1;

    data.kicker_cooldown_frames = 2;
    data.kicker_tilt_disables = true;
    data.kicker_cooldown_set_when_tilted = false;
    data.kicker_path.available = true;
    data.kicker_path.has_active_max = true;
    data.kicker_path.active_max = active_max_color;
    data.kicker_path.cooling_contact = true;
    data.kicker_path.contact_on_fire = false;
    data.kicker_path.windows = {
        KickerWindow{KickerWindowCoord::x, KickerWindowBranch::above, 260},
        KickerWindow{KickerWindowCoord::y, KickerWindowBranch::below, 75},
    };
    data.kicker_hit.requires_layer0 = true;
    data.kicker_hit.has_kick_constant_when_y_at_least = true;
    data.kicker_hit.kick_constant_y = 200;
    data.kicker_hit.kick_constant = 6;

    for (std::size_t index = 0; index < epic::engine::physics_probe_count; ++index) {
        // Coincident probes make append/skip counts exact and independent of art.
        data.probe_offsets[index] = 0;
        data.normals[index] = {61, 1};
        data.pushout[index] = {0, 0};
    }
    data.wall_classes[0][active_color] = WallClass::active;
    data.wall_classes[0][active_max_color] = WallClass::active;
    data.wall_classes[0][above_active_max_color] = WallClass::active;
    data.wall_classes[1][active_color] = WallClass::active;

    data.flipper_groups.resize(2);
    data.flipper_groups[0].left = true;
    data.flipper_groups[1].left = false;
    for (auto& group : data.flipper_groups) {
        group.rest_angle = 9;
        group.initial_angle = 2;
        group.initial_drawn = 2;
    }
    data.flippers.resize(2);
    data.flippers[0].group = 0;
    data.flippers[1].group = 1;
    data.flipper_map = {0, 1, 0, 1};
    data.ball.pixels.resize(15U * 14U, 9);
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

ClassicPhysics drain_engine() {
    auto data = ep2_synthetic_data();
    data.parameters[9] = 0; // Isolate drain/transfer from the later gravity call.
    ClassicPhysics physics(std::move(data));
    clear_balls(physics);
    physics.set_rule_variable(drain_rule_variable, 1);
    return physics;
}

ClassicPhysics kicker_engine(const std::uint8_t color, const BallState& ball) {
    auto data = ep2_synthetic_data();
    std::fill(data.initial_collision_buffer.begin(), data.initial_collision_buffer.end(), color);
    ClassicPhysics physics(std::move(data));
    physics.set_max_response_iterations(1);
    set_only_ball(physics, ball);
    return physics;
}

std::string repeated_transfer_trace(ClassicPhysics& physics) {
    std::string trace;
    for (unsigned frame = 0; frame < 6; ++frame) {
        physics.set_input(FrameInput{frame < 2 ? static_cast<std::uint8_t>(InputBit::plunger)
                                               : static_cast<std::uint8_t>(0)});
        physics.run_frame([&](const std::uint64_t current, const unsigned step,
                              const epic::game::StepReport& report) {
            trace += epic::game::trace_record(current, step, physics, report);
        });
    }
    return trace;
}

} // namespace

TEST_CASE("EP2 initial serve layer and layer-1 plunger charge") {
    ClassicPhysics initial(ep2_synthetic_data());
    CHECK(initial.balls()[0].active == 1);
    CHECK(initial.balls()[0].x == 284 && initial.balls()[0].y == 338);
    CHECK(initial.balls()[0].layer == 1);

    auto served = drain_engine();
    served.set_ball(0, BallState{150, 400, 0, 0, 5, 6, 0});
    served.frame_logic();
    CHECK(served.balls()[0].active == 1);
    CHECK(served.balls()[0].x == 284 && served.balls()[0].y == 338);
    CHECK(served.balls()[0].layer == 1);
    CHECK(served.balls()[0].accx == 5 && served.balls()[0].accy == 6);
    CHECK(served.serve_delay() == 6);
    served.set_input(FrameInput{InputBit::plunger});
    for (unsigned index = 0; index < 6; ++index) {
        served.frame_logic();
        CHECK(served.balls()[0].layer == 1);
    }
    CHECK(served.plunger_charge() != 0);

    auto direct = drain_engine();
    direct.set_ball(0, BallState{284, 338, 0, 0, 0, 0, 1});
    direct.set_input(FrameInput{InputBit::plunger});
    direct.frame_logic();
    CHECK(direct.plunger_charge() == 12);
    CHECK(direct.balls()[0].layer == 1);

    // The EP1 guard is conditional on its own decoded lane_layer_test=true.
    auto ep1_data = ep2_synthetic_data();
    ep1_data.table = 1;
    ep1_data.capabilities = epic::engine::physics_capabilities_for_table(1);
    ep1_data.plunger.lane_layer_test = true;
    ClassicPhysics ep1(std::move(ep1_data));
    set_only_ball(ep1, BallState{284, 338, 0, 0, 0, 0, 1});
    ep1.set_input(FrameInput{InputBit::plunger});
    ep1.frame_logic();
    CHECK(ep1.plunger_charge() == 0);
}

TEST_CASE("EP2 drain transfers slot 1 with only x y vx vy and clears DS 0171") {
    auto physics = drain_engine();
    physics.set_ball(0, BallState{50, 399, 1, 2, 11, 12, 1});
    physics.set_ball(1, BallState{100, 200, 100, -20, 21, 22, 0});
    physics.frame_logic();
    const auto& destination = physics.balls()[0];
    CHECK(destination.active == 1);
    CHECK(destination.x == 100 && destination.y == 200);
    CHECK(destination.vx == 100 && destination.vy == -20);
    CHECK(destination.accx == 11 && destination.accy == 12 && destination.layer == 1);
    CHECK(physics.balls()[1].active == 0);
    CHECK(physics.balls()[1].accx == 21 && physics.balls()[1].accy == 22);
    CHECK(physics.rule_variable(drain_rule_variable) == 0);
}

TEST_CASE("EP2 drain transfers slot 2 when it is the only active source") {
    auto physics = drain_engine();
    physics.set_ball(0, BallState{50, 399, 0, 0, 7, 8, 1});
    physics.set_ball(2, BallState{120, 210, -30, 40, 21, 22, 0});
    physics.frame_logic();
    CHECK(physics.balls()[0].active == 1);
    CHECK(physics.balls()[0].x == 120 && physics.balls()[0].y == 210);
    CHECK(physics.balls()[0].vx == -30 && physics.balls()[0].vy == 40);
    CHECK(physics.balls()[0].accx == 7 && physics.balls()[0].accy == 8);
    CHECK(physics.balls()[0].layer == 1);
    CHECK(physics.balls()[2].active == 0);
    CHECK(physics.rule_variable(drain_rule_variable) == 0);
}

TEST_CASE("EP2 drain does not transfer when slot 0 stays active") {
    auto physics = drain_engine();
    physics.set_ball(0, BallState{50, 200, 1, 2, 11, 12, 1});
    physics.set_ball(1, BallState{100, 200, 100, -20, 21, 22, 0});
    physics.set_ball(3, BallState{150, 399});
    physics.frame_logic();
    CHECK(physics.balls()[0].active == 1 && physics.balls()[0].x == 50);
    CHECK(physics.balls()[1].active == 1 && physics.balls()[1].x == 100);
    CHECK(physics.balls()[3].active == 0);
    CHECK(physics.rule_variable(drain_rule_variable) == 1);
}

TEST_CASE("EP2 drain does not transfer or clear with two active sources") {
    auto physics = drain_engine();
    physics.set_ball(0, BallState{50, 399});
    physics.set_ball(1, BallState{100, 200});
    physics.set_ball(2, BallState{120, 210});
    physics.frame_logic();
    CHECK(physics.balls()[0].active == 0);
    CHECK(physics.balls()[1].active == 1 && physics.balls()[2].active == 1);
    CHECK(physics.rule_variable(drain_rule_variable) == 1);

    auto active_destination = drain_engine();
    active_destination.set_ball(0, BallState{50, 200});
    active_destination.set_ball(1, BallState{100, 200});
    active_destination.set_ball(2, BallState{120, 210});
    active_destination.set_ball(3, BallState{150, 399});
    active_destination.frame_logic();
    CHECK(active_destination.balls()[0].active == 1 && active_destination.balls()[0].x == 50);
    CHECK(active_destination.balls()[1].active == 1 && active_destination.balls()[2].active == 1);
    CHECK(active_destination.rule_variable(drain_rule_variable) == 1);
}

TEST_CASE("EP2 drain clears DS 0171 only in documented inactive-source destination case") {
    auto physics = drain_engine();
    physics.set_ball(0, BallState{50, 200, 1, 2, 11, 12, 1});
    physics.set_ball(3, BallState{150, 399});
    physics.frame_logic();
    CHECK(physics.balls()[0].active == 1 && physics.balls()[0].x == 50);
    CHECK(physics.balls()[1].active == 0 && physics.balls()[2].active == 0);
    CHECK(physics.rule_variable(drain_rule_variable) == 0);
}

TEST_CASE("EP2 drain with no source serves but does not clear DS 0171") {
    auto physics = drain_engine();
    physics.set_ball(0, BallState{50, 399});
    physics.frame_logic();
    CHECK(physics.balls()[0].active == 1);
    CHECK(physics.balls()[0].x == 284 && physics.balls()[0].y == 338);
    CHECK(physics.balls()[0].layer == 1);
    CHECK(physics.rule_variable(drain_rule_variable) == 1);
}

TEST_CASE("EP2 kicker active_max boundary and probe append order") {
    auto above = kicker_engine(above_active_max_color, BallState{100, 100});
    above.physics_step();
    CHECK(above.last_step().probe_hits == 0 && above.last_step().responses == 0);
    CHECK(above.kicker_cooldown() == 0 && above.kick_strength() == 0);

    auto at_max = kicker_engine(active_max_color, BallState{100, 100});
    at_max.physics_step();
    CHECK(at_max.last_step().probe_hits == 47); // Fire/skip first, then 47 cooling contacts.
    CHECK(at_max.last_step().responses == 1);
    CHECK(!at_max.last_step().log.empty() && at_max.last_step().log.front().kick == 3);
    CHECK(at_max.kicker_cooldown() == 2);
}

TEST_CASE("EP2 kicker x and y unsigned window boundaries") {
    auto x_inside = kicker_engine(active_color, BallState{260, 75});
    x_inside.physics_step();
    CHECK(x_inside.last_step().probe_hits == 47);

    auto x_outside = kicker_engine(active_color, BallState{261, 75});
    x_outside.physics_step();
    CHECK(x_outside.last_step().probe_hits == 0 && x_outside.kicker_cooldown() == 0);

    auto y_outside = kicker_engine(active_color, BallState{100, 74});
    y_outside.physics_step();
    CHECK(y_outside.last_step().probe_hits == 0 && y_outside.kicker_cooldown() == 0);

    auto unsigned_x_data = ep2_synthetic_data();
    // Written fixture limit: disable the separate signed integration clamp so
    // the negative x actually reaches the unsigned window comparison.
    unsigned_x_data.integration.minimum_x = -32768;
    unsigned_x_data.integration.minimum_x_set = -32768;
    std::fill(unsigned_x_data.initial_collision_buffer.begin(),
              unsigned_x_data.initial_collision_buffer.end(), active_color);
    ClassicPhysics unsigned_x(std::move(unsigned_x_data));
    unsigned_x.set_max_response_iterations(1);
    set_only_ball(unsigned_x, BallState{-1, 100});
    unsigned_x.physics_step();
    CHECK(unsigned_x.last_step().probe_hits == 0); // u16(x)=65535 > 260.

    auto data = ep2_synthetic_data();
    data.integration.collision_y_limit = 0xffff;
    std::fill(data.initial_collision_buffer.begin(), data.initial_collision_buffer.end(), active_color);
    ClassicPhysics unsigned_y(std::move(data));
    unsigned_y.set_max_response_iterations(1);
    // u16(y)=62260 is not below 75. Its wrapped row paragraph is 16, so the
    // synthetic active pixel remains inside the buffer and reaches the window.
    set_only_ball(unsigned_y, BallState{100, -3276});
    unsigned_y.physics_step();
    CHECK(unsigned_y.last_step().probe_hits == 47);
    CHECK(!unsigned_y.last_step().log.empty() && unsigned_y.last_step().log.front().kick == 6);
}

TEST_CASE("EP2 kicker cooling_contact and contact_on_fire are distinct") {
    auto cooling = kicker_engine(active_color, BallState{100, 100});
    cooling.set_kicker_cooldown(4);
    cooling.physics_step();
    CHECK(cooling.last_step().probe_hits == 48);
    CHECK(!cooling.last_step().log.empty() && cooling.last_step().log.front().kick == 0);
    CHECK(cooling.kicker_cooldown() == 4);

    auto no_cooling_contact_data = ep2_synthetic_data();
    no_cooling_contact_data.kicker_path.cooling_contact = false;
    std::fill(no_cooling_contact_data.initial_collision_buffer.begin(),
              no_cooling_contact_data.initial_collision_buffer.end(), active_color);
    ClassicPhysics no_cooling_contact(std::move(no_cooling_contact_data));
    no_cooling_contact.set_max_response_iterations(1);
    set_only_ball(no_cooling_contact, BallState{100, 100});
    no_cooling_contact.set_kicker_cooldown(4);
    no_cooling_contact.physics_step();
    CHECK(no_cooling_contact.last_step().probe_hits == 0);

    auto contact_data = ep2_synthetic_data();
    contact_data.kicker_path.contact_on_fire = true;
    std::fill(contact_data.initial_collision_buffer.begin(),
              contact_data.initial_collision_buffer.end(), active_color);
    ClassicPhysics contact_on_fire(std::move(contact_data));
    contact_on_fire.set_max_response_iterations(1);
    set_only_ball(contact_on_fire, BallState{100, 100});
    contact_on_fire.physics_step();
    CHECK(contact_on_fire.last_step().probe_hits == 48);
    CHECK(!contact_on_fire.last_step().log.empty() && contact_on_fire.last_step().log.front().kick == 3);
}

TEST_CASE("EP2 kicker constant six wins at unsigned y at least 200 with param three") {
    auto below = kicker_engine(active_color, BallState{100, 199});
    below.physics_step();
    CHECK(!below.last_step().log.empty() && below.last_step().log.front().kick == 3);

    auto at = kicker_engine(active_color, BallState{100, 200});
    at.physics_step();
    CHECK(!at.last_step().log.empty() && at.last_step().log.front().kick == 6);
    CHECK(at.parameters()[2] == 3);

    auto above = kicker_engine(active_color, BallState{100, 327});
    above.physics_step();
    CHECK(!above.last_step().log.empty() && above.last_step().log.front().kick == 6);
}

TEST_CASE("EP2 kicker tilt and layer-0 requirement produce no active contact") {
    auto tilted = kicker_engine(active_color, BallState{100, 100});
    tilted.set_tilted(true);
    tilted.physics_step();
    CHECK(tilted.last_step().probe_hits == 0 && tilted.last_step().responses == 0);
    CHECK(tilted.kicker_cooldown() == 0 && tilted.kick_strength() == 0);

    auto upper = kicker_engine(active_color, BallState{100, 100, 0, 0, 0, 0, 1});
    upper.physics_step();
    CHECK(upper.last_step().probe_hits == 0 && upper.last_step().responses == 0);
    CHECK(upper.kicker_cooldown() == 0 && upper.kick_strength() == 0);

    auto lower = kicker_engine(active_color, BallState{100, 100, 0, 0, 0, 0, 0});
    lower.physics_step();
    CHECK(lower.last_step().probe_hits == 47);
}

TEST_CASE("EP2 scenario pokes drive real auxiliary state and reject unsupported tables") {
    const auto scenario = epic::game::parse_scenario(R"json(
        {"table":2,"frames":1,"ball":{"x":100,"y":200},
         "pokes":{"kicker_cooldown":4,"tilted":1,"rule_vars":{"0x0171":1}}}
    )json");
    CHECK(scenario.table == 2);
    CHECK(scenario.pokes.kicker_cooldown == 4);
    CHECK(scenario.pokes.tilted == true);
    auto physics = drain_engine();
    epic::game::apply_scenario_pokes(physics, scenario.pokes);
    CHECK(physics.kicker_cooldown() == 4 && physics.tilted());
    CHECK(physics.rule_variable(drain_rule_variable) == 1);
    CHECK_THROWS(physics.set_rule_variable(0x9999, 1));
    CHECK_THROWS(physics.set_rule_variable(drain_rule_variable, 256));
    CHECK_THROWS(epic::game::parse_scenario(R"({"table":0,"ball":{"x":1,"y":2}})"));
    CHECK_THROWS(epic::game::parse_scenario(
        R"({"table":2,"ball":{"x":1,"y":2},"pokes":{"rule_vars":{"171":1}}})"));
}

TEST_CASE("EP2 repeated transfer traces and auxiliary state are deterministic") {
    auto make = [] {
        auto physics = drain_engine();
        physics.set_ball(0, BallState{50, 399, 0, 0, 11, 12, 1});
        physics.set_ball(1, BallState{100, 200, 100, -20, 21, 22, 0});
        return physics;
    };
    auto first = make();
    auto second = make();
    const std::string first_trace = repeated_transfer_trace(first);
    const std::string second_trace = repeated_transfer_trace(second);
    CHECK(first_trace == second_trace);
    CHECK(first.balls() == second.balls());
    CHECK(first.rule_variables().size() == 1 && second.rule_variables().size() == 1);
    CHECK(first.rule_variables()[0] == second.rule_variables()[0]);
    CHECK(first.rule_variable(drain_rule_variable) == 0);
    CHECK(first_trace.find("\"validation\":\"sandbox_validated\"") != std::string::npos);
    CHECK(first_trace.find("\"rule_vars\":[{\"address\":369") != std::string::npos);
}

TEST_CASE("EP2 auxiliary rule storage is bounded") {
    auto data = ep2_synthetic_data();
    data.rule_variables.clear();
    for (std::size_t index = 0; index <= epic::engine::physics_max_rule_variables; ++index) {
        data.rule_variables.push_back({static_cast<std::uint16_t>(0x1000 + index * 2U), 1, 0});
    }
    CHECK_THROWS(epic::engine::validate_physics_data(data));
}
