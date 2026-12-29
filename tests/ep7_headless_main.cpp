#include "core/sha256.h"
#include "synthetic.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

namespace fs = std::filesystem;

void expect(const bool condition, const std::string& message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

std::string read_text(const fs::path& path) {
    std::ifstream input(path, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>());
}

std::string normalized_newlines(const std::string& text) {
    std::string result;
    result.reserve(text.size());
    for (std::size_t index = 0; index < text.size(); ++index) {
        if (text[index] == '\r' && index + 1U < text.size() && text[index + 1U] == '\n') {
            continue;
        }
        result.push_back(text[index]);
    }
    return result;
}

void write_text(const fs::path& path, const std::string& contents) {
    std::ofstream output(path, std::ios::binary | std::ios::trunc);
    output << contents;
    expect(static_cast<bool>(output), "Cannot write EP7 test file: " + path.string());
}

std::string shell_quote(const std::string& value) {
#ifdef _WIN32
    if (value.find('"') != std::string::npos) {
        throw std::invalid_argument("Windows test path contains a double quote");
    }
    return "\"" + value + "\"";
#else
    std::string result = "'";
    for (const char character : value) {
        if (character == '\'') {
            result += "'\\''";
        } else {
            result.push_back(character);
        }
    }
    result.push_back('\'');
    return result;
#endif
}

struct CommandResult {
    int status = -1;
    std::string output;
};

CommandResult run_command(const fs::path& executable, const std::vector<std::string>& arguments,
                          const fs::path& output_path) {
    std::string command;
#ifdef _WIN32
    // cmd.exe /c needs call when the executable path itself is quoted.
    command = "call ";
#endif
    command += shell_quote(executable.string());
    for (const auto& argument : arguments) {
        command += " " + shell_quote(argument);
    }
    command += " > " + shell_quote(output_path.string()) + " 2>&1";
    CommandResult result;
    result.status = std::system(command.c_str());
    result.output = read_text(output_path);
    return result;
}

std::vector<std::string> scenario_arguments(const fs::path& data, const fs::path& scenario,
                                            const fs::path& trace) {
    return {"--data", data.string(), "--table", "7", "--frames", "2",
            "--scenario", scenario.string(), "--trace", trace.string()};
}

void expect_refusal(const fs::path& physics, const std::vector<std::string>& arguments,
                    const fs::path& output, const std::string& name) {
    const auto result = run_command(physics, arguments, output);
    expect(result.status != 0, name + " unexpectedly succeeded");
    expect(result.output.find("EP7") != std::string::npos ||
               result.output.find("epic-physics") != std::string::npos,
           name + " did not reach the EP7 native diagnostic");
    for (std::size_t index = 0; index + 1U < arguments.size(); ++index) {
        if (arguments[index] == "--trace" || arguments[index] == "--snapshot" || arguments[index] == "--wav") {
            std::error_code error;
            expect(!fs::exists(arguments[index + 1U], error),
                   name + " produced a forbidden output file");
        }
    }
}

std::string replace_once(std::string text, const std::string_view from, const std::string_view to) {
    const auto position = text.find(from);
    expect(position != std::string::npos, "EP7 scenario mutation anchor is missing: " + std::string(from));
    text.replace(position, from.size(), to);
    return text;
}

} // namespace

int main(int argc, char* argv[]) {
    fs::path data;
    fs::path physics;
    fs::path scenario;
    for (int index = 1; index < argc; ++index) {
        const std::string_view argument(argv[index]);
        const auto value = [&]() -> std::string {
            if (index + 1 >= argc) {
                throw std::invalid_argument("Missing value after " + std::string(argument));
            }
            return argv[++index];
        };
        if (argument == "--data") {
            data = value();
        } else if (argument == "--physics") {
            physics = value();
        } else if (argument == "--scenario") {
            scenario = value();
        } else {
            std::cerr << "Unknown EP7 test argument: " << argument << '\n';
            return 2;
        }
    }
    if (data.empty() || physics.empty() || scenario.empty()) {
        std::cerr << "Usage: ep7-headless-tests --data DIR --physics EXE --scenario FILE\n";
        return 2;
    }
    std::error_code error;
    if (!fs::is_directory(data, error)) {
        std::cout << "SKIP: EP7 real data directory is unavailable\n";
        return 77;
    }
    for (const std::string_view filename : {"EP7.EXE", "EP7.DAT", "ID7.DAT"}) {
        if (!fs::is_regular_file(data / std::string(filename), error)) {
            std::cout << "SKIP: EP7 real data is incomplete; missing " << filename << '\n';
            return 77;
        }
    }

    try {
        expect(fs::is_regular_file(scenario), "EP7 versioned scenario is missing");
        expect(fs::is_regular_file(physics), "epic-physics executable is missing");
        epic::test::synthetic::TempDirectory temporary;
        const auto first_trace = temporary.path() / "first.jsonl";
        const auto second_trace = temporary.path() / "second.jsonl";
        const auto first = run_command(physics, scenario_arguments(data, scenario, first_trace),
                                       temporary.path() / "first.out");
        expect(first.status == 0, "EP7 native valid scenario failed: " + first.output);
        expect(first.output.find("EP7 M2F HEADLESS FLAT-WALL-ONLY") != std::string::npos &&
                   first.output.find("EP13 LIMITED") == std::string::npos,
               "EP7 native output has the wrong table label");
        const auto second = run_command(physics, scenario_arguments(data, scenario, second_trace),
                                        temporary.path() / "second.out");
        expect(second.status == 0, "EP7 native repeated scenario failed: " + second.output);
        const auto first_bytes = read_text(first_trace);
        expect(first_bytes == read_text(second_trace), "EP7 native traces are not reproducible");
        expect(std::count(first_bytes.begin(), first_bytes.end(), '\n') == 6,
               "EP7 native trace does not contain six records");
        expect(first_bytes.find("\"validated_table\":7") != std::string::npos &&
                   first_bytes.find("EP7 M2f headless flat-wall-only") != std::string::npos &&
                   first_bytes.find("rule_vars") == std::string::npos,
               "EP7 native trace scope is incorrect");
        expect(epic::core::sha256_file(first_trace) == epic::core::sha256_file(second_trace),
               "EP7 native raw file hashes differ");
        expect(epic::core::sha256(normalized_newlines(first_bytes)) ==
                   "e2e982293e9b36700061d634e246b4f75c1e37dbccd222c495f767099f3f285b",
               "EP7 normalized native port hash changed");
#ifdef _WIN32
        expect(epic::core::sha256_file(first_trace) ==
                   "dffe7d4aa4d01092ebf5fa51bcba18589d628ed5de96e815853ee858215f2871",
               "EP7 raw Windows CRLF hash changed");
#endif

        const std::string original = read_text(scenario);
        for (const auto& [start_y, expected_records] : std::array<std::pair<int, std::size_t>, 5>{{
                 {398, 1U}, {393, 2U}, {388, 3U}, {399, 0U}, {-1, 0U}}}) {
            const auto boundary = temporary.path() / ("drain-" + std::to_string(start_y) + ".json");
            auto contents = replace_once(original, "\"y\": 76", "\"y\": " + std::to_string(start_y));
            contents = replace_once(contents, "\"vy\": 0", "\"vy\": 500");
            write_text(boundary, contents);
            const auto trace = temporary.path() / ("drain-" + std::to_string(start_y) + ".jsonl");
            const auto result = run_command(physics, scenario_arguments(data, boundary, trace),
                                            temporary.path() / ("drain-" + std::to_string(start_y) + ".out"));
            expect(result.status == 0, "EP7 drain boundary failed: " + result.output);
            const auto trace_text = read_text(trace);
            expect(std::count(trace_text.begin(), trace_text.end(), '\n') ==
                       static_cast<std::ptrdiff_t>(expected_records),
                   "EP7 drain boundary produced the wrong record count");
            const auto expected_frames = expected_records == 0U ? 0U : 1U;
            expect(result.output.find("frames=" + std::to_string(expected_frames) +
                                      " steps=" + std::to_string(expected_records)) != std::string::npos,
                   "EP7 drain boundary has inconsistent frame/step accounting");
        }

        expect_refusal(physics, {"--data", data.string(), "--table", "7", "--frames", "2"},
                       temporary.path() / "no-scenario.out", "no-scenario serve");
        expect_refusal(physics, [&] {
            auto arguments = scenario_arguments(data, scenario, temporary.path() / "snapshot.jsonl");
            arguments.emplace_back("--snapshot");
            arguments.emplace_back((temporary.path() / "refusal.bmp").string());
            return arguments;
        }(), temporary.path() / "snapshot.out", "snapshot output");
        expect_refusal(physics, [&] {
            auto arguments = scenario_arguments(data, scenario, temporary.path() / "wav.jsonl");
            arguments.emplace_back("--wav");
            arguments.emplace_back((temporary.path() / "refusal.wav").string());
            return arguments;
        }(), temporary.path() / "wav.out", "WAV output");

        const std::vector<std::pair<std::string, std::string>> mutations{
            {"drain-continue", replace_once(original, "\"on_drain\": \"stop\"", "\"on_drain\": \"continue\"")},
            {"serve-enabled", replace_once(original, "\"serve_on_empty\": false", "\"serve_on_empty\": true")},
            {"nonzero-input", replace_once(original, "\"inputs\": []", "\"inputs\": [1]")},
            {"additional-ball", replace_once(original, "\"inputs\": []",
                                             "\"balls\": [{\"active\": 0, \"x\": 1, \"y\": 2}],\n  \"inputs\": []")},
            {"rule-poke", replace_once(original, "\"mode\": \"physics\"",
                                       "\"pokes\": {\"rule_vars\": {\"0x50ee\": 1}},\n  \"mode\": \"physics\"")},
            {"parameter-override", replace_once(original, "\"mode\": \"physics\"",
                                                "\"params\": [17, null, null, null, null, null, null, null, null, null],\n  \"mode\": \"physics\"")},
        };
        for (const auto& [name, contents] : mutations) {
            const auto mutated = temporary.path() / (name + ".json");
            write_text(mutated, contents);
            expect_refusal(physics, scenario_arguments(data, mutated, temporary.path() / (name + ".jsonl")),
                           temporary.path() / (name + ".out"), name);
        }
        std::cout << "[PASS] EP7 native hash/repeat and " << mutations.size() + 3U
                  << " scoped process refusals\n";
        return 0;
    } catch (const std::exception& exception) {
        std::cerr << "[FAIL] EP7 headless process test: " << exception.what() << '\n';
        return 1;
    }
}
