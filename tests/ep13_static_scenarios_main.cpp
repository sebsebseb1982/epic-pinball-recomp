// External static scenarios are read at runtime and never copied into the repo.
// Expected invariants come from scenario descriptions and measured real-data
// ranges; no expected trace/oracle file is embedded. In-memory traces use LF.
#include "core/data_locator.h"
#include "core/sha256.h"
#include "engine/physics_data.h"
#include "engine/table_assets.h"
#include "game/classic_physics.h"
#include "game/json.h"
#include "game/scenario.h"
#include "game/trace.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

namespace {

namespace fs = std::filesystem;
using epic::game::json::Value;

struct Summary {
    std::size_t records = 0;
    std::uint32_t maximum_charge = 0;
    std::int16_t minimum_y = std::numeric_limits<std::int16_t>::max();
    std::int16_t minimum_vy = std::numeric_limits<std::int16_t>::max();
    bool found_contact = false;
    std::uint64_t first_contact_frame = 0;
    unsigned first_contact_step = 0;
    std::uint8_t first_contact_k = 0;
    std::uint8_t first_contact_kick = 0;
    std::uint8_t first_contact_flipper = 0;
    std::int16_t first_contact_y = 0;
};

void expect(const bool condition, const std::string& message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

const Value& at(const Value& root, const std::initializer_list<std::string_view> path) {
    const Value* current = &root;
    for (const std::string_view key : path) {
        current = current->find(key);
        if (current == nullptr) {
            throw std::runtime_error("EP13 trace is missing field: " + std::string(key));
        }
    }
    return *current;
}

Summary summarize(const std::string& trace) {
    Summary result;
    std::size_t position = 0;
    while (position < trace.size()) {
        const std::size_t end = trace.find('\n', position);
        expect(end != std::string::npos, "Unterminated EP13 JSONL record");
        const auto record = epic::game::json::parse(std::string_view(trace).substr(position, end - position));
        expect(at(record, {"extra", "table"}).integer() == 13, "EP13 trace table mismatch");
        expect(at(record, {"extra", "validation"}).string() == "sandbox_validated",
               "EP13 trace validation level mismatch");
        expect(at(record, {"extra", "validated_table"}).integer() == 13,
               "EP13 trace validated_table mismatch");
        expect(at(record, {"extra", "scope"}).string().starts_with("EP13 limited sandbox:"),
               "EP13 trace limited scope is missing");
        ++result.records;
        result.maximum_charge = std::max(result.maximum_charge,
                                         static_cast<std::uint32_t>(at(record, {"extra", "plunger_charge"}).integer()));
        result.minimum_y = static_cast<std::int16_t>(
            std::min<std::int64_t>(result.minimum_y, at(record, {"ball", "y"}).integer()));
        result.minimum_vy = static_cast<std::int16_t>(
            std::min<std::int64_t>(result.minimum_vy, at(record, {"ball", "vy"}).integer()));
        const Value* contact = record.find("k");
        if (!result.found_contact && contact != nullptr && contact->is(epic::game::json::Type::number)) {
            result.found_contact = true;
            result.first_contact_frame = at(record, {"frame"}).integer();
            result.first_contact_step = static_cast<unsigned>(at(record, {"step"}).integer());
            result.first_contact_k = static_cast<std::uint8_t>(contact->integer());
            result.first_contact_kick = static_cast<std::uint8_t>(at(record, {"extra", "kick"}).integer());
            result.first_contact_flipper =
                static_cast<std::uint8_t>(at(record, {"extra", "flipper_contact"}).integer());
            result.first_contact_y = static_cast<std::int16_t>(at(record, {"ball", "y"}).integer());
        }
        position = end + 1U;
    }
    return result;
}

void apply_scenario(epic::game::ClassicPhysics& physics, const epic::game::Scenario& scenario) {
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

std::string run_scenario(const epic::engine::PhysicsData& data, const fs::path& path) {
    const auto scenario = epic::game::parse_scenario_file(path);
    expect(scenario.table == 13 && scenario.frames_present, "Static EP13 scenario table/frames mismatch");
    epic::game::ClassicPhysics physics(data);
    apply_scenario(physics, scenario);
    std::string trace;
    for (std::uint32_t frame = 0; frame < scenario.frames; ++frame) {
        if (scenario.drain_mode == epic::game::DrainMode::stop &&
            physics.balls()[0].y >= epic::game::from_bits16(physics.data().drain_y)) {
            break;
        }
        physics.set_input(scenario.input(frame));
        physics.run_frame([&](const std::uint64_t current, const unsigned step,
                              const epic::game::StepReport& report) {
            trace += epic::game::trace_record(current, step, physics, report);
        });
    }
    return trace;
}

int skip(const std::string& message) {
    std::cout << "SKIP: " << message << '\n';
    return 77;
}

} // namespace

int main() {
    try {
        const char* data_environment = std::getenv("EPIC_PINBALL_DATA");
        const bool explicit_data = data_environment != nullptr && *data_environment != '\0';
        const fs::path data_root = explicit_data ? fs::path(data_environment) : fs::path(EPIC_SOURCE_DATA_DIR);
        std::error_code error;
        if (!fs::is_directory(data_root, error)) {
            return explicit_data ? 1 : skip("real data directory is absent");
        }
        const epic::core::DataDirectory data(data_root);
        for (const std::string_view filename : {"EP13.EXE", "EP13.DAT", "ID13.DAT"}) {
            if (data.find(filename) == nullptr) {
                return explicit_data ? 1 : skip("real EP13 data is incomplete: " + std::string(filename));
            }
        }
        const auto assets = epic::engine::load_table_assets(data, 13);
        const auto physics_data = epic::engine::load_physics_data(assets);
        expect(physics_data.capabilities.level == epic::engine::PhysicsValidationLevel::sandbox_validated &&
                   physics_data.capabilities.validated_table == 13,
               "Real EP13 data is not limited sandbox_validated for table 13");
        static_cast<void>(epic::game::ClassicPhysics(physics_data));
        std::cout << "[PASS] real EP13 loader constructs only the limited sandbox\n";

        const char* scenario_environment = std::getenv("EPIC_PINBALL_EP13_SCENARIO_DIR");
        if (scenario_environment == nullptr || *scenario_environment == '\0') {
            std::cout << "[INFO] EPIC_PINBALL_EP13_SCENARIO_DIR is not set; external static scenarios not run\n";
            return 0;
        }
        const fs::path scenario_root(scenario_environment);
        if (!fs::is_directory(scenario_root, error)) {
            throw std::runtime_error("EPIC_PINBALL_EP13_SCENARIO_DIR is not a directory: " +
                                     scenario_root.string());
        }
        const auto run = [&](const std::string& name) {
            const fs::path path = scenario_root / (name + ".json");
            expect(fs::is_regular_file(path), "Missing static EP13 scenario: " + path.string());
            const std::string trace = run_scenario(physics_data, path);
            const auto summary = summarize(trace);
            expect(summary.records != 0, "Static EP13 scenario emitted no records: " + name);
            expect(run_scenario(physics_data, path) == trace, "Repeated EP13 scenario trace differs: " + name);
            std::cout << "[PASS] " << name << " records=" << summary.records << " sha256-lf="
                      << epic::core::sha256(std::string_view(trace)) << '\n';
            return summary;
        };

        const auto flat = run("flat_wall_hit");
        expect(flat.found_contact && flat.first_contact_frame == 2 && flat.first_contact_step == 1 &&
                   flat.first_contact_k == 25 && flat.first_contact_kick == 0 &&
                   flat.first_contact_flipper == 0,
               "EP13 flat_wall_hit plain-wall proof mismatch");

        const auto plunger = run("plunger_launch");
        expect(plunger.maximum_charge == 800 && plunger.minimum_y == 107 && plunger.minimum_vy < 0,
               "EP13 plunger_launch exact-800/release/highest-y proof mismatch");

        const auto flipper = run("left_flipper_shot");
        expect(flipper.found_contact && flipper.first_contact_frame == 24 && flipper.first_contact_step == 2 &&
                   flipper.first_contact_k == 36 && flipper.first_contact_flipper == 1 &&
                   flipper.first_contact_y >= 339 && flipper.minimum_vy == -292,
               "EP13 reachable left-flipper response proof mismatch");
        // This exercises only the reachable ordinary response at y>=339. It does
        // not validate the side/top/upper-kick branches, which remain limitations.

        const auto bumper = run("bumper_hit");
        expect(bumper.found_contact && bumper.first_contact_frame == 0 && bumper.first_contact_step == 2 &&
                   bumper.first_contact_k == 3 && bumper.first_contact_kick == 5,
               "EP13 ordinary bumper response proof mismatch");
        // No y>=360 kick-override branch is exercised or claimed here.

        const fs::path full_mode = scenario_root / "fidelity" / "serve_idle.json";
        if (fs::is_regular_file(full_mode)) {
            bool refused = false;
            try {
                static_cast<void>(epic::game::parse_scenario_file(full_mode));
            } catch (const std::invalid_argument&) {
                refused = true;
            }
            expect(refused, "EP13 full-mode scenario was not refused by the physics-only parser");
            std::cout << "[PASS] EP13 full-mode serve_idle refused; no sensor/rule simulation substituted\n";
        }
        std::cout << "Four external EP13 physics scenarios passed; lockout/sensors/rules and "
                     "unreachable branches remain unvalidated\n";
        return 0;
    } catch (const std::exception& exception) {
        std::cerr << "EP13 static scenario test failed: " << exception.what() << '\n';
        return 1;
    }
}
