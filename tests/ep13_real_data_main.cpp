// Real-data proofs for the deliberately limited EP13 sandbox. No oracle file is
// read or copied: ranges are measured from the runtime loader's real collision
// data. Unreachable branches remain limitations, not dynamic validations.
#include "core/data_locator.h"
#include "engine/physics_data.h"
#include "engine/table_assets.h"
#include "game/classic_physics.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <iostream>
#include <limits>
#include <map>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>

namespace {

namespace fs = std::filesystem;
using epic::engine::PhysicsData;

struct StaticProof {
    int maximum_active_y = -1;
    int minimum_probe_row = 0;
    int minimum_flipper_contact_y = 0;
};

void expect(const bool condition, const std::string& message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

bool has_feature(const PhysicsData& data, const std::string_view feature) {
    return std::any_of(data.capabilities.required_unvalidated_features.begin(),
                       data.capabilities.required_unvalidated_features.end(),
                       [&](const std::string& candidate) { return candidate == feature; });
}

StaticProof check_static_scope(const PhysicsData& data) {
    expect(data.capabilities.level == epic::engine::PhysicsValidationLevel::sandbox_validated &&
               data.capabilities.validated_table == 13 && !data.capabilities.validated_scope.empty(),
           "EP13 limited validated-table identity/scope mismatch");
    expect(data.gravity_slots == 3 && data.gravity_extra_decay && data.has_extra_gravity &&
               data.extra_gravity_variable == 0x377d && data.extra_gravity_initial == 0 &&
               data.has_loaded_data("gravity.slots") && data.has_loaded_data("gravity.extra_decay") &&
               data.has_loaded_data("gravity.rule_variables"),
           "EP13 gravity slots/decay provenance mismatch");
    expect(data.rule_variables.size() == 1 && data.rule_variables[0].address == 0x377d &&
               data.rule_variables[0].size == 2 && data.rule_variables[0].initial == 0,
           "EP13 extra-gravity auxiliary word mismatch");
    expect(data.integration.collision_y_limit == 381 && data.integration.collision_y_limit != 384 &&
               data.drain_y == 399,
           "EP13 collision/drain boundaries must be 381/399, not 384");
    expect(data.drain.slots == 5 && data.drain.serve_when_empty_present &&
               data.drain.serve_when_empty == 5 && !data.drain.transfer.available &&
               data.has_loaded_data("drain.slots") && data.has_loaded_data("drain.serve_when_empty"),
           "EP13 standard five-slot drain/serve mismatch");
    expect(data.plunger.step == 20 && data.plunger.maximum == 800 && !data.plunger.add_while_equal &&
               data.plunger.lane_minimum_x == 280 && data.plunger.lane_minimum_y == 220 &&
               data.plunger.lane_layer_test_known && data.plunger.lane_layer_test,
           "EP13 step-20/max-800 jae plunger/lane mismatch");

    std::size_t outline_count = 0;
    for (const auto& flipper : data.flippers) {
        expect(flipper.has_second_row && flipper.second_row == 320,
               "EP13 flipper second row is not +320");
        for (const auto& outline : flipper.outlines) {
            ++outline_count;
            expect(!outline.empty() && outline.size() % 2 == 0, "EP13 outline is not two-row pairs");
            const auto unique = epic::game::ClassicPhysics::unique_outline_offsets(outline);
            const std::set<std::uint32_t> expected_unique(outline.begin(), outline.end());
            expect(unique.size() == expected_unique.size() && std::is_sorted(unique.begin(), unique.end()),
                   "EP13 redraw offset deduplication mismatch");
            std::map<std::uint32_t, std::size_t> first_row_multiplicity;
            std::map<std::uint32_t, std::size_t> second_row_multiplicity;
            for (std::size_t index = 0; index < outline.size(); index += 2) {
                expect(outline[index + 1] == outline[index] + 320U,
                       "EP13 outline second row differs from base+320");
                expect(outline[index] < data.initial_collision_buffer.size() &&
                           outline[index + 1] < data.initial_collision_buffer.size(),
                       "EP13 outline offset lies outside the collision buffer");
                ++first_row_multiplicity[outline[index]];
                ++second_row_multiplicity[outline[index + 1]];
            }
            expect(first_row_multiplicity.size() == second_row_multiplicity.size(),
                   "EP13 two-row expansion changed unique pixel counts");
            for (const auto& [offset, count] : first_row_multiplicity) {
                const auto second = second_row_multiplicity.find(offset + 320U);
                expect(second != second_row_multiplicity.end() && second->second == count,
                       "EP13 two-row expansion added or lost a source-pixel repetition");
            }
        }
    }
    expect(outline_count == data.flippers.size() * epic::engine::physics_flipper_angle_count,
           "EP13 outline angle count mismatch");
    expect(data.has_loaded_data("flippers.second_row_outlines"), "EP13 second-row data is not marked loaded");

    StaticProof proof;
    for (std::size_t level = 0; level < data.wall_classes.size(); ++level) {
        for (std::size_t offset = 0; offset < data.initial_collision_buffer.size(); ++offset) {
            const auto classification = data.wall_classes[level][data.initial_collision_buffer[offset]];
            if (classification == epic::engine::WallClass::active ||
                classification == epic::engine::WallClass::active_conditional) {
                proof.maximum_active_y = std::max(proof.maximum_active_y, static_cast<int>(offset / 320U));
            }
        }
    }
    proof.minimum_probe_row = std::numeric_limits<int>::max();
    for (const std::uint16_t offset : data.probe_offsets) {
        proof.minimum_probe_row = std::min(proof.minimum_probe_row, static_cast<int>(offset / 320U));
    }
    expect(proof.maximum_active_y == 344 && proof.minimum_probe_row == 0,
           "EP13 active pixels no longer prove the documented y<=344 range");
    // kick_override compares ball y with 360. With nonnegative probe rows, an
    // active contact cannot have ball y above max(active_pixel_y)-min(probe_row).
    expect(proof.maximum_active_y - proof.minimum_probe_row < 360,
           "EP13 kick override min_y=360 is not statically unreachable");

    proof.minimum_flipper_contact_y = std::numeric_limits<int>::max();
    for (const auto& flipper : data.flippers) {
        for (const auto& outline : flipper.outlines) {
            for (const std::uint32_t offset : outline) {
                const int pixel_y = static_cast<int>(offset / 320U);
                for (const std::uint16_t probe : data.probe_offsets) {
                    proof.minimum_flipper_contact_y =
                        std::min(proof.minimum_flipper_contact_y, pixel_y - static_cast<int>(probe / 320U));
                }
            }
        }
    }
    expect(proof.minimum_flipper_contact_y == 339 && data.flipper_kick.has_side_min_y &&
               data.flipper_kick.side_min_y == 300 && data.flipper_kick.has_top_min_y &&
               data.flipper_kick.top_min_y == 310,
           "EP13 lower-flipper contact/gate ranges changed");
    expect(proof.minimum_flipper_contact_y > data.flipper_kick.side_min_y &&
               proof.minimum_flipper_contact_y > data.flipper_kick.top_min_y,
           "EP13 side/top/upper-kick gates are not statically unreachable");

    expect(has_feature(data, "sensors.lockout_per_ball") && has_feature(data, "sensors.and.table_rules") &&
               has_feature(data, "flipper_kick.side_and_top_gates") &&
               has_feature(data, "flipper_kick.upper_kick") &&
               has_feature(data, "flipper_kick.upper_kick.unreachable") &&
               has_feature(data, "kicker.kick_override") &&
               has_feature(data, "kicker.kick_override.unreachable") &&
               has_feature(data, "kicker.cooldown_before_tilt") &&
               has_feature(data, "classic.main_loop.other_effects"),
           "EP13 limitations were incorrectly marked validated");
    expect(!has_feature(data, "gravity.slots") && !has_feature(data, "gravity.extra_decay") &&
               !has_feature(data, "flippers.second_row_outlines"),
           "Implemented EP13 scope remains incorrectly listed as unvalidated");
    return proof;
}

void check_outline_redraw(const PhysicsData& data) {
    for (std::size_t group = 0; group < data.flipper_groups.size(); ++group) {
        for (std::size_t angle = 0; angle < epic::engine::physics_flipper_angle_count; ++angle) {
            epic::game::ClassicPhysics physics(data);
            auto expected = data.initial_collision_buffer;
            const std::size_t old_angle = static_cast<std::size_t>(data.flipper_groups[group].initial_drawn);
            for (const auto& flipper : data.flippers) {
                if (flipper.group != group) {
                    continue;
                }
                for (const std::uint32_t offset :
                     epic::game::ClassicPhysics::unique_outline_offsets(flipper.outlines[old_angle])) {
                    expected[offset] = data.flipper_erase_value;
                }
                for (const std::uint32_t offset :
                     epic::game::ClassicPhysics::unique_outline_offsets(flipper.outlines[angle])) {
                    expected[offset] = data.flipper_groups[group].value;
                }
            }
            physics.set_flipper_angle(group, static_cast<int>(angle));
            expect(physics.collision_buffer() == expected,
                   "EP13 two-row redraw/erase mismatch at group " + std::to_string(group) +
                       " angle " + std::to_string(angle));
        }
    }
}

int skip(const std::string& message) {
    std::cout << "SKIP: " << message << '\n';
    return 77;
}

} // namespace

int main() {
    try {
        const char* environment = std::getenv("EPIC_PINBALL_DATA");
        const bool explicit_root = environment != nullptr && *environment != '\0';
        const fs::path root = explicit_root ? fs::path(environment) : fs::path(EPIC_SOURCE_DATA_DIR);
        std::error_code error;
        if (!fs::is_directory(root, error)) {
            return explicit_root ? 1 : skip("real data directory is absent");
        }
        const epic::core::DataDirectory data(root);
        for (const std::string_view filename : {"EP13.EXE", "EP13.DAT", "ID13.DAT"}) {
            if (data.find(filename) == nullptr) {
                return explicit_root ? 1 : skip("real EP13 data is incomplete: " + std::string(filename));
            }
        }
        const auto assets = epic::engine::load_table_assets(data, 13);
        const auto physics = epic::engine::load_physics_data(assets);
        static_cast<void>(epic::game::ClassicPhysics(physics));
        const auto proof = check_static_scope(physics);
        check_outline_redraw(physics);
        std::cout << "[PASS] EP13 real loader: validated_table=13 limited scope; gravity=3 decay=true "
                     "collision=381 drain=399 plunger=20/800 jae\n";
        std::cout << "[PASS] EP13 static reachability only: active_max_y=" << proof.maximum_active_y
                  << " kick_override_ball_y_max=" << proof.maximum_active_y - proof.minimum_probe_row
                  << "<360 flipper_contact_min_y=" << proof.minimum_flipper_contact_y
                  << ">300/310; gate/override branches remain unvalidated\n";
        std::cout << "[PASS] EP13 two-row redraw/erase: " << physics.flippers.size()
                  << " flippers x 10 angles, deduplicated writes, +320 multiplicity preserved, "
                     "in-buffer offsets and whole-buffer equality\n";
        return 0;
    } catch (const std::exception& exception) {
        std::cerr << "EP13 real-data test failed: " << exception.what() << '\n';
        return 1;
    }
}
