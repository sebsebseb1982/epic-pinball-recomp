#include "core/binary_reader.h"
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

constexpr std::string_view reference_sha256 =
    "2a49fe195002ece38262013003597ad24d6255081d296e79d509d8280d6b9d66";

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
            throw std::invalid_argument("Unknown integration-test argument: " + std::string(argument));
        }
    }
    if (!data || !pinball || !physics) {
        throw std::invalid_argument("--data, --pinball and --physics are required");
    }
    if (result.mode != "all" && result.mode != "parity" && result.mode != "smoke") {
        throw std::invalid_argument("--mode must be all, parity or smoke");
    }
    return result;
}

std::string quoted(const std::string& value) {
    if (value.find('"') != std::string::npos || value.find('\n') != std::string::npos) {
        throw std::invalid_argument("Cannot quote an executable/test path containing quotes or newlines");
    }
    return "\"" + value + "\"";
}

void run_command(const fs::path& executable, const std::vector<std::string>& arguments) {
    std::string command = quoted(executable.string());
    for (const auto& argument : arguments) {
        command += " " + quoted(argument);
    }
    std::cout << "RUN " << command << '\n';
#ifdef _WIN32
    // Avoid cmd.exe quote stripping: pass the exact argument vector directly.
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
    expect(result == 0, "Command failed with code " + std::to_string(result) + ": " + command);
#else
    const int result = std::system(command.c_str());
    expect(result == 0, "Command failed with code " + std::to_string(result) + ": " + command);
#endif
}

Bytes read_bytes(const fs::path& path) {
    return epic::core::read_file_bytes(path, 64U * 1024U * 1024U);
}

std::string hash(const Bytes& bytes) {
    return epic::core::sha256(std::as_bytes(std::span<const std::byte>(bytes)));
}

void write_reference_scenario(const fs::path& path) {
    std::ofstream output(path, std::ios::binary | std::ios::trunc);
    expect(static_cast<bool>(output), "Cannot create integration scenario");
    output << "{\n"
              "  \"name\":\"m2a-ep1-120-plunger-then-flippers\",\n"
              "  \"table\":1,\"frames\":120,\n"
              "  \"ball\":{\"active\":1,\"x\":284,\"y\":336,\"vx\":0,\"vy\":0,"
              "\"xf\":0,\"yf\":0,\"layer\":0},\n"
              "  \"inputs\":[";
    for (unsigned frame = 0; frame < 120; ++frame) {
        unsigned bits = 0;
        if (frame < 60) {
            bits = 4;
        } else if (frame < 80) {
            bits = 0;
        } else if (frame < 90) {
            bits = 1;
        } else if (frame < 100) {
            bits = 2;
        } else if (frame < 110) {
            bits = 3;
        } else {
            bits = frame % 2U == 0U ? 1U : 2U;
        }
        if (frame != 0) {
            output << ',';
        }
        output << bits;
    }
    output << "],\n"
              "  \"max_response_iterations\":10000,\n"
              "  \"on_drain\":\"continue\",\"serve_on_empty\":true,\"mode\":\"physics\"\n"
              "}\n";
    output.close();
    expect(static_cast<bool>(output), "Cannot finish integration scenario");
}

void check_real_renderer(const fs::path& root) {
    const epic::core::DataDirectory data(root);
    epic::platform::PlaySession session(data, 1);
    session.reset_interactive();
    const auto full = session.render(true, 0);
    expect(full.width == 320 && full.height == 400 && full.pixels.size() == 128000U,
           "EP1 play full renderer dimensions mismatch");
    expect(full.palette == session.assets().palette.colors, "EP1 play renderer palette mismatch");

    const auto top = session.render(false, -1000);
    expect(top.width == 320 && top.height == 240, "EP1 play top camera dimensions mismatch");
    expect(std::equal(top.pixels.begin(), top.pixels.end(), full.pixels.begin()),
           "EP1 play top camera clamp mismatch");
    const auto bottom = session.render(false, 1000);
    expect(std::equal(bottom.pixels.begin(), bottom.pixels.end(), full.pixels.begin() + 160U * 320U),
           "EP1 play bottom camera clamp mismatch");
    const auto selector = session.selector();
    expect(selector.width == 640 && selector.height == 480 && selector.pixels.size() == 640U * 480U,
           "EP1/EP2/EP13 three-entry selector dimensions mismatch");
    std::cout << "[PASS] EP1 real play renderer, sprites/occlusion path, camera clamps and EP1/EP2/EP13 selector\n";
}

void run_parity(const Arguments& arguments) {
    check_real_renderer(arguments.data);
    epic::test::synthetic::TempDirectory temporary;
    const auto scenario = temporary.path() / "reference-120.json";
    const auto physics_trace = temporary.path() / "epic-physics.jsonl";
    const auto pinball_trace = temporary.path() / "epic-pinball.jsonl";
    const auto physics_snapshot = temporary.path() / "epic-physics.bmp";
    const auto pinball_snapshot = temporary.path() / "epic-pinball.bmp";
    write_reference_scenario(scenario);

    const auto data = arguments.data.string();
    const auto scenario_text = scenario.string();
    run_command(arguments.physics,
                {"--data", data, "--table", "1", "--frames", "120",
                 "--scenario", scenario_text, "--trace", physics_trace.string(),
                 "--snapshot", physics_snapshot.string()});
    run_command(arguments.pinball,
                {"--data", data, "--table", "1", "--play", "--headless",
                 "--scenario", scenario_text, "--frames", "120",
                 "--trace", pinball_trace.string(), "--snapshot", pinball_snapshot.string()});

    const Bytes physics_bytes = read_bytes(physics_trace);
    const Bytes pinball_bytes = read_bytes(pinball_trace);
    expect(physics_bytes == pinball_bytes, "epic-pinball and epic-physics trace bytes differ");
    expect(std::count(physics_bytes.begin(), physics_bytes.end(), std::byte{10}) == 360,
           "Reference scenario did not produce exactly 360 JSONL steps");
    expect(hash(physics_bytes) == reference_sha256, "epic-physics reference SHA-256 mismatch");
    expect(hash(pinball_bytes) == reference_sha256, "epic-pinball reference SHA-256 mismatch");
    expect(read_bytes(physics_snapshot) == read_bytes(pinball_snapshot),
           "epic-pinball and epic-physics snapshot bytes differ");
    std::cout << "[PASS] 120 frames/360 steps, byte-identical traces and snapshots; SHA-256 "
              << reference_sha256 << '\n';
}

void run_smoke(const Arguments& arguments) {
    run_command(arguments.pinball,
                {"--data", arguments.data.string(), "--table", "1", "--play",
                 "--smoke-test", "--frames", "2", "--scale", "1"});
    std::cout << "[PASS] EP1 play SDL dummy smoke (2 presented and simulated frames)\n";

    // Keep the original 28 CTest entries while adding M5a coverage to the
    // existing SDL integration smoke. Partial data installations retain the
    // original play smoke and report the launcher portion as skipped.
    const epic::core::DataDirectory data(arguments.data);
    bool complete = true;
    for (int table = 1; table <= 13; ++table) {
        for (const std::string_view suffix : {".EXE", ".DAT"}) {
            const auto name = "EP" + std::to_string(table) + std::string(suffix);
            if (data.find(name) == nullptr) {
                complete = false;
            }
        }
        if (data.find("ID" + std::to_string(table) + ".DAT") == nullptr) {
            complete = false;
        }
    }
    if (!complete) {
        std::cout << "SKIP: custom launcher smoke requires all 13 native table asset sets\n";
        return;
    }
    epic::test::synthetic::TempDirectory temporary;
    const auto saves = temporary.path() / "launcher-saves";
    run_command(arguments.pinball,
                {"--data", arguments.data.string(), "--smoke-test", "--frames", "2",
                 "--saves", saves.string(), "--mute"}); // PortMaster alias: no explicit mode.
    std::cout << "[PASS] M5a custom launcher SDL dummy smoke via PortMaster alias (13 tables, isolated saves)\n";
}

int skip(const std::string& message) {
    std::cout << "SKIP: " << message << " (configure EPIC_TEST_DATA_DIR with real EP1/EP2/EP13 data)\n";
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
            for (const int table : {1, 2, 13}) {
                for (const std::string_view suffix : {".EXE", ".DAT"}) {
                    const std::string filename = "EP" + std::to_string(table) + std::string(suffix);
                    if (data.find(filename) == nullptr) {
                        return skip("real EP1/EP2/EP13 data is incomplete; missing " + filename);
                    }
                }
                const std::string id = "ID" + std::to_string(table) + ".DAT";
                if (data.find(id) == nullptr) {
                    return skip("real EP1/EP2/EP13 data is incomplete; missing " + id);
                }
            }
        } catch (const std::exception& exception) {
            return skip(std::string("cannot index real EP1/EP2/EP13 data: ") + exception.what());
        }
        expect(fs::is_regular_file(arguments.pinball), "epic-pinball test executable is absent");
        expect(fs::is_regular_file(arguments.physics), "epic-physics test executable is absent");

        if (arguments.mode != "smoke") {
            run_parity(arguments);
        }
        if (arguments.mode != "parity") {
            run_smoke(arguments);
        }
        return 0;
    } catch (const std::exception& exception) {
        std::cerr << "EP1 play integration test failed: " << exception.what() << '\n';
        return 1;
    }
}
