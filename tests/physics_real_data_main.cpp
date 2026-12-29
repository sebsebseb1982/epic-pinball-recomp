#include "core/data_locator.h"
#include "core/sha256.h"
#include "engine/physics_data.h"
#include "engine/table_assets.h"
#include "game/classic_physics.h"
#include "game/json.h"
#include "game/scenario.h"
#include "game/trace.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <iostream>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace {

namespace fs = std::filesystem;
using epic::engine::PhysicsData;
using epic::game::ClassicPhysics;
using epic::game::json::Value;

void expect(const bool condition, const std::string& message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

template <typename Function>
void run_test(const std::string& name, Function&& function, int& failures) {
    try {
        function();
        std::cout << "[PASS] " << name << '\n';
    } catch (const std::exception& error) {
        ++failures;
        std::cerr << "[FAIL] " << name << ": " << error.what() << '\n';
    }
}

const Value& at(const Value& root, const std::initializer_list<std::string_view> path) {
    const Value* current = &root;
    for (const std::string_view key : path) {
        current = current->find(key);
        if (current == nullptr) {
            throw std::runtime_error("Oracle JSON is missing a required field");
        }
    }
    return *current;
}

void expect_integer(const Value& value, const std::int64_t expected, const std::string& label) {
    expect(value.integer() == expected, label + " differs from the local oracle");
}

template <typename Actual>
void compare_array(const Value& value, const Actual& actual, const std::string& label) {
    const auto& expected = value.array();
    expect(expected.size() == actual.size(), label + " size differs from the local oracle");
    for (std::size_t index = 0; index < actual.size(); ++index) {
        expect(expected[index].integer() == static_cast<std::int64_t>(actual[index]),
               label + " differs at index " + std::to_string(index));
    }
}

template <std::size_t Size>
void compare_pairs(const Value& value, const std::array<epic::engine::Int16Pair, Size>& actual,
                   const std::string& label) {
    const auto& expected = value.array();
    expect(expected.size() == Size, label + " pair count differs from the local oracle");
    for (std::size_t index = 0; index < Size; ++index) {
        compare_array(expected[index], std::array<std::int16_t, 2>{actual[index].x, actual[index].y},
                      label + " pair " + std::to_string(index));
    }
}

template <typename Enum, std::size_t Size>
void compare_classes(const Value& value, const std::array<Enum, Size>& actual,
                     const std::string& label) {
    const auto& expected = value.array();
    expect(expected.size() == Size, label + " size differs from the local oracle");
    for (std::size_t index = 0; index < Size; ++index) {
        expect(expected[index].integer() == static_cast<std::int64_t>(static_cast<std::uint8_t>(actual[index])),
               label + " differs at index " + std::to_string(index));
    }
}

std::uint32_t hex_text(std::string_view text) {
    if (text.starts_with("0x") || text.starts_with("0X")) {
        text.remove_prefix(2);
    }
    std::uint32_t result = 0;
    const auto parsed = std::from_chars(text.data(), text.data() + text.size(), result, 16);
    expect(parsed.ec == std::errc{} && parsed.ptr == text.data() + text.size(),
           "Invalid hexadecimal integer in local oracle");
    return result;
}

std::uint32_t hex_integer(const Value& value) {
    return hex_text(value.string());
}

std::string hex_token(const std::uint32_t value) {
    std::ostringstream output;
    output << "0x" << std::hex << value;
    return output.str();
}

bool has_unavailable(const PhysicsData& data, const std::string_view feature) {
    return std::any_of(data.capabilities.unavailable_data.begin(),
                       data.capabilities.unavailable_data.end(), [&](const auto& limitation) {
                           return limitation.feature == feature;
                       });
}

bool has_feature(const PhysicsData& data, const std::string_view feature) {
    return std::any_of(data.capabilities.required_unvalidated_features.begin(),
                       data.capabilities.required_unvalidated_features.end(), [&](const std::string& candidate) {
                           return std::string_view(candidate) == feature;
                       });
}

std::vector<std::uint8_t> read_npy(const fs::path& path, const std::size_t expected_size) {
    const auto bytes = epic::core::read_file_bytes(path, 2U * 1024U * 1024U);
    expect(bytes.size() >= 10, "NPY oracle is truncated");
    constexpr std::array<std::byte, 6> magic{std::byte{0x93}, std::byte{'N'}, std::byte{'U'},
                                             std::byte{'M'}, std::byte{'P'}, std::byte{'Y'}};
    expect(std::equal(magic.begin(), magic.end(), bytes.begin()), "Collision oracle is not NPY");
    const std::uint8_t major = std::to_integer<std::uint8_t>(bytes[6]);
    expect(major == 1 || major == 2, "Only NPY v1/v2 collision oracles are supported");
    const std::size_t length_size = major == 1 ? 2U : 4U;
    expect(bytes.size() >= 8U + length_size, "NPY header length is truncated");
    std::size_t header_size = 0;
    for (std::size_t index = 0; index < length_size; ++index) {
        header_size |= static_cast<std::size_t>(std::to_integer<std::uint8_t>(bytes[8U + index])) << (8U * index);
    }
    const std::size_t data_offset = 8U + length_size + header_size;
    expect(data_offset <= bytes.size() && bytes.size() - data_offset == expected_size,
           "NPY collision payload size mismatch");
    const std::string header(reinterpret_cast<const char*>(bytes.data() + 8U + length_size), header_size);
    expect(header.find("u1") != std::string::npos && header.find("False") != std::string::npos,
           "NPY collision oracle must be C-order uint8");
    std::vector<std::uint8_t> result;
    result.reserve(expected_size);
    for (std::size_t index = 0; index < expected_size; ++index) {
        result.push_back(std::to_integer<std::uint8_t>(bytes[data_offset + index]));
    }
    return result;
}

void check_strict_ep1(const PhysicsData& data, const epic::engine::TableAssets& assets) {
    expect(data.table == 1 && data.source_sha256 == assets.version.actual_sha256,
           "EP1 source identity mismatch");
    expect(data.code_segment == 0x3223 && data.data_segment == 0x0015, "EP1 segment metadata mismatch");
    expect(data.initial_collision_buffer.size() == 128000, "EP1 collision buffer size mismatch");
    expect(data.parameters == std::array<std::int16_t, 10>{17, 17, 8, 4, 5, 2, 4, 3, 3, 4},
           "EP1 parameter block mismatch");
    expect(data.integration.x_positive_cap == 5 && data.integration.x_negative_cap == 5 &&
               data.integration.y_positive_cap == 5 && data.integration.y_negative_cap == 5 &&
               data.integration.accumulator_clamp_positive == 2000 &&
               data.integration.accumulator_clamp_negative == -2000 && data.integration.y_reset == 3 &&
               data.integration.collision_y_limit == 0x180,
           "EP1 integration constants mismatch");
    expect(data.gravity_cutoff == 320 && data.kicker_cooldown_frames == 3 && data.drain_y == 0x18f,
           "EP1 gravity/kicker/drain constants mismatch");
    expect(data.gravity_slots == 5 && data.gravity_extra_decay && data.drain.slots == 5 &&
               data.drain.serve_when_empty == 5,
           "EP1 default five-slot gravity/drain behavior changed");
    expect(data.ball.width == 15 && data.ball.height == 14 && data.ball.pixels.size() == 210,
           "EP1 ball template mismatch");
    expect(data.flipper_groups.size() == 2 && data.flippers.size() == 2,
           "EP1 must have two flipper groups/outlines");
    for (const auto& flipper : data.flippers) {
        expect(flipper.outlines.size() == 10, "EP1 flipper must have ten outlines");
        for (const auto& outline : flipper.outlines) {
            expect(!outline.empty(), "EP1 flipper outline is empty");
        }
    }
    expect(data.plunger.step == 12 && data.plunger.maximum == 700 &&
               data.plunger.lane_minimum_x == 280 && data.plunger.lane_minimum_y == 220,
           "EP1 plunger constants mismatch");
    expect(data.serve.x == 284 && data.serve.y == 336 && data.serve.delay == 7,
           "EP1 serve constants mismatch");
    expect(data.nudge.tilt_add == 35 && data.nudge.frames == 10 && data.nudge.tilt_threshold == 80 &&
               data.nudge.lane_minimum_x == 280 && data.nudge.lane_maximum_y == 100,
           "EP1 nudge/tilt constants mismatch");
    expect(data.steps_per_frame == 3 && data.pit_step_divisor == 6300 &&
               data.frame_rate_numerator == 2997 && data.frame_rate_denominator == 50,
           "EP1 timing constants mismatch");

    auto expected = assets.playfield.pixels;
    for (const auto& substitution : data.initial_substitutions) {
        const std::size_t begin = substitution.half == 0 ? 0U : 64000U;
        for (std::size_t index = 0; index < 64000; ++index) {
            auto& pixel = expected[begin + index];
            if (pixel >= substitution.low && pixel <= substitution.high) {
                pixel = substitution.replacement;
            }
        }
    }
    expect(expected == data.initial_collision_buffer, "EP1 startup substitution buffer mismatch");
}

void compare_engine_oracle(const PhysicsData& data, const Value& oracle) {
    expect_integer(at(oracle, {"table"}), data.table, "table number");
    expect(hex_integer(at(oracle, {"source", "code_segment"})) == data.code_segment,
           "Code segment provenance mismatch");
    expect(hex_integer(at(oracle, {"source", "data_segment"})) == data.data_segment,
           "Data segment provenance mismatch");
    expect(hex_integer(at(oracle, {"params", "ds"})) == data.parameter_block_offset,
           "Parameter block provenance mismatch");
    compare_array(at(oracle, {"params", "values"}), data.parameters, "params");
    expect_integer(at(oracle, {"integration", "step_cap", "x_pos"}), data.integration.x_positive_cap, "cap.x_pos");
    expect_integer(at(oracle, {"integration", "step_cap", "x_neg"}), data.integration.x_negative_cap, "cap.x_neg");
    expect_integer(at(oracle, {"integration", "step_cap", "y_pos"}), data.integration.y_positive_cap, "cap.y_pos");
    expect_integer(at(oracle, {"integration", "step_cap", "y_neg"}), data.integration.y_negative_cap, "cap.y_neg");
    expect_integer(at(oracle, {"integration", "acc_clamp_pos"}), data.integration.accumulator_clamp_positive, "clamp+");
    expect_integer(at(oracle, {"integration", "acc_clamp_neg"}), data.integration.accumulator_clamp_negative, "clamp-");
    expect_integer(at(oracle, {"integration", "min_x"}), data.integration.minimum_x, "min_x");
    expect_integer(at(oracle, {"integration", "min_y"}), data.integration.minimum_y, "min_y");
    expect_integer(at(oracle, {"integration", "y_reset"}), data.integration.y_reset, "y_reset");
    expect_integer(at(oracle, {"integration", "collision_y_limit"}), data.integration.collision_y_limit, "collision_y");
    if (const auto* value = at(oracle, {"integration"}).find("min_x_set")) {
        expect_integer(*value, data.integration.minimum_x_set, "min_x_set");
    }
    if (const auto* value = at(oracle, {"integration"}).find("max_x")) {
        expect(data.integration.has_maximum_x, "integration.max_x was not loaded");
        expect_integer(*value, data.integration.maximum_x, "max_x");
    } else {
        expect(!data.integration.has_maximum_x, "unexpected integration.max_x data");
    }
    expect_integer(at(oracle, {"gravity", "cutoff"}), data.gravity_cutoff, "gravity cutoff");
    // EP9..EP12 slot counts remain data_only/unvalidated in this chantier.
    if (data.table == 1 || data.table == 2 || data.table == 13) {
        if (const auto* slots = at(oracle, {"gravity"}).find("slots")) {
            expect_integer(*slots, data.gravity_slots, "gravity slots");
        } else {
            expect(data.gravity_slots == 5, "missing gravity slots oracle field must use the default five");
        }
    }
    expect_integer(at(oracle, {"gravity", "extra_initial"}), data.extra_gravity_initial, "extra gravity");
    const auto& terms = at(oracle, {"gravity", "terms"}).array();
    expect(terms.size() == data.gravity_terms.size(), "Gravity term count differs from the oracle");
    for (std::size_t index = 0; index < terms.size(); ++index) {
        const auto& expected = terms[index];
        const auto& actual = data.gravity_terms[index];
        expect(expected.find("op")->string() ==
                   (actual.op == epic::engine::GravityTermOp::add ? "add" : "sub"),
               "Gravity term operation mismatch");
        expect(hex_integer(*expected.find("var")) == actual.variable, "Gravity term variable mismatch");
        expect_integer(*expected.find("initial"), actual.initial, "Gravity term initial value");
    }
    if (const auto* bonus = at(oracle, {"gravity"}).find("slot_bonus")) {
        expect(data.has_gravity_slot_bonus, "gravity.slot_bonus was not loaded");
        expect_integer(*bonus->find("slot"), data.gravity_slot_bonus_slot, "gravity bonus slot");
        expect_integer(*bonus->find("add"), data.gravity_slot_bonus, "gravity bonus add");
    } else {
        expect(!data.has_gravity_slot_bonus, "unexpected gravity.slot_bonus data");
    }
    compare_array(at(oracle, {"probe_ring", "offsets"}), data.probe_offsets, "probe ring");
    compare_pairs(at(oracle, {"normals"}), data.normals, "normals");
    compare_pairs(at(oracle, {"pushout"}), data.pushout, "pushout");

    const auto& wall_luts = at(oracle, {"wall", "lut"}).array();
    const auto& occlusion_luts = at(oracle, {"occlusion", "lut"}).array();
    expect(wall_luts.size() == 2 && occlusion_luts.size() == 2, "Class LUT level count mismatch");
    for (std::size_t level = 0; level < 2; ++level) {
        compare_classes(wall_luts[level], data.wall_classes[level], "wall LUT");
        compare_classes(occlusion_luts[level], data.occlusion_classes[level], "occlusion LUT");
    }
    expect_integer(at(oracle, {"kicker", "cooldown_frames"}), data.kicker_cooldown_frames, "kicker cooldown");
    expect(at(oracle, {"kicker", "tilt_disables"}).boolean_value() == data.kicker_tilt_disables,
           "Kicker tilt gate mismatch");
    expect(at(oracle, {"kicker", "cooldown_set_when_tilted"}).boolean_value() ==
               data.kicker_cooldown_set_when_tilted,
           "kicker cooldown/tilt ordering");
    const auto& kicker = at(oracle, {"kicker"});
    expect(data.kicker_path.available, "kicker path was not loaded");
    expect(kicker.find("cooling_contact")->boolean_value() == data.kicker_path.cooling_contact,
           "kicker cooling-contact path mismatch");
    expect(kicker.find("contact_on_fire")->boolean_value() == data.kicker_path.contact_on_fire,
           "kicker contact-on-fire path mismatch");
    const auto* active_max = kicker.find("active_max");
    expect(active_max != nullptr, "kicker oracle has no active_max field");
    if (active_max->is(epic::game::json::Type::null)) {
        expect(!data.kicker_path.has_active_max, "unexpected kicker active_max data");
    } else {
        expect(data.kicker_path.has_active_max, "kicker active_max was not loaded");
        expect_integer(*active_max, data.kicker_path.active_max, "kicker active_max");
    }
    const auto& windows = kicker.find("window")->array();
    expect(windows.size() == data.kicker_path.windows.size(), "Kicker window count mismatch");
    for (std::size_t index = 0; index < windows.size(); ++index) {
        const auto& expected = windows[index];
        const auto& actual = data.kicker_path.windows[index];
        expect(expected.find("coord")->string() ==
                   (actual.coord == epic::engine::KickerWindowCoord::x ? "x" : "y"),
               "Kicker window coordinate mismatch");
        expect(expected.find("no_contact_if")->string() ==
                   (actual.no_contact_if == epic::engine::KickerWindowBranch::above ? "ja" : "jb"),
               "Kicker window branch mismatch");
        expect_integer(*expected.find("value"), actual.value, "Kicker window value");
    }
    if (const auto* requires_layer0 = kicker.find("requires_layer0")) {
        expect(requires_layer0->boolean_value() == data.kicker_hit.requires_layer0,
               "Kicker requires_layer0 mismatch");
    } else {
        expect(!data.kicker_hit.requires_layer0, "Unexpected kicker requires_layer0 data");
    }
    if (const auto* constant = kicker.find("kick_constant_when_y_at_least");
        constant != nullptr && !constant->is(epic::game::json::Type::null)) {
        expect(data.kicker_hit.has_kick_constant_when_y_at_least,
               "Kicker constant kick was not loaded");
        expect_integer(*constant->find("y"), data.kicker_hit.kick_constant_y,
                       "Kicker constant-kick y threshold");
        expect_integer(*constant->find("kick"), data.kicker_hit.kick_constant,
                       "Kicker constant-kick strength");
    } else {
        expect(!data.kicker_hit.has_kick_constant_when_y_at_least,
               "Unexpected kicker constant-kick data");
    }
    expect_integer(at(oracle, {"collision", "flipper_contact_split_x"}), data.flipper_contact_split_x,
                   "flipper contact split");

    expect_integer(at(oracle, {"flipper_kick", "ranges", "lo"}), data.flipper_kick.ranges.low, "kick.lo");
    expect_integer(at(oracle, {"flipper_kick", "ranges", "side_max"}), data.flipper_kick.ranges.side_max,
                   "kick.side_max");
    expect_integer(at(oracle, {"flipper_kick", "ranges", "top_max"}), data.flipper_kick.ranges.top_max,
                   "kick.top_max");
    expect_integer(at(oracle, {"flipper_kick", "ranges", "side_index"}), data.flipper_kick.ranges.side_index,
                   "kick.side_index");
    expect_integer(at(oracle, {"flipper_kick", "ranges", "tip_index"}), data.flipper_kick.ranges.tip_index,
                   "kick.tip_index");
    expect_integer(at(oracle, {"flipper_kick", "vy_zero_side"}), data.flipper_kick.vy_zero_side, "vy_zero_side");
    expect_integer(at(oracle, {"flipper_kick", "vy_zero_top"}), data.flipper_kick.vy_zero_top, "vy_zero_top");
    compare_array(at(oracle, {"flipper_kick", "fx"}), data.flipper_kick.fx, "flipper fx");
    compare_array(at(oracle, {"flipper_kick", "fy"}), data.flipper_kick.fy, "flipper fy");
    const auto* side_min_y = at(oracle, {"flipper_kick"}).find("side_min_y");
    const auto* top_min_y = at(oracle, {"flipper_kick"}).find("top_min_y");
    expect(side_min_y != nullptr && top_min_y != nullptr, "flipper gate oracle fields are missing");
    if (side_min_y->is(epic::game::json::Type::null)) {
        expect(!data.flipper_kick.has_side_min_y, "unexpected flipper side gate");
    } else {
        expect(data.flipper_kick.has_side_min_y, "flipper side gate was not loaded");
        expect_integer(*side_min_y, data.flipper_kick.side_min_y, "flipper side_min_y");
    }
    if (top_min_y->is(epic::game::json::Type::null)) {
        expect(!data.flipper_kick.has_top_min_y, "unexpected flipper top gate");
    } else {
        expect(data.flipper_kick.has_top_min_y, "flipper top gate was not loaded");
        expect_integer(*top_min_y, data.flipper_kick.top_min_y, "flipper top_min_y");
    }
    expect_integer(at(oracle, {"nudge_impulse", "min_timer"}), data.nudge_impulse.minimum_timer, "nudge min timer");
    expect_integer(at(oracle, {"nudge_impulse", "dir_min"}), data.nudge_impulse.direction_min, "nudge dir min");
    expect_integer(at(oracle, {"nudge_impulse", "dir_max"}), data.nudge_impulse.direction_max, "nudge dir max");
    expect_integer(at(oracle, {"nudge_impulse", "vy_shift"}), data.nudge_impulse.vy_shift, "nudge shift");
    expect_integer(at(oracle, {"nudge_impulse", "vx"}), data.nudge_impulse.vx, "nudge vx");

    const auto& groups = at(oracle, {"flipper_groups"}).array();
    expect(groups.size() == data.flipper_groups.size(), "Flipper group count differs from oracle");
    for (std::size_t index = 0; index < groups.size(); ++index) {
        const auto& expected = groups[index];
        const auto& actual = data.flipper_groups[index];
        expect(expected.find("key")->string() == (actual.left ? "left" : "right"), "Flipper group key mismatch");
        expect_integer(*expected.find("value"), actual.value, "Flipper group value");
        expect_integer(*expected.find("rest_angle"), actual.rest_angle, "Flipper rest angle");
        expect_integer(*expected.find("init_angle"), actual.initial_angle, "Flipper initial angle");
        expect_integer(*expected.find("init_drawn"), actual.initial_drawn, "Flipper initial drawn");
        expect(hex_integer(*expected.find("angle_var")) == actual.angle_variable, "Flipper angle variable mismatch");
        expect(hex_integer(*expected.find("drawn_var")) == actual.drawn_variable, "Flipper drawn variable mismatch");
        expect(hex_integer(*expected.find("moving_var")) == actual.moving_variable, "Flipper moving variable mismatch");
    }
    const auto& flippers = at(oracle, {"flippers"}).array();
    expect(flippers.size() == data.flippers.size(), "Flipper outline count differs from oracle");
    for (std::size_t index = 0; index < flippers.size(); ++index) {
        const auto& expected = flippers[index];
        const auto& actual = data.flippers[index];
        expect_integer(*expected.find("group"), actual.group, "Flipper group index");
        expect_integer(*expected.find("outline_half"), actual.half, "Flipper outline half");
        expect_integer(*expected.find("outline_base"), actual.base, "Flipper outline base");
        const auto* second_row = expected.find("second_row");
        expect(second_row != nullptr, "Flipper second_row oracle field is missing");
        if (second_row->is(epic::game::json::Type::null)) {
            expect(!actual.has_second_row, "Unexpected flipper second row");
        } else {
            expect(actual.has_second_row, "Flipper second row was not loaded");
            expect_integer(*second_row, actual.second_row, "Flipper second row");
        }
        const auto& positions = expected.find("positions")->array();
        expect(positions.size() == actual.outlines.size(), "Flipper angle count mismatch");
        for (std::size_t angle = 0; angle < positions.size(); ++angle) {
            compare_array(positions[angle], actual.outlines[angle], "Flipper outline");
        }
    }
    expect_integer(at(oracle, {"flipper_map", "contact1_moving"}), data.flipper_map.contact1_moving, "map contact1 move");
    expect_integer(at(oracle, {"flipper_map", "contact2_moving"}), data.flipper_map.contact2_moving, "map contact2 move");
    expect_integer(at(oracle, {"flipper_map", "contact1_angle"}), data.flipper_map.contact1_angle, "map contact1 angle");
    expect_integer(at(oracle, {"flipper_map", "contact2_angle"}), data.flipper_map.contact2_angle, "map contact2 angle");
    expect_integer(at(oracle, {"flipper_erase_value"}), data.flipper_erase_value, "flipper erase");

    const auto& plunger_oracle = at(oracle, {"plunger"});
    if (data.has_loaded_data("plunger.charge")) {
        expect_integer(*plunger_oracle.find("step"), data.plunger.step, "plunger step");
        expect_integer(*plunger_oracle.find("max"), data.plunger.maximum, "plunger max");
        expect_integer(*plunger_oracle.find("lane_min_x"), data.plunger.lane_minimum_x, "plunger lane x");
        expect_integer(*plunger_oracle.find("lane_min_y"), data.plunger.lane_minimum_y, "plunger lane y");
        const std::string& comparison = plunger_oracle.find("cmp")->string();
        expect((comparison == "ja" || comparison == "jae") &&
                   data.plunger.add_while_equal == (comparison == "ja"),
               "Plunger comparison mismatch");
        expect(data.plunger.kind == epic::engine::PlungerKind::charge && data.plunger.charge_available &&
                   data.plunger.lane_available && data.plunger.lane_layer_test_known,
               "Charged plunger capabilities are incomplete");
        if (const auto* layer_test = plunger_oracle.find("lane_layer_test")) {
            expect(layer_test->boolean_value() == data.plunger.lane_layer_test,
                   "Plunger lane layer test mismatch");
        }
    } else {
        expect(data.plunger.kind == epic::engine::PlungerKind::launch_flag &&
                   !data.plunger.charge_available && !data.plunger.lane_available &&
                   data.plunger.step == 0 && data.plunger.maximum == 0 &&
                   data.plunger.lane_minimum_x == 0 && data.plunger.lane_minimum_y == 0,
               "Unsupported plunger retained EP1 fallback values");
        expect(has_unavailable(data, "plunger.charge") && has_unavailable(data, "plunger.lane") &&
                   has_unavailable(data, "plunger.launch"),
               "Unsupported plunger limitations are not explicit");
    }

    const auto& serve_oracle = at(oracle, {"serve"});
    if (data.has_loaded_data("serve")) {
        expect_integer(*serve_oracle.find("x"), data.serve.x, "serve x");
        expect_integer(*serve_oracle.find("y"), data.serve.y, "serve y");
        expect_integer(*serve_oracle.find("delay"), data.serve.delay, "serve delay");
        expect_integer(*serve_oracle.find("vx"), data.serve.vx, "serve vx");
        if (const auto* vy = serve_oracle.find("vy")) {
            expect_integer(*vy, data.serve.vy, "serve vy");
        }
        const auto* layer = serve_oracle.find("layer");
        expect(data.serve.has_layer_override == (layer != nullptr), "Serve layer override presence mismatch");
        if (layer != nullptr) {
            expect_integer(*layer, data.serve.layer, "serve layer");
            expect(data.has_loaded_data("serve.layer"), "Explicit serve layer was not marked as loaded");
        }
    } else {
        expect(!data.serve.available && data.serve.x == 0 && data.serve.y == 0 && data.serve.vx == 0 &&
                   data.serve.vy == 0 && data.serve.delay == 0 && has_unavailable(data, "serve"),
               "Unavailable serve retained EP1 fallback values");
        if (const auto* present = serve_oracle.find("present")) {
            expect(!present->boolean_value(), "Oracle and loader disagree about serve absence");
        }
    }
    expect_integer(at(oracle, {"drain_y"}), data.drain_y, "drain y");
    if (data.table == 2 &&
        data.capabilities.level == epic::engine::PhysicsValidationLevel::sandbox_validated) {
        const auto& drain = at(oracle, {"drain"});
        expect_integer(*drain.find("slots"), data.drain.slots, "Drain slot count");
        expect_integer(*drain.find("serve_when_empty"), data.drain.serve_when_empty,
                       "Drain serve threshold");
        expect(drain.find("clear_layer_on_drain")->boolean_value() == data.drain.clear_layer_on_drain,
               "Drain clear-layer mismatch");
        const auto& transfer = at(drain, {"transfer"});
        expect(data.drain.transfer.available, "Sandbox drain transfer was not loaded");
        compare_array(*transfer.find("from_slots"), data.drain.transfer.from_slots,
                      "Drain transfer source slots");
        expect_integer(*transfer.find("to_slot"), data.drain.transfer.to_slot,
                       "Drain transfer destination");
        expect_integer(*transfer.find("source_active_after"), data.drain.transfer.source_active_after,
                       "Drain transfer source active state");
        expect(hex_integer(*transfer.find("rule_var_cleared")) == data.drain.transfer.rule_variable,
               "Drain transfer rule variable mismatch");
        expect(transfer.find("requires_flag_var")->is(epic::game::json::Type::null),
               "EP2 drain transfer unexpectedly requires a flag");
        static constexpr std::array<std::string_view, 4> copies{"x", "y", "vx", "vy"};
        const auto& copy_values = transfer.find("copies")->array();
        expect(copy_values.size() == copies.size() && data.drain.transfer.copy_x &&
                   data.drain.transfer.copy_y && data.drain.transfer.copy_vx && data.drain.transfer.copy_vy,
               "Drain transfer copy count mismatch");
        for (std::size_t index = 0; index < copies.size(); ++index) {
            expect(copy_values[index].string() == copies[index], "Drain transfer copy field mismatch");
        }
        static constexpr std::array<std::string_view, 3> not_copied{"accx", "accy", "layer"};
        const auto& skipped = transfer.find("not_copied")->array();
        expect(skipped.size() == not_copied.size(), "Drain transfer not_copied count mismatch");
        for (std::size_t index = 0; index < not_copied.size(); ++index) {
            expect(skipped[index].string() == not_copied[index],
                   "Drain transfer not_copied field mismatch");
        }
        expect(data.rule_variables.size() == 1 &&
                   data.rule_variables[0].address == data.drain.transfer.rule_variable &&
                   data.rule_variables[0].size == 1,
               "Drain transfer auxiliary storage mismatch");
    }
    expect_integer(at(oracle, {"nudge", "tilt_add"}), data.nudge.tilt_add, "nudge tilt add");
    expect_integer(at(oracle, {"nudge", "frames"}), data.nudge.frames, "nudge frames");
    expect_integer(at(oracle, {"nudge", "tilt_threshold"}), data.nudge.tilt_threshold, "tilt threshold");
    if (data.has_loaded_data("nudge.lane")) {
        expect_integer(at(oracle, {"nudge", "lane_min_x"}), data.nudge.lane_minimum_x, "nudge lane x");
        expect_integer(at(oracle, {"nudge", "lane_max_y"}), data.nudge.lane_maximum_y, "nudge lane y");
    } else {
        expect(!data.nudge.lane_available && data.nudge.lane_minimum_x == 0 &&
                   data.nudge.lane_maximum_y == 0 && has_unavailable(data, "nudge.lane"),
               "Unavailable nudge lane retained EP1 fallback values");
    }
    expect_integer(at(oracle, {"ball_ball", "divisor"}), data.ball_ball.divisor, "ball-ball divisor");
    expect_integer(at(oracle, {"ball_ball", "max_dx"}), data.ball_ball.maximum_dx, "ball-ball dx");
    expect_integer(at(oracle, {"ball_ball", "max_dy"}), data.ball_ball.maximum_dy, "ball-ball dy");
    expect_integer(at(oracle, {"ball", "w"}), data.ball.width, "ball width");
    expect_integer(at(oracle, {"ball", "h"}), data.ball.height, "ball height");
    expect_integer(at(oracle, {"ball", "transparent"}), data.ball.transparent, "ball transparent");
    compare_array(at(oracle, {"ball", "pixels"}), data.ball.pixels, "ball pixels");
    expect_integer(at(oracle, {"timing", "steps_per_frame"}), data.steps_per_frame, "steps per frame");
    expect_integer(at(oracle, {"timing", "pit_step_divisor"}), data.pit_step_divisor, "PIT divisor");
    expect(at(oracle, {"timing", "frame_hz"}).text == "59.94", "Frame-rate token mismatch");

    const auto& initial = at(oracle, {"ball_slots_initial"}).array();
    expect(initial.size() == data.initial_balls.size(), "Initial ball slot count mismatch");
    for (std::size_t index = 0; index < initial.size(); ++index) {
        const auto& expected = initial[index];
        const auto& actual = data.initial_balls[index];
        expect_integer(*expected.find("active"), actual.active, "initial active");
        expect_integer(*expected.find("x"), actual.x, "initial x");
        expect_integer(*expected.find("y"), actual.y, "initial y");
        expect_integer(*expected.find("vx"), actual.vx, "initial vx");
        expect_integer(*expected.find("vy"), actual.vy, "initial vy");
        expect_integer(*expected.find("accx"), actual.accx, "initial accx");
        expect_integer(*expected.find("accy"), actual.accy, "initial accy");
        expect_integer(*expected.find("layer"), actual.layer, "initial layer");
    }
}

void compare_runtime_thresholds(const Value& oracle,
                                const std::vector<epic::engine::RuntimeThresholdData>& actual,
                                const std::string& label) {
    const auto& expected = oracle.object();
    expect(expected.size() == actual.size(), label + " threshold count mismatch");
    for (const auto& [key, info] : expected) {
        const std::uint32_t variable = hex_text(key);
        const auto found = std::find_if(actual.begin(), actual.end(), [&](const auto& threshold) {
            return threshold.variable == variable;
        });
        expect(found != actual.end(), label + " threshold variable is missing: " + key);
        expect_integer(*info.find("initial"), found->initial, label + " initial threshold");
        compare_array(*info.find("values_written_by_code"), found->written_values,
                      label + " written thresholds");
    }
}

void compare_collision_oracle(const PhysicsData& data, const Value& oracle) {
    expect_integer(at(oracle, {"table"}), data.table, "collision table number");
    expect(hex_integer(at(oracle, {"ball", "ring_ds"})) == data.probe_ring_offset,
           "Probe ring provenance mismatch");
    expect(hex_integer(at(oracle, {"normals", "normal_ds"})) == data.normal_table_offset,
           "Normal table provenance mismatch");
    expect(hex_integer(at(oracle, {"normals", "pushout_ds"})) == data.pushout_table_offset,
           "Push-out table provenance mismatch");
    expect(hex_integer(at(oracle, {"ball", "sprite_ds"})) == data.ball_sprite_offset,
           "Ball sprite provenance mismatch");
    expect(hex_integer(at(oracle, {"wall_loop", "start_ip"})) == data.wall_loop_offset,
           "Wall loop provenance mismatch");
    expect(hex_integer(at(oracle, {"occlusion", "start_ip"})) == data.occlusion_loop_offset,
           "Occlusion loop provenance mismatch");
    compare_array(at(oracle, {"ball", "ring_offsets"}), data.probe_offsets, "collision.json ring");
    compare_pairs(at(oracle, {"normals", "normal"}), data.normals, "collision.json normals");
    compare_pairs(at(oracle, {"normals", "pushout"}), data.pushout, "collision.json pushout");
    const auto& wall = at(oracle, {"wall_lut"}).array();
    const auto& occlusion = at(oracle, {"occlusion", "lut"}).array();
    for (std::size_t level = 0; level < 2; ++level) {
        compare_classes(wall[level], data.wall_classes[level], "collision.json wall LUT");
        compare_classes(occlusion[level], data.occlusion_classes[level], "collision.json occlusion LUT");
    }
    compare_runtime_thresholds(at(oracle, {"runtime_thresholds"}), data.wall_runtime_thresholds,
                               "wall runtime");
    compare_runtime_thresholds(at(oracle, {"occlusion", "runtime_thresholds"}),
                               data.occlusion_runtime_thresholds, "occlusion runtime");
    const auto& variants = at(oracle, {"wall_lut_variants"}).object();
    expect(variants.size() == data.wall_lut_variants.size(), "Wall LUT variant count mismatch");
    for (const auto& actual : data.wall_lut_variants) {
        const std::string key = "level0_with_[" + hex_token(actual.variable) + "]=" + hex_token(actual.value);
        const auto found = std::find_if(variants.begin(), variants.end(), [&](const auto& member) {
            return member.first == key;
        });
        expect(found != variants.end(), "Wall LUT variant is missing: " + key);
        compare_classes(found->second, actual.classes, "Wall LUT variant " + key);
    }
    const auto& substitutions = at(oracle, {"collision_buffer", "init_substitutions"}).array();
    expect(substitutions.size() == data.initial_substitutions.size(), "Startup substitution count mismatch");
    for (std::size_t index = 0; index < substitutions.size(); ++index) {
        const auto& expected = substitutions[index];
        const auto& actual = data.initial_substitutions[index];
        expect(hex_integer(*expected.find("code_ip")) == actual.code_ip, "Substitution code IP mismatch");
        expect(hex_integer(*expected.find("seg_var")) == actual.segment_variable, "Substitution segment variable mismatch");
        expect_integer(*expected.find("lo"), actual.low, "Substitution low");
        expect_integer(*expected.find("hi"), actual.high, "Substitution high");
        expect_integer(*expected.find("replace"), actual.replacement, "Substitution replacement");
    }
}

void applyScenario(ClassicPhysics& physics, const epic::game::Scenario& scenario) {
    for (std::size_t index = 0; index < physics.balls().size(); ++index) {
        physics.set_ball(index, epic::game::BallState{});
    }
    for (std::size_t index = 0; index < scenario.balls.size(); ++index) {
        if (scenario.ball_present[index]) {
            physics.set_ball(index, scenario.balls[index]);
        }
    }
    auto parameters = physics.parameters();
    for (std::size_t index = 0; index < parameters.size(); ++index) {
        if (scenario.parameter_overrides[index]) {
            parameters[index] = *scenario.parameter_overrides[index];
        }
    }
    physics.set_parameters(parameters);
    if (scenario.response_limit) {
        physics.set_max_response_iterations(*scenario.response_limit);
    }
    physics.set_serve_on_empty(scenario.serve_on_empty);
    epic::game::apply_scenario_pokes(physics, scenario.pokes);
}

std::string run_trace(ClassicPhysics& physics, const epic::game::Scenario& scenario) {
    applyScenario(physics, scenario);
    std::string output;
    for (std::uint32_t frame = 0; frame < scenario.frames; ++frame) {
        if (scenario.drain_mode == epic::game::DrainMode::stop &&
            physics.balls()[0].y >= epic::game::from_bits16(physics.data().drain_y)) {
            break;
        }
        physics.set_input(scenario.input(frame));
        physics.run_frame([&](const std::uint64_t current, const unsigned step,
                              const epic::game::StepReport& report) {
            output += epic::game::trace_record(current, step, physics, report);
        });
    }
    return output;
}

} // namespace

int main() {
    const char* environment = std::getenv("EPIC_PINBALL_DATA");
    const bool explicit_root = environment != nullptr && *environment != '\0';
    const fs::path root = explicit_root ? fs::path(environment) : fs::path(EPIC_SOURCE_DATA_DIR);
    std::error_code error;
    if (!fs::is_directory(root, error)) {
        if (explicit_root) {
            std::cerr << "EPIC_PINBALL_DATA is not a directory: " << root << '\n';
            return 1;
        }
        std::cout << "SKIP: no real data directory (set EPIC_PINBALL_DATA)\n";
        return 77;
    }

    std::optional<epic::core::DataDirectory> data;
    try {
        data.emplace(root);
    } catch (const std::exception& exception) {
        if (explicit_root) {
            std::cerr << "Cannot index EPIC_PINBALL_DATA: " << exception.what() << '\n';
            return 1;
        }
        std::cout << "SKIP: cannot index default data directory\n";
        return 77;
    }
    std::string missing;
    for (int table = 1; table <= 13 && missing.empty(); ++table) {
        for (const std::string_view suffix : {".EXE", ".DAT"}) {
            const std::string filename = "EP" + std::to_string(table) + std::string(suffix);
            if (data->find(filename) == nullptr) {
                missing = filename;
                break;
            }
        }
    }
    if (!missing.empty()) {
        if (explicit_root) {
            std::cerr << "EPIC_PINBALL_DATA is incomplete for EP1..EP13; missing " << missing << '\n';
            return 1;
        }
        std::cout << "SKIP: default data is incomplete for EP1..EP13; missing " << missing << '\n';
        return 77;
    }

    const char* oracle_environment = std::getenv("EPIC_PINBALL_ORACLE_DIR");
    const bool has_oracle = oracle_environment != nullptr && *oracle_environment != '\0';
    fs::path oracle_root;
    if (has_oracle) {
        oracle_root = fs::path(oracle_environment);
        for (int table = 1; table <= 13; ++table) {
            const fs::path table_root = oracle_root / ("EP" + std::to_string(table));
            for (const std::string_view filename : {"engine.json", "collision.json", "collision_idx.npy"}) {
                if (!fs::is_regular_file(table_root / filename, error)) {
                    std::cerr << "Explicit EPIC_PINBALL_ORACLE_DIR is incomplete; missing "
                              << (table_root / filename) << '\n';
                    return 1;
                }
            }
        }
    }

    int failures = 0;
    try {
        for (int table = 1; table <= 13; ++table) {
            run_test("EP" + std::to_string(table) +
                         (table == 1 ? " runtime loader and documented constants"
                                     : ((table == 2 || table == 7 || table == 13) ? " bounded sandbox loader and constants"
                                                                    : " common data (data_only)")),
                     [&, table] {
                         const auto assets = epic::engine::load_table_assets(*data, table);
                         const auto physics = epic::engine::load_physics_data(assets);
                         expect(physics.table == table && physics.source_sha256 == assets.version.actual_sha256,
                                "Source identity mismatch");
                         expect(physics.initial_collision_buffer.size() == 128000,
                                "Collision buffer is not 128000 bytes");
                         epic::engine::validate_physics_data(physics);
                         static constexpr std::array<std::string_view, 21> common{
                             "playfield", "parameters", "integration", "gravity", "timing", "probe_ring",
                             "normals", "pushout", "wall_luts", "occlusion_luts", "ball", "flippers",
                             "flipper_contact", "flipper_kick", "nudge_impulse", "kicker", "drain",
                             "nudge", "ball_ball", "ball_slots", "provenance"};
                         for (const auto field : common) {
                             expect(physics.has_loaded_data(field),
                                    "Common field was not loaded: " + std::string(field));
                         }
                         if (table == 1) {
                             expect(physics.capabilities.level == epic::engine::PhysicsValidationLevel::ep1_validated,
                                    "EP1 lost its scenario validation level");
                             check_strict_ep1(physics, assets);
                             expect(physics.capabilities.validated_table == 1,
                                    "EP1 validated-table identity mismatch");
                         } else if (table == 2 || table == 13) {
                             expect(physics.capabilities.level ==
                                        epic::engine::PhysicsValidationLevel::sandbox_validated,
                                    "Approved sandbox table lost sandbox_validated");
                             expect(physics.capabilities.validated_table == table,
                                    "Sandbox validated-table identity mismatch");
                             static_cast<void>(ClassicPhysics(physics));
                         } else if (table == 7) {
                             expect(physics.capabilities.level == epic::engine::PhysicsValidationLevel::sandbox_validated &&
                                        physics.capabilities.validated_table == 7 &&
                                        std::string_view(physics.capabilities.validated_scope) ==
                                            epic::engine::ep7_flat_wall_scope,
                                    "EP7 bounded identity/scope mismatch");
                             std::string refusal;
                             try {
                                 static_cast<void>(ClassicPhysics(physics));
                             } catch (const std::invalid_argument& exception) {
                                 refusal = exception.what();
                             }
                             expect(refusal.find("flat_wall_only") != std::string::npos,
                                    "EP7 default construction did not require the explicit flat-wall scope");
                             static_cast<void>(ClassicPhysics(
                                 physics, ClassicPhysics::ExecutionScope::flat_wall_only));
                         } else {
                             expect(physics.capabilities.level == epic::engine::PhysicsValidationLevel::data_only,
                                    "EP3..EP6/EP8..EP12 table was not marked data_only");
                             expect(physics.capabilities.validated_table == 0,
                                    "data_only table retained a validated-table identity");
                             expect(!physics.capabilities.required_unvalidated_features.empty(),
                                    "data_only table has no explicit unvalidated capabilities");
                             std::string refusal;
                             try {
                                 static_cast<void>(ClassicPhysics(physics));
                             } catch (const std::invalid_argument& exception) {
                                 refusal = exception.what();
                             }
                             expect(refusal.find("data_only") != std::string::npos &&
                                        refusal.find("Required capabilities not validated") != std::string::npos &&
                                        refusal.find(physics.capabilities.required_unvalidated_features.front()) !=
                                            std::string::npos,
                                    "ClassicPhysics did not refuse data_only data with its missing capabilities");
                         }
                         // The ramps of these tables add to gravity, and the original takes 1 off at each
                         // frame: kept at its full value, the ball falls back before the top.
                         const bool heavy_ramps = table == 1 || table >= 9;
                         expect(physics.has_extra_gravity == heavy_ramps &&
                                    physics.gravity_extra_decay == heavy_ramps,
                                "Extra ramp gravity and its per-frame decay do not match the original code");
                         if (table == 7) {
                             expect(physics.has_loaded_data("gravity.slots") &&
                                        physics.has_loaded_data("drain.slots") &&
                                        physics.has_loaded_data("drain.serve_when_empty") &&
                                        physics.has_loaded_data("serve.layer") &&
                                        physics.has_loaded_data("plunger.lane_layer_test"),
                                    "EP7 decoded provenance fields are incomplete");
                             expect(physics.gravity_slots == 5 && !physics.gravity_extra_decay &&
                                        physics.gravity_terms.empty() && physics.rule_variables.empty() &&
                                        physics.integration.collision_y_limit == 384 && physics.drain_y == 399 &&
                                        physics.drain.slots == 5 && physics.drain.serve_when_empty_present &&
                                        physics.drain.serve_when_empty == 5 && !physics.drain.transfer.available &&
                                        physics.serve.has_layer_override && physics.serve.layer == 0 &&
                                        physics.plunger.lane_layer_test_known && physics.plunger.lane_layer_test,
                                    "EP7 decoded metadata values differ from the static evidence");
                             expect(std::find(physics.provenance.begin(), physics.provenance.end(),
                                              "gravity.slots.cs=0x117a") != physics.provenance.end() &&
                                        std::find(physics.provenance.begin(), physics.provenance.end(),
                                                 "drain.slots.cs=0x9be") != physics.provenance.end() &&
                                        std::find(physics.provenance.begin(), physics.provenance.end(),
                                                 "drain.serve_when_empty.cs=0x9ff") != physics.provenance.end(),
                                    "EP7 instruction provenance is missing or incorrect");
                         }
                         if (table == 8) {
                             expect(has_unavailable(physics, "plunger.charge") &&
                                        has_unavailable(physics, "plunger.lane") &&
                                        has_unavailable(physics, "plunger.launch") &&
                                        has_unavailable(physics, "serve") && has_unavailable(physics, "nudge.lane"),
                                    "EP8 common-data gaps are not explicit");
                             expect(has_feature(physics, "plunger.launch_flag") &&
                                        has_feature(physics, "wall.dynamic_thresholds") &&
                                        has_feature(physics, "occlusion.dynamic_thresholds") &&
                                        has_feature(physics, "main_loop.magnet") &&
                                        has_feature(physics, "main_loop.transport") &&
                                        has_feature(physics, "main_loop.toy_shapes"),
                                    "EP8 required capabilities are incomplete");
                         } else {
                             expect(physics.has_loaded_data("plunger.charge") &&
                                        physics.has_loaded_data("plunger.lane") &&
                                        physics.has_loaded_data("serve") && physics.has_loaded_data("nudge.lane"),
                                    "Common plunger/serve/nudge fields are missing");
                         }
                         if (table == 2) {
                             expect(has_feature(physics, "sensors.sprite_mask") &&
                                        has_feature(physics, "sensors.and.table_rules"),
                                    "EP2 out-of-scope sensor/rule limitations are not explicit");
                             expect(physics.serve.has_layer_override && physics.serve.layer == 1 &&
                                        physics.serve.skip_ball_lost_fade && physics.initial_balls[0].active == 1 &&
                                        physics.initial_balls[0].layer == 1 && physics.initial_balls[0].x == 284 &&
                                        physics.initial_balls[0].y == 338,
                                    "EP2 initial/serve layer state mismatch");
                             expect(physics.plunger.lane_layer_test_known && !physics.plunger.lane_layer_test,
                                    "EP2 plunger must charge on layer 1");
                             expect(physics.drain.slots == 5 && physics.drain.serve_when_empty == 5 &&
                                        !physics.drain.clear_layer_on_drain && physics.drain.transfer.available &&
                                        physics.drain.transfer.from_slots == std::array<std::uint8_t, 2>{1, 2} &&
                                        physics.drain.transfer.to_slot == 0 && physics.drain.transfer.copy_x &&
                                        physics.drain.transfer.copy_y && physics.drain.transfer.copy_vx &&
                                        physics.drain.transfer.copy_vy &&
                                        physics.drain.transfer.source_active_after == 0 &&
                                        physics.drain.transfer.has_rule_variable &&
                                        physics.drain.transfer.rule_variable == 0x0171,
                                    "EP2 drain/transfer data mismatch");
                             expect(physics.rule_variables.size() == 1 &&
                                        physics.rule_variables[0].address == 0x0171 &&
                                        physics.rule_variables[0].size == 1 &&
                                        physics.rule_variables[0].initial == 0,
                                    "EP2 auxiliary DS 0x0171 storage mismatch");
                             expect(physics.kicker_path.has_active_max && physics.kicker_path.active_max == 208 &&
                                        physics.kicker_path.cooling_contact && !physics.kicker_path.contact_on_fire &&
                                        physics.kicker_path.windows.size() == 2 &&
                                        physics.kicker_path.windows[0].coord == epic::engine::KickerWindowCoord::x &&
                                        physics.kicker_path.windows[0].no_contact_if ==
                                            epic::engine::KickerWindowBranch::above &&
                                        physics.kicker_path.windows[0].value == 260 &&
                                        physics.kicker_path.windows[1].coord == epic::engine::KickerWindowCoord::y &&
                                        physics.kicker_path.windows[1].no_contact_if ==
                                            epic::engine::KickerWindowBranch::below &&
                                        physics.kicker_path.windows[1].value == 75,
                                    "EP2 kicker probe path mismatch");
                             expect(physics.kicker_hit.requires_layer0 &&
                                        physics.kicker_hit.has_kick_constant_when_y_at_least &&
                                        physics.kicker_hit.kick_constant_y == 200 &&
                                        physics.kicker_hit.kick_constant == 6 &&
                                        physics.kicker_cooldown_frames == 2 && physics.kicker_tilt_disables,
                                    "EP2 kicker handler mismatch");
                         }
                         if (table == 13) {
                             expect(physics.capabilities.validated_table == 13 &&
                                         !physics.capabilities.validated_scope.empty() &&
                                         has_feature(physics, "sensors.lockout_per_ball") &&
                                        !has_feature(physics, "gravity.slots") &&
                                         physics.gravity_slots == 3 && physics.gravity_extra_decay &&
                                         physics.integration.collision_y_limit == 381 &&
                                         physics.plunger.step == 20 && physics.plunger.maximum == 800 &&
                                         !physics.plunger.add_while_equal &&
                                         has_feature(physics, "sensors.and.table_rules") &&
                                        has_feature(physics, "flipper_kick.upper_kick.unreachable") &&
                                         has_feature(physics, "kicker.kick_override.unreachable") &&
                                         !has_feature(physics, "gravity.extra_decay") &&
                                         !has_feature(physics, "flippers.second_row_outlines"),
                                    "EP13 limited capabilities/constants are incomplete");
                         }

                         if (has_oracle) {
                             const fs::path table_root = oracle_root / ("EP" + std::to_string(table));
                             epic::game::json::Limits limits;
                             limits.maximum_bytes = 16U * 1024U * 1024U;
                             limits.maximum_nodes = 1000000;
                             limits.maximum_container_elements = 1000000;
                             const auto engine = epic::game::json::parse_file(table_root / "engine.json", limits);
                             const auto collision = epic::game::json::parse_file(table_root / "collision.json", limits);
                             compare_engine_oracle(physics, engine);
                             compare_collision_oracle(physics, collision);
                             if (table == 2 && fs::is_regular_file(table_root / "rules.json")) {
                                 const auto rules = epic::game::json::parse_file(table_root / "rules.json", limits);
                                 const auto& variable = at(rules, {"vars", "v0171"});
                                 expect(hex_integer(*variable.find("addr")) == 0x0171 &&
                                            physics.rule_variables.size() == 1 &&
                                            physics.rule_variables[0].address == 0x0171,
                                        "EP2 rules.json DS 0x0171 address mismatch");
                                 expect_integer(*variable.find("size"), physics.rule_variables[0].size,
                                                "EP2 rules.json DS 0x0171 size");
                                 expect_integer(*variable.find("init"), physics.rule_variables[0].initial,
                                                "EP2 rules.json DS 0x0171 initial value");
                             }
                             expect(read_npy(table_root / "collision_idx.npy", epic::engine::physics_playfield_size) ==
                                        physics.initial_collision_buffer,
                                    "collision_idx.npy differs from the runtime startup buffer");
                         }
                     }, failures);
        }
        if (!has_oracle) {
            std::cout << "[INFO] EPIC_PINBALL_ORACLE_DIR is not set; local derived-oracle comparison not run\n";
        }

        run_test("EP1 flat_wall_hit documented contact golden", [&] {
            // tools/emu/scenarios/flat_wall_hit.json documents first contact k=25.
            const auto scenario = epic::game::parse_scenario(R"json(
                {"name":"flat_wall_hit","table":1,"frames":120,
                 "ball":{"x":82,"y":200,"xf":0,"yf":0,"vx":-300,"vy":0},"inputs":[]}
            )json");
            const auto assets = epic::engine::load_table_assets(*data, 1);
            ClassicPhysics physics(epic::engine::load_physics_data(assets));
            const std::string trace = run_trace(physics, scenario);
            bool found = false;
            std::size_t position = 0;
            while (position < trace.size()) {
                const std::size_t end = trace.find('\n', position);
                expect(end != std::string::npos, "Unterminated flat-wall trace record");
                const auto record = epic::game::json::parse(std::string_view(trace).substr(position, end - position));
                const Value* contact = record.find("k");
                if (contact != nullptr && contact->is(epic::game::json::Type::number)) {
                    expect_integer(*contact, 25, "flat_wall_hit first contact");
                    found = true;
                    break;
                }
                position = end + 1U;
            }
            expect(found, "flat_wall_hit produced no contact direction");
        }, failures);

        run_test("EP7 M2f flat-wall bounded contact and repeat determinism", [&] {
            const auto scenario = epic::game::parse_scenario_file(
                fs::path(EPIC_SOURCE_SCENARIO_DIR) / "ep7-flat-wall.json");
            const auto assets = epic::engine::load_table_assets(*data, 7);
            const auto physics_data = epic::engine::load_physics_data(assets);
            std::string refusal;
            try {
                static_cast<void>(ClassicPhysics(physics_data));
            } catch (const std::invalid_argument& exception) {
                refusal = exception.what();
            }
            expect(refusal.find("flat_wall_only") != std::string::npos,
                   "EP7 default construction did not refuse the missing opt-in");
            ClassicPhysics first(physics_data, ClassicPhysics::ExecutionScope::flat_wall_only);
            ClassicPhysics second(physics_data, ClassicPhysics::ExecutionScope::flat_wall_only);
            first.reset_to_rest();
            second.reset_to_rest();
            const std::string first_trace = run_trace(first, scenario);
            const std::string second_trace = run_trace(second, scenario);
            expect(first_trace == second_trace, "EP7 repeated port traces differ");
            // Port-only LF regression hash, not an original-execution golden.
            // Native Windows text files use CRLF and therefore have a different raw hash.
            expect(epic::core::sha256(first_trace) ==
                       "e2e982293e9b36700061d634e246b4f75c1e37dbccd222c495f767099f3f285b",
                   "EP7 normalized port trace SHA-256 changed");
            expect(std::count(first_trace.begin(), first_trace.end(), '\n') == 6,
                   "EP7 M2f scenario did not emit exactly six records");
            std::size_t position = 0;
            std::size_t index = 0;
            while (position < first_trace.size()) {
                const std::size_t end = first_trace.find('\n', position);
                expect(end != std::string::npos, "Unterminated EP7 trace record");
                const auto record = epic::game::json::parse(
                    std::string_view(first_trace).substr(position, end - position));
                const Value* extra = record.find("extra");
                expect(extra != nullptr, "EP7 record has no extra state");
                expect_integer(*record.find("frame"), static_cast<std::int64_t>(index / 3U),
                               "EP7 record frame");
                expect_integer(*record.find("step"), static_cast<std::int64_t>(index % 3U),
                               "EP7 record step");
                expect(record.find("collided") &&
                           record.find("collided")->boolean_value() == (index == 5U),
                       "EP7 contact flag is on the wrong record");
                const Value* contact = record.find("k");
                if (index == 5U) {
                    expect(contact && contact->is(epic::game::json::Type::number),
                           "EP7 sixth record has no numeric contact");
                    expect_integer(*contact, 25, "EP7 first contact direction");
                } else {
                    expect(contact && contact->is(epic::game::json::Type::null),
                           "EP7 pre-contact record has a contact direction");
                }
                expect_integer(*record.find("left_flipper_pos"), 9, "EP7 left rest flipper");
                expect_integer(*record.find("right_flipper_pos"), 9, "EP7 right rest flipper");
                expect_integer(*extra->find("table"), 7, "EP7 trace table");
                expect_integer(*extra->find("validated_table"), 7, "EP7 trace validated table");
                expect(extra->find("validation") &&
                           extra->find("validation")->string() == "sandbox_validated",
                       "EP7 trace validation label");
                expect(extra->find("scope") &&
                           std::string_view(extra->find("scope")->string()) == epic::engine::ep7_flat_wall_scope,
                       "EP7 trace scope label");
                expect(extra->find("rule_vars") == nullptr,
                       "EP7 trace invented auxiliary drain variables");
                expect_integer(*extra->find("layer"), 0, "EP7 record layer");
                expect_integer(*extra->find("active"), 1, "EP7 record active");
                expect_integer(*extra->find("kick"), 0, "EP7 record kick");
                expect_integer(*extra->find("flipper_contact"), 0, "EP7 record flipper contact");
                expect_integer(*extra->find("plunger_charge"), 0, "EP7 record plunger charge");
                expect_integer(*extra->find("serve_delay"), 0, "EP7 record serve delay");
                expect_integer(*extra->find("ball_ball_responses"), 0, "EP7 record ball-ball responses");
                expect_integer(*extra->find("loop_guard"), 0, "EP7 record loop guard");
                expect_integer(*extra->find("loop_guard_trips_total"), 0, "EP7 total loop guard");
                expect_integer(*extra->find("divide_faults"), 0, "EP7 record divide faults");
                if (index == 5U) {
                    expect(at(*extra, {"responses"}).integer() >= 1,
                           "EP7 contact has no wall response");
                    const auto& directions = at(*extra, {"k_all"}).array();
                    expect(!directions.empty() && directions.front().integer() == 25,
                           "EP7 k_all does not contain the documented contact");
                }
                position = end + 1U;
                ++index;
            }
            expect(index == 6U, "EP7 record count mismatch");
        }, failures);

        run_test("EP1 documented scenario repeated trace determinism", [&] {
            const auto scenario = epic::game::parse_scenario(R"json(
                {"table":1,"frames":12,"ball":{"active":1,"x":284,"y":336,"vx":0,"vy":0,"xf":0,"yf":0},
                 "inputs":[4,4,4,4,1,1,1,1,2,2,8,0],"on_drain":"continue","mode":"physics"}
            )json");
            const auto assets = epic::engine::load_table_assets(*data, 1);
            const auto physics_data = epic::engine::load_physics_data(assets);
            ClassicPhysics first(physics_data);
            ClassicPhysics second(physics_data);
            const std::string first_trace = run_trace(first, scenario);
            const std::string second_trace = run_trace(second, scenario);
            expect(first_trace == second_trace, "Identical EP1 scenario traces differ");
            expect(std::count(first_trace.begin(), first_trace.end(), '\n') == 36,
                   "EP1 12-frame scenario did not emit 36 step records");
            const std::size_t end = first_trace.find('\n');
            expect(end != std::string::npos, "EP1 trace has no complete first record");
            const auto record = epic::game::json::parse(std::string_view(first_trace).substr(0, end));
            expect(record.find("frame") && record.find("step") && record.find("ball") && record.find("extra"),
                   "EP1 trace record lacks required fields");
        }, failures);
    } catch (const std::exception& exception) {
        std::cerr << "Real physics test setup failed: " << exception.what() << '\n';
        return 1;
    }

    if (failures != 0) {
        std::cerr << failures << " real physics checks failed\n";
        return 1;
    }
    std::cout << "EP1/EP2/EP7-flat-wall/limited-EP13 bounded checks and EP1..EP13 loader checks passed"
              << (has_oracle ? " with local oracles; EP3..EP6/EP8..EP12 remain data_only" : "") << '\n';
    return 0;
}
