#include "core/data_locator.h"
#include "core/sha256.h"
#include "platform/play_sandbox.h"
#include "platform/viewer_options.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

namespace fs = std::filesystem;
using Bytes = std::vector<std::byte>;

void expect(const bool condition, const std::string& message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

struct Arguments {
    fs::path data;
    fs::path scenarios;
    fs::path output;
};

Arguments parse_arguments(const int argc, char* argv[]) {
    Arguments result;
    bool data = false;
    bool scenarios = false;
    bool output = false;
    for (int index = 1; index < argc; ++index) {
        const std::string argument(argv[index]);
        const auto value = [&]() -> std::string {
            if (index + 1 >= argc) {
                throw std::invalid_argument("Missing value after " + argument);
            }
            return argv[++index];
        };
        if (argument == "--data") {
            result.data = value();
            data = true;
        } else if (argument == "--scenarios") {
            result.scenarios = value();
            scenarios = true;
        } else if (argument == "--output") {
            result.output = value();
            output = true;
        } else {
            throw std::invalid_argument("Unknown PSM integration argument: " + argument);
        }
    }
    if (!data || !scenarios || !output) {
        throw std::invalid_argument("--data, --scenarios and --output are required");
    }
    return result;
}

struct CaseResult {
    Bytes trace;
    Bytes snapshot;
    Bytes wav;
};

Bytes read(const fs::path& path) {
    return epic::core::read_file_bytes(path, 64U * 1024U * 1024U);
}

std::string hash(const Bytes& bytes) {
    return epic::core::sha256(std::as_bytes(std::span<const std::byte>(bytes)));
}

CaseResult run_case(const Arguments& arguments, const fs::path& scenario,
                    const std::uint32_t frames, const bool game, const bool music,
                    const std::string& tag) {
    epic::platform::ViewerOptions options;
    options.data = arguments.data;
    options.scenario = scenario;
    options.trace = arguments.output / (tag + ".jsonl");
    options.snapshot = arguments.output / (tag + ".bmp");
    options.wav = arguments.output / (tag + ".wav");
    options.table = 1;
    options.frames = frames;
    options.data_explicit = true;
    options.table_explicit = true;
    options.frames_explicit = true;
    options.game = game;
    options.play = !game;
    options.headless = true;
    options.audio_enabled = true;
    options.music_enabled = music;
    options.presentation_enabled = true;
    epic::platform::run_play_headless(options);
    return CaseResult{read(options.trace), read(options.snapshot), read(options.wav)};
}

bool pcm_nonzero(const Bytes& wav) {
    return wav.size() > 44U && std::any_of(wav.begin() + 44, wav.end(),
                                           [](const std::byte value) { return value != std::byte{0}; });
}

void check_same_game_bytes(const CaseResult& a, const CaseResult& b, const std::string& tag) {
    expect(a.trace == b.trace, tag + " trace bytes changed");
    expect(a.snapshot == b.snapshot, tag + " snapshot bytes changed");
}

void run_scenario(const Arguments& arguments, const std::string& name,
                  const std::string& scenario_name, const std::uint32_t frames,
                  const std::string& expected_sfx_hash) {
    const fs::path scenario = arguments.scenarios / scenario_name;
    const auto no_music_a = run_case(arguments, scenario, frames, true, false, name + "-no-music-a");
    const auto no_music_b = run_case(arguments, scenario, frames, true, false, name + "-no-music-b");
    expect(no_music_a.wav == no_music_b.wav, name + " no-music WAV is not deterministic");
    expect(hash(no_music_a.wav) == expected_sfx_hash, name + " SFX WAV hash changed");
    check_same_game_bytes(no_music_a, no_music_b, name + " repeated no-music");

    const auto music_a = run_case(arguments, scenario, frames, true, true, name + "-music-a");
    const auto music_b = run_case(arguments, scenario, frames, true, true, name + "-music-b");
    expect(music_a.wav == music_b.wav, name + " music WAV is not deterministic");
    expect(music_a.wav != no_music_a.wav, name + " music did not change the WAV");
    expect(pcm_nonzero(music_a.wav), name + " music WAV is silent");
    check_same_game_bytes(no_music_a, music_a, name + " music/no-music");
    check_same_game_bytes(no_music_a, music_b, name + " music repeat/no-music");
    check_same_game_bytes(music_a, music_b, name + " repeated music");
    std::cout << "[PASS] " << name << " SFX SHA-256 " << hash(no_music_a.wav)
              << "; with music SHA-256 " << hash(music_a.wav)
              << "; repeated WAV and trace/snapshot parity passed\n";
}

} // namespace

int main(const int argc, char* argv[]) {
    try {
        const Arguments arguments = parse_arguments(argc, argv);
        std::error_code error;
        if (!fs::is_directory(arguments.data, error) ||
            !fs::is_directory(arguments.scenarios, error)) {
            std::cout << "SKIP: real data or scenarios are absent\n";
            return 77;
        }
        const fs::path fa = arguments.scenarios / "ep1-fa-top-lanes.json";
        const fs::path multi = arguments.scenarios / "ep1-multiple-sfx-events.json";
        if (!fs::is_regular_file(fa, error) || !fs::is_regular_file(multi, error)) {
            std::cout << "SKIP: PSM integration scenarios are absent\n";
            return 77;
        }
        const epic::core::DataDirectory data(arguments.data);
        for (const char* filename : {"SFX1.PIN", "SONG1.PSM", "EP1.EXE", "EP1.DAT", "ID1.DAT"}) {
            if (data.find(filename) == nullptr) {
                std::cout << "SKIP: required real file is absent: " << filename << '\n';
                return 77;
            }
        }
        fs::create_directories(arguments.output);
        // A sound requested in frame 0 is first heard in frame 1: this one-frame WAV is silent.
        run_scenario(arguments, "fa", "ep1-fa-top-lanes.json", 1,
                     "98fa196bf6e013c8d4909d61748dbd844dee582618c923ccebb346c5920b6adf");
        run_scenario(arguments, "multi", "ep1-multiple-sfx-events.json", 20,
                     "a45a6596a093743f0cd99dad9ececa2452fa9575444e27ac88a961b22f648039");

        // --play has no automatic table-music request, even when the options
        // flag is left at its default.  Its WAV is silent and identical to the
        // explicit no-music path; the API test covers an explicit music request.
        const auto play = run_case(arguments, fa, 1, false, true, "play-default");
        const auto play_no_music = run_case(arguments, fa, 1, false, false, "play-no-music");
        expect(play.wav == play_no_music.wav, "--play changed WAV without an explicit music request");
        expect(!pcm_nonzero(play.wav), "--play produced sound without an explicit request");
        check_same_game_bytes(play, play_no_music, "play default/no-music");
        std::cout << "[PASS] --play remains silent without an explicit music request; SHA-256 "
                  << hash(play.wav) << '\n';
        return 0;
    } catch (const std::exception& exception) {
        std::cerr << "PSM offline integration failed: " << exception.what() << '\n';
        return 1;
    }
}
