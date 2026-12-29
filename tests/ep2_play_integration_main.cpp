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
#include <vector>

#ifdef _WIN32
#include <process.h>
#endif

namespace {

namespace fs = std::filesystem;
using Bytes = std::vector<std::byte>;

constexpr std::string_view serve_layer1_reference_sha256 =
    "1c9d1b4eb5583cd1f52ae0dbd21125682860707d5a8a8e8289f85bd05e8366b9";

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
            throw std::invalid_argument("Unknown EP2 integration-test argument: " + std::string(argument));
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
    expect(static_cast<bool>(output), "Cannot create EP2 parity scenario");
    output << "{\n"
              "  \"name\":\"m2d-ep2-serve-layer1-parity\",\n"
              "  \"table\":2,\"frames\":24,\n"
              "  \"ball\":{\"active\":1,\"x\":150,\"y\":400,\"vx\":0,\"vy\":0,"
              "\"xf\":0,\"yf\":0,\"layer\":0},\n"
              "  \"inputs\":[0,0,4,4,4,4,4,4,4,4,4,4,4,4,0,0,0,0,0,0,0,0,0,0],\n"
              "  \"on_drain\":\"continue\",\"serve_on_empty\":true,\"mode\":\"physics\",\n"
              "  \"pokes\":{\"rule_vars\":{\"0x0171\":1}}\n"
              "}\n";
    output.close();
    expect(static_cast<bool>(output), "Cannot finish EP2 parity scenario");
}

void check_selector_and_renderer(const fs::path& root) {
    const epic::core::DataDirectory data(root);
    epic::platform::PlaySession session(data, 2);
    session.reset_interactive();
    expect(session.table() == 2 && session.physics().balls()[0].layer == 1,
           "EP2 interactive reset did not serve on layer 1");
    const auto full = session.render(true, 0);
    expect(full.width == 320 && full.height == 400 && full.pixels.size() == 128000U,
           "EP2 play renderer dimensions mismatch");
    const auto first = session.selector(1);
    const auto second = session.selector(2);
    const auto thirteenth = session.selector(13);
    expect(first.width == 640 && first.height == 480 && first.pixels.size() == 640U * 480U &&
               second.width == 640 && second.height == 480 && second.pixels.size() == 640U * 480U &&
               thirteenth.width == 640 && thirteenth.height == 480 &&
               thirteenth.pixels.size() == 640U * 480U,
           "EP1/EP2/EP13 play selector dimensions mismatch");
    expect(first.pixels != second.pixels && second.pixels != thirteenth.pixels &&
               first.pixels != thirteenth.pixels,
           "EP1/EP2/EP13 selector selection highlight does not change");
    for (const int table : {3, 8}) {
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
    std::string ep7_message;
    try {
        epic::platform::PlaySession refused(data, 7);
        static_cast<void>(refused);
    } catch (const std::invalid_argument& exception) {
        ep7_message = exception.what();
    }
    expect(ep7_message.find("headless-only") != std::string::npos &&
               ep7_message.find("data_only") != std::string::npos,
           "PlaySession did not preserve the EP7 headless-only interactive refusal");
    std::cout << "[PASS] EP2 renderer/reset and three-entry EP1/EP2/EP13 selector; EP3/EP8 API refusals\n";
}

void run_parity(const Arguments& arguments) {
    check_selector_and_renderer(arguments.data);
    epic::test::synthetic::TempDirectory temporary;
    const auto scenario = temporary.path() / "ep2-parity.json";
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
                    {"--data", data, "--table", "2", "--frames", "24", "--scenario", scenario_text,
                     "--trace", trace.string(), "--snapshot", snapshot.string()});
    };
    run_physics(physics_trace, physics_snapshot);
    run_physics(physics_trace_repeated, physics_snapshot_repeated);
    run_success(arguments.pinball,
                {"--data", data, "--table", "2", "--play", "--headless", "--frames", "24",
                 "--scenario", scenario_text, "--trace", pinball_trace.string(),
                 "--snapshot", pinball_snapshot.string()});

    const Bytes first = read_bytes(physics_trace);
    expect(first == read_bytes(physics_trace_repeated) && first == read_bytes(pinball_trace),
           "EP2 CLI traces are not byte-identical across repeated runs/CLIs");
    expect(std::count(first.begin(), first.end(), std::byte{10}) == 72,
           "EP2 parity scenario did not emit 72 steps");
    const std::string text(reinterpret_cast<const char*>(first.data()), first.size());
    expect(text.find("\"validation\":\"sandbox_validated\"") != std::string::npos &&
               text.find("\"rule_vars\":[{\"address\":369,\"size\":1,\"value\":1}]") != std::string::npos,
           "EP2 trace lacks validation/auxiliary DS fields");
    const Bytes snapshot = read_bytes(physics_snapshot);
    expect(snapshot == read_bytes(physics_snapshot_repeated) && snapshot == read_bytes(pinball_snapshot),
           "EP2 CLI snapshots are not byte-identical across repeated runs/CLIs");
    std::cout << "[PASS] EP2 24 frames/72 steps, repeated CLI trace+snapshot parity; trace SHA-256 "
              << hash(first) << "; snapshot SHA-256 " << hash(snapshot) << '\n';

    const char* scenario_environment = std::getenv("EPIC_PINBALL_EP2_SCENARIO_DIR");
    if (scenario_environment != nullptr && *scenario_environment != '\0') {
        const fs::path reference_scenario =
            fs::path(scenario_environment) / "serve_layer1_plunge.json";
        expect(fs::is_regular_file(reference_scenario),
               "Missing external EP2 serve_layer1_plunge reference scenario");
        const auto reference_physics = temporary.path() / "serve-reference-physics.jsonl";
        const auto reference_pinball = temporary.path() / "serve-reference-pinball.jsonl";
        const std::string reference_text = reference_scenario.string();
        run_success(arguments.physics,
                    {"--data", data, "--table", "2", "--frames", "240", "--scenario", reference_text,
                     "--trace", reference_physics.string()});
        run_success(arguments.pinball,
                    {"--data", data, "--table", "2", "--play", "--headless", "--frames", "240",
                     "--scenario", reference_text, "--trace", reference_pinball.string()});
        const Bytes reference = read_bytes(reference_physics);
        expect(reference == read_bytes(reference_pinball),
               "EP2 serve_layer1_plunge CLI traces differ");
        expect(std::count(reference.begin(), reference.end(), std::byte{10}) == 720,
               "EP2 serve_layer1_plunge did not emit 720 steps");
        expect(hash(reference) == std::string(serve_layer1_reference_sha256),
               "EP2 serve_layer1_plunge golden SHA-256 changed");
        std::cout << "[PASS] EP2 serve_layer1_plunge 720-step CLI parity; SHA-256 "
                  << hash(reference) << '\n';
    }
}

void run_smoke(const Arguments& arguments) {
    run_success(arguments.pinball,
                {"--data", arguments.data.string(), "--table", "2", "--play", "--smoke-test",
                 "--frames", "2", "--scale", "1"});
    std::cout << "[PASS] EP2 play SDL dummy smoke (2 presented and simulated frames)\n";
}

void run_refusals(const Arguments& arguments) {
    for (const int table : {3, 8}) {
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
            for (const int table : {1, 2, 3, 8, 13}) {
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
        std::cerr << "EP2 play integration test failed: " << exception.what() << '\n';
        return 1;
    }
}
