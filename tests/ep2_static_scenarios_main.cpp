// External static scenarios are read at runtime and never copied into the repo.
// Expected invariants come from their descriptions and the cited code paths;
// no expected trace/oracle file is embedded. In-memory traces use LF on all hosts.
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
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

namespace {

namespace fs = std::filesystem;
using epic::game::json::Value;

struct RunResult {
    epic::game::Scenario scenario;
    std::string trace;
};

struct Summary {
    std::size_t records = 0;
    std::size_t contacts = 0;
    std::size_t nonzero_kicks = 0;
    std::uint32_t maximum_charge = 0;
    bool all_layer1 = true;
    bool all_tilted = true;
    bool all_cooldown_zero = true;
    bool found_contact = false;
    std::uint64_t first_contact_frame = 0;
    unsigned first_contact_step = 0;
    std::uint8_t first_contact_kick = 0;
    std::uint8_t first_contact_cooldown = 0;
    std::uint64_t first_kick_frame = 0;
    std::uint8_t first_kick = 0;
    bool found_negative_vy = false;
    std::uint64_t first_negative_vy_frame = 0;
    std::uint8_t first_serve_delay = 0;
    std::uint16_t first_rule_address = 0;
    std::uint16_t first_rule_value = 0;
    std::array<std::array<std::int64_t, 8>, epic::engine::physics_ball_slot_count> first_balls{};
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
            throw std::runtime_error("EP2 trace is missing field: " + std::string(key));
        }
    }
    return *current;
}

template <typename Function>
void for_each_record(const std::string& trace, Function&& function) {
    std::size_t position = 0;
    while (position < trace.size()) {
        const std::size_t end = trace.find('\n', position);
        expect(end != std::string::npos, "Unterminated EP2 JSONL record");
        const auto record = epic::game::json::parse(std::string_view(trace).substr(position, end - position));
        function(record);
        position = end + 1U;
    }
}

Summary summarize(const std::string& trace) {
    Summary result;
    for_each_record(trace, [&](const Value& record) {
        expect(at(record, {"extra", "table"}).integer() == 2, "EP2 trace table mismatch");
        expect(at(record, {"extra", "validation"}).string() == "sandbox_validated",
               "EP2 trace validation level mismatch");
        const auto& extra = at(record, {"extra"});
        const auto& ball = at(record, {"ball"});
        if (result.records == 0) {
            result.first_serve_delay = static_cast<std::uint8_t>(at(extra, {"serve_delay"}).integer());
            const auto& balls = at(extra, {"balls"}).array();
            expect(balls.size() == result.first_balls.size(), "EP2 trace slot count mismatch");
            for (std::size_t slot = 0; slot < balls.size(); ++slot) {
                const auto& fields = balls[slot].array();
                expect(fields.size() == result.first_balls[slot].size(), "EP2 trace ball field count mismatch");
                for (std::size_t field = 0; field < fields.size(); ++field) {
                    result.first_balls[slot][field] = fields[field].integer();
                }
            }
            const auto& variables = at(extra, {"rule_vars"}).array();
            expect(variables.size() == 1, "EP2 trace auxiliary variable count mismatch");
            result.first_rule_address = static_cast<std::uint16_t>(at(variables[0], {"address"}).integer());
            result.first_rule_value = static_cast<std::uint16_t>(at(variables[0], {"value"}).integer());
        }
        ++result.records;
        result.all_layer1 = result.all_layer1 && at(extra, {"layer"}).integer() == 1;
        result.all_tilted = result.all_tilted && at(extra, {"tilted"}).integer() == 1;
        const auto cooldown = static_cast<std::uint8_t>(at(extra, {"kicker_cooldown"}).integer());
        result.all_cooldown_zero = result.all_cooldown_zero && cooldown == 0;
        result.maximum_charge = std::max(result.maximum_charge,
                                         static_cast<std::uint32_t>(at(extra, {"plunger_charge"}).integer()));
        const auto kick = static_cast<std::uint8_t>(at(extra, {"kick"}).integer());
        if (kick != 0) {
            if (result.nonzero_kicks == 0) {
                result.first_kick_frame = at(record, {"frame"}).integer();
                result.first_kick = kick;
            }
            ++result.nonzero_kicks;
        }
        const Value* contact = record.find("k");
        if (contact != nullptr && contact->is(epic::game::json::Type::number)) {
            ++result.contacts;
            if (!result.found_contact) {
                result.found_contact = true;
                result.first_contact_frame = at(record, {"frame"}).integer();
                result.first_contact_step = static_cast<unsigned>(at(record, {"step"}).integer());
                result.first_contact_kick = kick;
                result.first_contact_cooldown = cooldown;
            }
        }
        if (!result.found_negative_vy && at(ball, {"vy"}).integer() < 0) {
            result.found_negative_vy = true;
            result.first_negative_vy_frame = at(record, {"frame"}).integer();
        }
    });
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

RunResult run_scenario(const epic::engine::PhysicsData& data, const fs::path& path) {
    auto scenario = epic::game::parse_scenario_file(path);
    expect(scenario.table == 2 && scenario.frames_present, "Static EP2 scenario table/frames mismatch");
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
    return {std::move(scenario), std::move(trace)};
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
        epic::core::DataDirectory data(data_root);
        for (const std::string_view filename : {"EP2.EXE", "EP2.DAT", "ID2.DAT"}) {
            if (data.find(filename) == nullptr) {
                return explicit_data ? 1 : skip("real EP2 data is incomplete: " + std::string(filename));
            }
        }
        const auto assets = epic::engine::load_table_assets(data, 2);
        const auto physics_data = epic::engine::load_physics_data(assets);
        expect(physics_data.capabilities.level == epic::engine::PhysicsValidationLevel::sandbox_validated &&
                   physics_data.capabilities.validated_table == 2,
               "Real EP2 data is not sandbox_validated for table 2");
        static_cast<void>(epic::game::ClassicPhysics(physics_data));
        std::cout << "[PASS] real EP2 loader constructs only the bounded sandbox\n";

        const char* scenario_environment = std::getenv("EPIC_PINBALL_EP2_SCENARIO_DIR");
        if (scenario_environment == nullptr || *scenario_environment == '\0') {
            std::cout << "[INFO] EPIC_PINBALL_EP2_SCENARIO_DIR is not set; external static scenarios not run\n";
            return 0;
        }
        const fs::path scenario_root(scenario_environment);
        if (!fs::is_directory(scenario_root, error)) {
            throw std::runtime_error("EPIC_PINBALL_EP2_SCENARIO_DIR is not a directory: " +
                                     scenario_root.string());
        }

        const auto run = [&](const std::string& name) {
            const fs::path path = scenario_root / (name + ".json");
            expect(fs::is_regular_file(path), "Missing static EP2 scenario: " + path.string());
            auto result = run_scenario(physics_data, path);
            const auto summary = summarize(result.trace);
            expect(summary.records != 0, "Static EP2 scenario emitted no records: " + name);
            std::cout << "[PASS] " << name << " records=" << summary.records << " sha256-lf="
                      << epic::core::sha256(std::string_view(result.trace)) << '\n';
            return std::pair<RunResult, Summary>{std::move(result), summary};
        };

        {
            auto [result, summary] = run("serve_layer1_plunge");
            static_cast<void>(result);
            expect(summary.records == 720 && summary.all_layer1 && summary.maximum_charge == 696 &&
                       summary.first_serve_delay == 6 && summary.found_negative_vy &&
                       summary.first_negative_vy_frame == 70,
                   "serve_layer1_plunge layer/serve/plunger proof mismatch");
        }
        {
            auto [result, summary] = run("plunger_launch_layer1");
            static_cast<void>(result);
            expect(summary.all_layer1 && summary.maximum_charge == 708 && summary.found_negative_vy &&
                       summary.first_negative_vy_frame == 60,
                   "plunger_launch_layer1 charge/release proof mismatch");
        }
        {
            auto [result, summary] = run("multiball_drain_transfer");
            static_cast<void>(result);
            expect(summary.records == 360 && summary.first_balls[0][0] == 1 &&
                       summary.first_balls[0][1] == 100 && summary.first_balls[0][2] == 200 &&
                       summary.first_balls[0][5] == 100 && summary.first_balls[1][0] == 0 &&
                       summary.first_rule_address == 0x0171 && summary.first_rule_value == 0,
                   "multiball_drain_transfer slot/DS proof mismatch");
        }
        {
            auto [result, summary] = run("slingshot_kick_const");
            expect(result.scenario.parameter_overrides[2] == 3 && summary.nonzero_kicks != 0 &&
                       summary.first_kick == 6 && summary.first_kick_frame == 1,
                   "slingshot_kick_const param=3 but kick=6 proof mismatch");
            const auto repeated = run_scenario(physics_data, scenario_root / "slingshot_kick_const.json");
            expect(repeated.trace == result.trace, "Repeated real EP2 slingshot trace differs");
            std::cout << "[PASS] slingshot_kick_const repeated trace is byte-identical\n";
        }
        {
            auto [result, summary] = run("bumper_hit_cooling");
            static_cast<void>(result);
            expect(summary.found_contact && summary.first_contact_frame == 1 &&
                       summary.first_contact_step == 0 && summary.first_contact_kick == 0 &&
                       summary.first_contact_cooldown == 2,
                   "bumper_hit_cooling plain-wall/contact proof mismatch");
        }
        {
            auto [result, summary] = run("bumper_hit_tilted");
            static_cast<void>(result);
            expect(summary.all_tilted && summary.all_cooldown_zero && summary.nonzero_kicks == 0 &&
                       summary.contacts != 0,
                   "bumper_hit_tilted no-kick/no-cooldown proof mismatch");
        }
        std::cout << "All six external EP2 static scenario proofs passed; sensors/table rules remain absent\n";
        return 0;
    } catch (const std::exception& exception) {
        std::cerr << "EP2 static scenario test failed: " << exception.what() << '\n';
        return 1;
    }
}
