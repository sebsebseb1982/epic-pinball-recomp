#include "core/data_locator.h"
#include "core/sha256.h"
#include "platform/play_sandbox.h"
#include "synthetic.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#ifdef _WIN32
#include <process.h>
#endif

namespace {

namespace fs = std::filesystem;
using Bytes = std::vector<std::byte>;

struct Arguments {
    fs::path data;
    fs::path pinball;
    fs::path physics;
    std::string mode = "all";
};

void expect(const bool condition, const std::string& message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

Arguments parse_arguments(const int argc, char* argv[]) {
    Arguments result;
    bool data = false;
    bool pinball = false;
    bool physics = false;
    for (int index = 1; index < argc; ++index) {
        const std::string_view argument(argv[index]);
        const auto value = [&]() -> std::string {
            if (index + 1 >= argc) {
                throw std::invalid_argument("Missing value after " + std::string(argument));
            }
            return argv[++index];
        };
        if (argument == "--data") {
            result.data = value();
            data = true;
        } else if (argument == "--pinball") {
            result.pinball = value();
            pinball = true;
        } else if (argument == "--physics") {
            result.physics = value();
            physics = true;
        } else if (argument == "--mode") {
            result.mode = value();
        } else {
            throw std::invalid_argument("Unknown EP13 integration-test argument: " + std::string(argument));
        }
    }
    if (!data || !pinball || !physics) {
        throw std::invalid_argument("--data, --pinball and --physics are required");
    }
    if (result.mode != "all" && result.mode != "parity" && result.mode != "smoke" &&
        result.mode != "refusals") {
        throw std::invalid_argument("--mode must be all, parity, smoke or refusals");
    }
    return result;
}

std::string quoted(const std::string& value) {
    if (value.find('"') != std::string::npos || value.find('\n') != std::string::npos) {
        throw std::invalid_argument("Cannot quote an executable/test path containing quotes or newlines");
    }
    return "\"" + value + "\"";
}

int command_status(const fs::path& executable, const std::vector<std::string>& arguments) {
    std::string command = quoted(executable.string());
    for (const auto& argument : arguments) {
        command += " " + quoted(argument);
    }
    std::cout << "RUN " << command << '\n';
#ifdef _WIN32
    std::vector<std::string> storage;
    storage.reserve(arguments.size() + 1U);
    storage.push_back(executable.string());
    storage.insert(storage.end(), arguments.begin(), arguments.end());
    std::vector<const char*> argv;
    argv.reserve(storage.size() + 1U);
    for (const auto& argument : storage) {
        argv.push_back(argument.c_str());
    }
    argv.push_back(nullptr);
    const intptr_t result = _spawnv(_P_WAIT, storage.front().c_str(), argv.data());
    if (result == -1) {
        throw std::runtime_error("Cannot spawn test executable: " + executable.string());
    }
    return static_cast<int>(result);
#else
    return std::system(command.c_str());
#endif
}

void run_success(const fs::path& executable, const std::vector<std::string>& arguments) {
    const int status = command_status(executable, arguments);
    expect(status == 0, "Command failed with code " + std::to_string(status));
}

Bytes read_bytes(const fs::path& path) {
    return epic::core::read_file_bytes(path, 64U * 1024U * 1024U);
}

std::string hash(const Bytes& bytes) {
    return epic::core::sha256(std::as_bytes(std::span<const std::byte>(bytes)));
}

void write_scenario(const fs::path& path) {
    std::ofstream output(path, std::ios::binary | std::ios::trunc);
    expect(static_cast<bool>(output), "Cannot create EP13 parity scenario");
    output << "{\n"
              "  \"name\":\"m2e-ep13-limited-parity\",\n"
              "  \"table\":13,\"frames\":46,\n"
              "  \"ball\":{\"active\":1,\"x\":284,\"y\":336,\"vx\":0,\"vy\":0,"
              "\"xf\":0,\"yf\":0,\"layer\":0},\n"
              "  \"inputs\":[";
    for (unsigned frame = 0; frame < 46; ++frame) {
        if (frame != 0) {
            output << ',';
        }
        output << (frame < 43 ? 4 : 0);
    }
    output << "],\n"
              "  \"on_drain\":\"continue\",\"serve_on_empty\":true,\"mode\":\"physics\",\n"
              "  \"pokes\":{\"rule_vars\":{\"0x377d\":2}}\n"
              "}\n";
    output.close();
    expect(static_cast<bool>(output), "Cannot finish EP13 parity scenario");
}

void check_selector_and_renderer(const fs::path& root) {
    const epic::core::DataDirectory data(root);
    epic::platform::PlaySession session(data, 13);
    session.reset_interactive();
    const auto& capabilities = session.physics().data().capabilities;
    expect(session.table() == 13 &&
               capabilities.level == epic::engine::PhysicsValidationLevel::sandbox_validated &&
               capabilities.validated_table == 13 && !capabilities.validated_scope.empty(),
           "EP13 interactive reset did not use validated_table=13 limited scope");
    const auto lockout = std::find(capabilities.required_unvalidated_features.begin(),
                                   capabilities.required_unvalidated_features.end(), "sensors.lockout_per_ball");
    expect(lockout != capabilities.required_unvalidated_features.end(),
           "EP13 lockout limitation is not explicit in interactive mode");
    const auto full = session.render(true, 0);
    expect(full.width == 320 && full.height == 400 && full.pixels.size() == 128000U,
           "EP13 play renderer dimensions mismatch");

    std::vector<epic::platform::IndexedFrame> selectors;
    for (const int table : {1, 2, 13}) {
        auto frame = session.selector(table);
        expect(frame.width == 640 && frame.height == 480 && frame.pixels.size() == 640U * 480U,
               "EP1/EP2/EP13 play selector dimensions mismatch");
        selectors.push_back(std::move(frame));
    }
    expect(selectors[0].pixels != selectors[1].pixels && selectors[1].pixels != selectors[2].pixels &&
               selectors[0].pixels != selectors[2].pixels,
           "Three-entry selector selection highlight does not change");
    expect(epic::platform::cycle_play_selector_table(1, 1) == 2 &&
               epic::platform::cycle_play_selector_table(2, 1) == 13 &&
               epic::platform::cycle_play_selector_table(13, 1) == 1,
           "Interactive selector does not cycle EP1/EP2/EP13");
    for (const int table : {3, 8, 12}) {
        std::string message;
        try {
            epic::platform::PlaySession refused(data, table);
            static_cast<void>(refused);
        } catch (const std::invalid_argument& exception) {
            message = exception.what();
        }
        expect(message.find("EP3..EP6/EP8..EP12") != std::string::npos &&
                   message.find("data_only") != std::string::npos,
               "PlaySession did not explicitly refuse EP" + std::to_string(table));
    }
    std::cout << "[PASS] EP13 renderer/reset and three-entry EP1/EP2/EP13 selector; EP3/EP8/EP12 API refusals\n";
}

void run_parity(const Arguments& arguments) {
    check_selector_and_renderer(arguments.data);
    epic::test::synthetic::TempDirectory temporary;
    const auto scenario = temporary.path() / "ep13-parity.json";
    write_scenario(scenario);
    const std::string data = arguments.data.string();
    const std::string scenario_text = scenario.string();
    const auto physics_trace = temporary.path() / "physics.jsonl";
    const auto physics_trace_repeated = temporary.path() / "physics-repeated.jsonl";
    const auto pinball_trace = temporary.path() / "pinball.jsonl";
    const auto physics_snapshot = temporary.path() / "physics.bmp";
    const auto physics_snapshot_repeated = temporary.path() / "physics-repeated.bmp";
    const auto pinball_snapshot = temporary.path() / "pinball.bmp";

    const auto run_physics = [&](const fs::path& trace, const fs::path& snapshot) {
        run_success(arguments.physics,
                    {"--data", data, "--table", "13", "--frames", "46", "--scenario", scenario_text,
                     "--trace", trace.string(), "--snapshot", snapshot.string()});
    };
    run_physics(physics_trace, physics_snapshot);
    run_physics(physics_trace_repeated, physics_snapshot_repeated);
    run_success(arguments.pinball,
                {"--data", data, "--table", "13", "--play", "--headless", "--frames", "46",
                 "--scenario", scenario_text, "--trace", pinball_trace.string(),
                 "--snapshot", pinball_snapshot.string()});

    const Bytes first = read_bytes(physics_trace);
    expect(first == read_bytes(physics_trace_repeated) && first == read_bytes(pinball_trace),
           "EP13 CLI traces are not byte-identical across repeated runs/CLIs");
    expect(std::count(first.begin(), first.end(), std::byte{10}) == 138,
           "EP13 parity scenario did not emit 138 steps");
    const std::string text(reinterpret_cast<const char*>(first.data()), first.size());
    expect(text.find("\"table\":13") != std::string::npos &&
               text.find("\"validation\":\"sandbox_validated\"") != std::string::npos &&
               text.find("\"validated_table\":13") != std::string::npos &&
               text.find("\"scope\":\"EP13 limited sandbox:") != std::string::npos &&
               text.find("\"plunger_charge\":800") != std::string::npos &&
               text.find("\"rule_vars\":[{\"address\":14205,\"size\":2,\"value\":1}]") !=
                   std::string::npos &&
               text.find("\"rule_vars\":[{\"address\":14205,\"size\":2,\"value\":0}]") !=
                   std::string::npos,
           "EP13 trace lacks limited identity/scope, exact charge or auxiliary decay fields");
    const Bytes snapshot = read_bytes(physics_snapshot);
    expect(snapshot == read_bytes(physics_snapshot_repeated) && snapshot == read_bytes(pinball_snapshot),
           "EP13 CLI snapshots are not byte-identical across repeated runs/CLIs");
    std::cout << "[PASS] EP13 46 frames/138 steps, repeated CLI trace+snapshot parity; trace SHA-256 "
              << hash(first) << "; snapshot SHA-256 " << hash(snapshot) << '\n';
}

void run_smoke(const Arguments& arguments) {
    run_success(arguments.pinball,
                {"--data", arguments.data.string(), "--table", "13", "--play", "--smoke-test",
                 "--frames", "2", "--scale", "1"});
    std::cout << "[PASS] EP13 limited play SDL dummy smoke (2 presented and simulated frames)\n";
}

void run_refusals(const Arguments& arguments) {
    for (const int table : {3, 8, 12}) {
        const std::string number = std::to_string(table);
        const int physics = command_status(arguments.physics,
                                           {"--data", arguments.data.string(), "--table", number,
                                            "--frames", "0"});
        expect(physics != 0, "epic-physics unexpectedly accepted EP" + number);
        const int pinball = command_status(arguments.pinball,
                                           {"--data", arguments.data.string(), "--table", number,
                                            "--play", "--headless", "--frames", "0"});
        expect(pinball != 0, "epic-pinball unexpectedly accepted EP" + number);
        std::cout << "[PASS] EP" << number << " refused explicitly by both CLIs (physics=" << physics
                  << ", pinball=" << pinball << ")\n";
    }
}

int skip(const std::string& message) {
    std::cout << "SKIP: " << message << '\n';
    return 77;
}

} // namespace

int main(const int argc, char* argv[]) {
    try {
        const Arguments arguments = parse_arguments(argc, argv);
        std::error_code error;
        if (!fs::is_directory(arguments.data, error)) {
            return skip("real data directory is absent");
        }
        try {
            const epic::core::DataDirectory data(arguments.data);
            for (const int table : {1, 2, 3, 8, 12, 13}) {
                for (const std::string suffix : {".EXE", ".DAT"}) {
                    const std::string filename = "EP" + std::to_string(table) + suffix;
                    if (data.find(filename) == nullptr) {
                        return skip("real data is incomplete; missing " + filename);
                    }
                }
                const std::string id = "ID" + std::to_string(table) + ".DAT";
                if (data.find(id) == nullptr) {
                    return skip("real data is incomplete; missing " + id);
                }
            }
        } catch (const std::exception& exception) {
            return skip(std::string("cannot index real data: ") + exception.what());
        }
        expect(fs::is_regular_file(arguments.pinball), "epic-pinball test executable is absent");
        expect(fs::is_regular_file(arguments.physics), "epic-physics test executable is absent");

        if (arguments.mode == "all" || arguments.mode == "parity") {
            run_parity(arguments);
        }
        if (arguments.mode == "all" || arguments.mode == "smoke") {
            run_smoke(arguments);
        }
        if (arguments.mode == "all" || arguments.mode == "refusals") {
            run_refusals(arguments);
        }
        return 0;
    } catch (const std::exception& exception) {
        std::cerr << "EP13 play integration test failed: " << exception.what() << '\n';
        return 1;
    }
}
