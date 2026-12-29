#include "game/table_rules.h"
#include "core/data_locator.h"
#include "core/sha256.h"
#include "ep1_test_access.h"
#include "game/ep1_rules.h"
#include "platform/game_audio.h"
#include "platform/launcher.h"
#include "platform/play_sandbox.h"
#include "synthetic.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <fstream>
#include <optional>
#include <iostream>
#include <limits>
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

std::vector<epic::game::RuleEvent> frame_events(epic::game::ClassicPhysics& physics) {
    std::vector<epic::game::RuleEvent> events;
    physics.run_frame([&events](const std::uint64_t, const unsigned,
                                const epic::game::StepReport& report) {
        events.insert(events.end(), report.rule_events.begin(), report.rule_events.end());
    });
    return events;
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
            throw std::invalid_argument("Unknown EP1 game integration-test argument: " + std::string(argument));
        }
    }
    if (!data || !pinball || !physics) {
        throw std::invalid_argument("--data, --pinball and --physics are required");
    }
    if (result.mode != "all" && result.mode != "parity" && result.mode != "smoke" &&
        result.mode != "refusals" && result.mode != "mute") {
        throw std::invalid_argument("--mode must be all, parity, smoke, refusals or mute");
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

std::string text(const Bytes& bytes) {
    return std::string(reinterpret_cast<const char*>(bytes.data()), bytes.size());
}

void write_scenario(const fs::path& path, const std::string_view kind) {
    std::ofstream output(path, std::ios::binary | std::ios::trunc);
    expect(static_cast<bool>(output), "Cannot create EP1 scenario");
    if (kind == "fa") {
        output << "{\n"
                  "  \"name\":\"m3a-synthetic-real-data-fa-invariant\",\n"
                  "  \"table\":1,\"frames\":1,\n"
                  "  \"ball\":{\"active\":1,\"x\":169,\"y\":31,\"vx\":0,\"vy\":500,"
                  "\"xf\":0,\"yf\":0,\"layer\":0},\n"
                  "  \"inputs\":[0],\"on_drain\":\"continue\",\"serve_on_empty\":false,\n"
                  "  \"mode\":\"physics\"\n"
                  "}\n";
    } else if (kind == "f0") {
        output << "{\n"
                  "  \"name\":\"m3a-synthetic-real-data-f0-invariant\",\n"
                  "  \"table\":1,\"frames\":1,\n"
                  "  \"ball\":{\"active\":1,\"x\":78,\"y\":62,\"vx\":0,\"vy\":500,"
                  "\"xf\":0,\"yf\":0,\"layer\":0},\n"
                  "  \"inputs\":[0],\"on_drain\":\"continue\",\"serve_on_empty\":false,\n"
                  "  \"mode\":\"physics\"\n"
                  "}\n";
    } else if (kind == "f1") {
        output << "{\n"
                  "  \"name\":\"m3a-synthetic-real-data-f1-invariant\",\n"
                  "  \"table\":1,\"frames\":1,\n"
                  "  \"ball\":{\"active\":1,\"x\":263,\"y\":205,\"vx\":10,\"vy\":500,"
                  "\"xf\":0,\"yf\":0,\"layer\":1},\n"
                  "  \"inputs\":[0],\"on_drain\":\"continue\",\"serve_on_empty\":false,\n"
                  "  \"mode\":\"physics\",\"pokes\":{\"extra_gravity\":13}\n"
                  "}\n";
    } else if (kind == "f2" || kind == "f3" || kind == "f4") {
        const int y = kind == "f2" ? 214 : (kind == "f3" ? 230 : 245);
        output << "{\n"
               << "  \"name\":\"m3c-synthetic-real-data-" << kind << "-invariant\",\n"
               << "  \"table\":1,\"frames\":1,\n"
               << "  \"ball\":{\"active\":1,\"x\":49,\"y\":" << y
               << ",\"vx\":0,\"vy\":500,\"xf\":0,\"yf\":0,\"layer\":0},\n"
               << "  \"inputs\":[0],\"on_drain\":\"continue\",\"serve_on_empty\":false,\n"
               << "  \"mode\":\"physics\"\n"
               << "}\n";
    } else if (kind == "fbleft") {
        output << "{\n"
                  "  \"name\":\"m3k-synthetic-real-data-fb-left-lane-scan-invariant\",\n"
                  "  \"table\":1,\"frames\":1,\n"
                  "  \"ball\":{\"active\":1,\"x\":98,\"y\":30,\"vx\":0,\"vy\":500,"
                  "\"xf\":0,\"yf\":0,\"layer\":0},\n"
                  "  \"inputs\":[0],\"on_drain\":\"continue\",\"serve_on_empty\":false,\n"
                  "  \"mode\":\"physics\"\n"
                  "}\n";
    } else if (kind == "f8kickback") {
        output << "{\n"
                  "  \"name\":\"m3j-synthetic-real-data-left-kickback-scan-invariant\",\n"
                  "  \"table\":1,\"frames\":1,\n"
                  "  \"ball\":{\"active\":1,\"x\":29,\"y\":391,\"vx\":0,\"vy\":0,"
                  "\"xf\":0,\"yf\":0,\"layer\":0},\n"
                  "  \"inputs\":[0],\"on_drain\":\"stop\",\"serve_on_empty\":false,\n"
                  "  \"mode\":\"physics\"\n"
                  "}\n";
    } else if (kind == "f6right") {
        output << "{\n"
                  "  \"name\":\"m3h-synthetic-real-data-right-sink-scan-invariant\",\n"
                  "  \"table\":1,\"frames\":1,\n"
                  "  \"ball\":{\"active\":1,\"x\":255,\"y\":206,\"vx\":0,\"vy\":500,"
                  "\"xf\":0,\"yf\":0,\"layer\":0},\n"
                  "  \"inputs\":[0],\"on_drain\":\"continue\",\"serve_on_empty\":false,\n"
                  "  \"mode\":\"physics\"\n"
                  "}\n";
    } else {
        throw std::invalid_argument("Unknown EP1 scenario kind");
    }
    output.close();
    expect(static_cast<bool>(output), "Cannot finish EP1 scenario");
}

void check_real_score_display(const Arguments& arguments, const fs::path& scenario_path) {
    const epic::core::DataDirectory data(arguments.data);
    epic::platform::PlaySession session(data, 1, true);
    session.reset_interactive();
    const auto scenario = epic::game::parse_scenario_file(scenario_path);
    epic::platform::apply_play_scenario(session.physics(), scenario);
    session.physics().set_input(epic::game::FrameInput{});
    session.physics().run_frame();
    expect(session.rules() != nullptr && session.rules()->score(0) == 2050000,
           "Real-data FA invariant did not award 2,050,000");
    const auto* presentation = session.rules()->presentation();
    expect(presentation != nullptr && presentation->message.has_value(),
           "Real-data FA did not produce the additive M3b message");
    const auto& message = *presentation->message;
    expect(message.ds_offset == 1076 && message.mode_word == 1 && message.position == 1600 &&
               message.serial == 1 && message.counter == 2 && message.render_frames == 1 &&
               message.frames_remaining == 259 &&
               message.effect_support == epic::game::MessageEffectSupport::static_only,
           "Real-data FA message AX/DI/serial/counter invariant mismatch");
    expect(presentation->lamp_draws.size() == 3 && presentation->lamp_states.size() == 62 &&
               presentation->lamp_sprites.size() == 62 && presentation->lamp_states[2] == 1,
           "Real-data FA lamp update/handler invariant mismatch");
    // Prove that the displayed bytes come from the user's EXE at message.exe_offset.
    const auto exe_bytes = session.assets().executable.file_bytes();
    expect(message.exe_offset + message.bytes.size() < exe_bytes.size(),
           "Real-data message EXE offset is out of range");
    for (std::size_t index = 0; index < message.bytes.size(); ++index) {
        expect(std::to_integer<std::uint8_t>(exe_bytes[message.exe_offset + index]) == message.bytes[index],
               "Real-data message bytes were not read live from EP1.EXE");
    }
    expect(std::to_integer<std::uint8_t>(exe_bytes[message.exe_offset + message.bytes.size()]) == 0,
           "Real-data message EXE string is not terminated at the expected byte");

    const auto full = session.render(true, 0);
    const auto camera = session.render(false, 160);
    expect(full.width == 320 && full.height == 420 && camera.width == 320 && camera.height == 260,
           "EP1 M3b renderer dimensions mismatch");
    // Both views append the same 20-row strip and big-digit rectangles.
    for (std::uint32_t y = 2; y < 19; ++y) {
        for (std::uint32_t x = 196; x < 316; ++x) {
            const std::size_t full_offset = static_cast<std::size_t>(400U + y) * 320U + x;
            const std::size_t camera_offset = static_cast<std::size_t>(240U + y) * 320U + x;
            expect(full.pixels[full_offset] == camera.pixels[camera_offset],
                   "EP1 big-digit score strip is not identical in full and camera views");
        }
    }
    const auto dots = epic::platform::generate_dot_text(message, session.assets().sprites);
    expect(dots.rejection == epic::platform::DotTextRejection::none && !dots.dots.empty(),
           "Real-data FA DotText generation failed");
    for (const auto offset : dots.dots) {
        if (offset >= 0 && offset < 320 * 240) {
            const auto index = static_cast<std::size_t>(offset);
            expect(full.pixels[index] == 255 && camera.pixels[index] == 255,
                   "Real-data FA window dot overlay is missing in full/camera view");
        }
    }
    bool selector_refused = false;
    try {
        static_cast<void>(session.selector());
    } catch (const std::logic_error&) {
        selector_refused = true;
    }
    expect(selector_refused, "EP1 --game exposed an EP2/EP13 selector");
    std::cout << "[PASS] real-data FA live EXE message, lamps, dots and 20-row score strip\n";
}

void complete_fa_set_real(epic::platform::PlaySession& session) {
    for (const int x : {169, 189, 220, 250}) {
        epic::game::SensorContext context;
        context.physics = &session.physics();
        context.ball_index = 0;
        context.value = 0xfa;
        context.layer = 0;
        context.x = static_cast<std::int16_t>(x);
        context.y = 31;
        context.lockout = session.physics().sensor_lockout();
        context.cooldown = session.physics().sensor_cooldown();
        context.tilted = session.physics().tilted();
        expect(session.rules()->dispatch_sensor(context), "Real-data FA set dispatch was refused");
    }
}

void check_fa_multiplier_cap(const Arguments& arguments) {
    const epic::core::DataDirectory data(arguments.data);
    epic::platform::PlaySession session(data, 1, true, true);
    session.reset_interactive();
    for (unsigned set = 0; set < 4; ++set) {
        complete_fa_set_real(session);
        const auto* ep1 = dynamic_cast<const epic::game::Ep1RulesRuntime*>(session.rules());
        expect(ep1 != nullptr && ep1->player_state(0).bonus_multiplier == set + 2U,
               "Real-data FA multiplier progression mismatch");
        const auto* presentation = session.rules()->presentation();
        expect(presentation != nullptr && presentation->message_serial == set + 2U,
               "Real-data FA message serial progression mismatch");
        static_cast<void>(session.rules()->take_events());
    }
    const auto* presentation = session.rules()->presentation();
    expect(presentation != nullptr, "Real-data FA presentation is missing");
    const auto writes_before = presentation->lamp_writes.size();
    complete_fa_set_real(session);
    const auto* ep1 = dynamic_cast<const epic::game::Ep1RulesRuntime*>(session.rules());
    expect(ep1 != nullptr && ep1->player_state(0).bonus_multiplier == 5 &&
               session.rules()->score(0) == 13000000 && session.rules()->score_refreshes() == 26,
           "Real-data FA cap score/refresh mismatch");
    presentation = session.rules()->presentation();
    expect(presentation != nullptr && presentation->message_serial == 5 &&
               presentation->lamp_writes.size() == writes_before + 20U,
           "Real-data FA cap emitted an extra message or changed lamp writes");
    const auto events = session.rules()->take_events();
    expect(std::none_of(events.begin(), events.end(), [](const epic::game::RuleEvent& event) {
               return event.kind == epic::game::RuleEventKind::message;
           }) &&
               std::count_if(events.begin(), events.end(), [](const epic::game::RuleEvent& event) {
                   return event.kind == epic::game::RuleEventKind::score_refresh;
               }) == 5,
           "Real-data FA cap event stream mismatch");
    std::cout << "[PASS] real-data FA multiplier-cap message suppression and score invariants\n";
}

void check_center_hole_objective(const Arguments& arguments) {
    const epic::core::DataDirectory data(arguments.data);
    epic::platform::PlaySession session(data, 1, true, true);
    session.reset_interactive();
    static_cast<void>(session.rules()->take_events()); // Discard the reset's new_game event.
    epic::game::SensorContext context;
    context.physics = &session.physics();
    context.ball_index = 0;
    context.value = 0xf6;
    context.layer = 0;
    context.x = 183;
    context.y = 146;
    context.tilted = false;
    expect(session.rules()->dispatch_sensor(context), "Real-data F6 entry was refused");
    const auto* ep1 = dynamic_cast<const epic::game::Ep1RulesRuntime*>(session.rules());
    expect(ep1 != nullptr && ep1->player_state(0).req_database == 4 &&
               ep1->bonus_power_ups() == 1 && ep1->center_hole_timer() == 49,
           "Real-data F6 entry objective/bonus mismatch");
    const auto entry_events = session.rules()->take_events();
    expect(entry_events.size() == 2 && entry_events[0].kind == epic::game::RuleEventKind::audio &&
               entry_events[0].value == 11 && entry_events[1].kind == epic::game::RuleEventKind::lamp &&
               entry_events[1].value == 53 && entry_events[1].auxiliary == 2,
           "Real-data F6 entry event order mismatch");
    expect(session.rules()->dispatch_sensor(context) && ep1->center_hole_timer() == 48 &&
               ep1->bonus_power_ups() == 1 && session.rules()->take_events().empty(),
           "Real-data F6 entry incremented twice");
    unsigned guard = 0;
    while (ep1->center_hole_timer() != 0) {
        expect(session.rules()->dispatch_sensor(context), "Real-data F6 timer dispatch was refused");
        expect(++guard < 60, "Real-data F6 timer did not eject");
    }
    expect(session.rules()->score(0) == 500000 && ep1->game_state().power_level == 1 &&
               ep1->player_state(0).req_database == 4 && ep1->bonus_power_ups() == 1,
           "Real-data F6 first award mismatch");
    const auto run_entry = [&]() {
        expect(session.rules()->dispatch_sensor(context), "Real-data F6 re-entry was refused");
        unsigned entry_guard = 0;
        while (ep1->center_hole_timer() != 0) {
            expect(session.rules()->dispatch_sensor(context), "Real-data F6 timer dispatch was refused");
            expect(++entry_guard < 60, "Real-data F6 re-entry timer did not eject");
        }
    };
    run_entry();
    expect(session.rules()->score(0) == 1000000 && ep1->game_state().power_level == 2 &&
               ep1->bonus_power_ups() == 2,
           "Real-data F6 second award mismatch");
    session.rules()->ball_lost(session.physics());
    expect(session.rules()->score(0) == 1000000 && ep1->game_state().power_level == 0 &&
               ep1->player_state(0).req_database == 4 && ep1->bonus_power_ups() == 2,
           "Real-data F6 non-tilted ball reset mismatch");
    run_entry();
    expect(ep1->bonus_power_ups() == 3, "Real-data F6 bonus did not persist without tilt");
    session.physics().set_tilted(true);
    session.rules()->ball_lost(session.physics());
    expect(ep1->player_state(0).req_database == 4 && ep1->bonus_power_ups() == 0,
           "Real-data F6 tilt reset mismatch");
    session.rules()->new_game(session.physics());
    expect(ep1->player_state(0).req_database == 0 && ep1->bonus_power_ups() == 0 &&
               session.rules()->score(0) == 0,
           "Real-data F6 new-game reset mismatch");

    static_cast<void>(session.rules()->take_events());
    epic::game::SensorContext tilted_context;
    tilted_context.physics = &session.physics();
    tilted_context.ball_index = 0;
    tilted_context.value = 0xf6;
    tilted_context.layer = 0;
    tilted_context.x = 183;
    tilted_context.y = 146;
    tilted_context.tilted = true;
    session.physics().set_tilted(true);
    expect(session.rules()->dispatch_sensor(tilted_context), "Real-data tilted F6 entry was refused");
    ep1 = dynamic_cast<const epic::game::Ep1RulesRuntime*>(session.rules());
    expect(ep1 != nullptr && ep1->player_state(0).req_database == 4 &&
               ep1->bonus_power_ups() == 1 && ep1->center_hole_timer() == 49 &&
               session.rules()->score(0) == 0,
           "Real-data tilted F6 entry mismatch");
    guard = 0;
    while (ep1->center_hole_timer() != 0) {
        expect(session.rules()->dispatch_sensor(tilted_context), "Real-data tilted F6 timer was refused");
        expect(++guard < 60, "Real-data tilted F6 timer did not eject");
    }
    expect(session.rules()->score(0) == 0 && ep1->game_state().power_level == 0 &&
               ep1->player_state(0).req_database == 4 && ep1->bonus_power_ups() == 1 &&
               ep1->center_hole_timer() == 0,
           "Real-data tilted F6 award was not suppressed");
    session.rules()->ball_lost(session.physics());
    expect(ep1->player_state(0).req_database == 4 && ep1->bonus_power_ups() == 0,
           "Real-data tilted F6 ball-end reset mismatch");
    std::cout << "[PASS] real-data F6 entry objective, tilted award suppression and tilt-scoped bonus counter\n";
}

void check_flipper_lane_rotation(const Arguments& arguments) {
    const epic::core::DataDirectory data(arguments.data);
    epic::platform::PlaySession legacy(data, 1, true, true);
    legacy.reset_interactive();
    static_cast<void>(legacy.rules()->take_events());
    legacy.physics().set_input(epic::game::FrameInput{epic::game::InputBit::left});
    legacy.rules()->before_gravity(legacy.physics());
    const auto* legacy_ep1 = dynamic_cast<const epic::game::Ep1RulesRuntime*>(legacy.rules());
    const auto* legacy_presentation = legacy.rules()->presentation();
    expect(legacy_ep1 != nullptr && !legacy_ep1->flipper_lane_rotation_enabled() &&
               legacy_presentation != nullptr && legacy_presentation->lamp_writes.empty() &&
               (legacy_ep1->player_state(0).top_lanes == std::array<std::uint8_t, 4>{2, 2, 2, 2}),
           "Real-data legacy flipper input changed default-off state");

    epic::platform::PlaySession session(data, 1, true, true, true);
    session.reset_interactive();
    static_cast<void>(session.rules()->take_events());
    session.physics().set_input(epic::game::FrameInput{epic::game::InputBit::left});
    session.rules()->before_gravity(session.physics());
    const auto* ep1 = dynamic_cast<const epic::game::Ep1RulesRuntime*>(session.rules());
    auto* presentation = session.rules()->presentation();
    expect(ep1 != nullptr && ep1->flipper_lane_rotation_enabled() && presentation != nullptr &&
               presentation->lamp_writes.size() == 5,
           "Real-data M3f initial rotation/lamp count mismatch");
    for (std::size_t index = 0; index < 4; ++index) {
        const auto& write = presentation->lamp_writes[index];
        expect(write.handler == "EP1.flipper_lane_change" && write.slot == index + 2U &&
                   write.state == 2,
               "Real-data M3f lane mirror mismatch");
    }
    const auto& skill_write = presentation->lamp_writes[4];
    expect(skill_write.handler == "EP1.flipper_lane_change" && skill_write.slot == 2 &&
               skill_write.state == 3,
           "Real-data M3f skill lamp state mismatch");
    session.rules()->before_gravity(session.physics());
    expect(session.rules()->presentation()->lamp_writes.size() == 5,
           "Real-data M3f held flipper rotated twice");
    session.physics().set_input(epic::game::FrameInput{});
    session.rules()->before_gravity(session.physics());
    expect(session.rules()->presentation()->lamp_writes.size() == 5,
           "Real-data M3f release rotated without a new press");

    epic::game::SensorContext context;
    context.physics = &session.physics();
    context.ball_index = 0;
    context.value = 0xfa;
    context.layer = 0;
    context.x = 169;
    context.y = 31;
    expect(session.rules()->dispatch_sensor(context), "Real-data M3f FA setup dispatch failed");
    const auto score_before = session.rules()->score(0);
    const auto writes_before = session.rules()->presentation()->lamp_writes.size();
    session.physics().set_input(epic::game::FrameInput{epic::game::InputBit::right});
    session.rules()->before_gravity(session.physics());
    presentation = session.rules()->presentation();
    expect((ep1->player_state(0).top_lanes == std::array<std::uint8_t, 4>{2, 2, 2, 1}) &&
               presentation->lamp_writes.size() == writes_before + 4U &&
               session.rules()->score(0) == score_before,
           "Real-data M3f rotation direction/score mismatch");
    std::cout << "[PASS] real-data M3f flipper lane rotation and library default-off\n";
}

void check_m3f_cli(const Arguments& arguments, const fs::path& temporary) {
    const std::string data = arguments.data.string();
    const std::string scenario = (fs::path(EPIC_SOURCE_SCENARIO_DIR) / "ep1-plunger-flippers.json").string();
    const auto legacy = temporary / "m3f-legacy.jsonl";
    run_success(arguments.physics,
                {"--data", data, "--table", "1", "--frames", "120", "--scenario", scenario,
                 "--trace", legacy.string()});
    expect(hash(read_bytes(legacy)) == "2a49fe195002ece38262013003597ad24d6255081d296e79d509d8280d6b9d66",
           "M3f default-off changed the legacy physics hash");

    const auto off_native = temporary / "m3f-off-native.jsonl";
    const auto off_app = temporary / "m3f-off-app.jsonl";
    run_success(arguments.physics,
                {"--data", data, "--table", "1", "--game", "--legacy-dmd", "--frames", "120", "--scenario", scenario,
                 "--trace", off_native.string()});
    run_success(arguments.pinball,
                {"--data", data, "--table", "1", "--game", "--legacy-dmd", "--headless", "--frames", "120",
                 "--scenario", scenario, "--trace", off_app.string()});
    const Bytes off_bytes = read_bytes(off_native);
    expect(off_bytes == read_bytes(off_app) &&
               text(off_bytes).find("EP1.flipper_lane_change") == std::string::npos,
           "M3f default-off CLI traces differ or contain rotation");
    // Current default-off compatibility baseline, not a pre-M3f/original golden.
    expect(hash(off_bytes) == "76981af2b9a299b839c11464e740a9c999232c650551c18c975978e5ccb1bfc9",
           "M3f default-off game baseline changed");

    const auto on_native = temporary / "m3f-on-native.jsonl";
    const auto on_app = temporary / "m3f-on-app.jsonl";
    run_success(arguments.physics,
                {"--data", data, "--table", "1", "--game", "--legacy-dmd", "--flipper-lane-rotation",
                 "--frames", "120", "--scenario", scenario, "--trace", on_native.string()});
    run_success(arguments.pinball,
                {"--data", data, "--table", "1", "--game", "--legacy-dmd", "--headless", "--flipper-lane-rotation",
                 "--frames", "120", "--scenario", scenario, "--trace", on_app.string()});
    const Bytes on_bytes = read_bytes(on_native);
    expect(on_bytes == read_bytes(on_app) && on_bytes != off_bytes &&
               text(on_bytes).find("EP1.flipper_lane_change") != std::string::npos,
           "M3f opt-in CLI traces are not identical or do not contain rotation");
    // Port-only opt-in baseline; this is not an original-execution golden.
    expect(hash(on_bytes) == "98db252c38752c9014aba3bd2de8da199e9717491f6b89855b26c64988aa09af",
           "M3f opt-in game baseline changed");
    expect(command_status(arguments.physics,
                          {"--data", data, "--table", "1", "--flipper-lane-rotation"}) != 0,
           "Native M3f flag was accepted outside --game");
    expect(command_status(arguments.pinball,
                          {"--data", data, "--table", "1", "--play", "--flipper-lane-rotation"}) != 0,
           "App M3f flag was accepted outside --game");

    // S5d: the default game rotates in both programs; only the older cycle needs the flag.
    const auto trace = [&](const std::string& name, const std::vector<std::string>& extra) {
        const auto native = temporary / ("s5d-" + name + "-native.jsonl");
        const auto app = temporary / ("s5d-" + name + "-app.jsonl");
        std::vector<std::string> values{"--data", data, "--table", "1", "--game", "--frames", "120",
                                        "--scenario", scenario};
        values.insert(values.end(), extra.begin(), extra.end());
        auto app_values = values;
        values.insert(values.end(), {"--trace", native.string()});
        app_values.insert(app_values.end(), {"--headless", "--trace", app.string()});
        run_success(arguments.physics, values);
        run_success(arguments.pinball, app_values);
        const auto bytes = read_bytes(native);
        expect(bytes == read_bytes(app), "S5d app and native rotation traces differ");
        return bytes;
    };
    const auto rotates = [](const Bytes& bytes) {
        return text(bytes).find("EP1.flipper_lane_change") != std::string::npos;
    };
    const auto current = trace("default", {});
    const auto simple = trace("simple", {"--legacy-ball-cycle"});
    const auto forced = trace("forced", {"--legacy-ball-cycle", "--flipper-lane-rotation"});
    expect(rotates(current) && current == trace("flag", {"--flipper-lane-rotation"}),
           "S5d default game does not rotate the lanes");
    expect(!rotates(simple) && rotates(forced), "S5d compatibility cycle rotation mismatch");
    // Port baselines recorded with the S5c build.
    expect(hash(simple) == "50a65cf4d20ac93c0480e3ea8587a6e6a48c145775a8d31aae77563e5cd6ff47" &&
               hash(forced) == "3ce1a784543bc494db6cd7237f1b2c51c3cd63cd3dae08ef3333dfecaf1fecd2",
           "S5d changed the S5c compatibility traces");
    std::cout << "[PASS] M3f/S5d CLI rotation matrix and legacy hash preservation; default trace SHA-256 "
              << hash(current) << '\n';
}

void check_one_way_gates(const Arguments& arguments) {
    const epic::core::DataDirectory data(arguments.data);
    epic::platform::PlaySession session(data, 1, true, true);
    session.reset_interactive();
    static_cast<void>(session.rules()->take_events());
    const auto make_context = [&](const std::uint8_t value, const int x, const int y,
                                  const std::int16_t vx) {
        epic::game::SensorContext context;
        context.physics = &session.physics();
        context.ball_index = 0;
        context.value = value;
        context.layer = 0;
        context.x = static_cast<std::int16_t>(x);
        context.y = static_cast<std::int16_t>(y);
        context.vx = vx;
        context.tilted = false;
        return context;
    };
    const auto expect_audio = [&](const std::uint32_t rate) {
        const auto events = session.rules()->take_events();
        expect(events.size() == 1 && events[0].kind == epic::game::RuleEventKind::audio &&
                   events[0].value == 17 && events[0].auxiliary == rate,
               "Real-data one-way gate audio/rate mismatch");
    };

    auto fc = make_context(0xfc, 244, 369, 0);
    expect(session.rules()->dispatch_sensor(fc) && fc.lockout == 15 && fc.writeback == 0 &&
               session.rules()->take_events().empty(),
           "Real-data FC debounce mismatch");

    auto left = make_context(0xfd, 140, 20, -25);
    expect(session.rules()->dispatch_sensor(left) && left.writeback == 1 && left.x == 143 &&
               left.vx == 25 && left.lockout == 2 && left.cooldown == 0,
           "Real-data FD reflection mismatch");
    expect_audio(5500);
    auto left_reject = make_context(0xfd, 140, 20, 10);
    expect(session.rules()->dispatch_sensor(left_reject) && left_reject.writeback == 0 &&
               left_reject.x == 140 && left_reject.vx == 10 && left_reject.lockout == 2 &&
               session.rules()->take_events().empty(),
           "Real-data FD direction refusal mismatch");
    auto left_wrapped = make_context(0xfd, 140, 20, std::numeric_limits<std::int16_t>::min());
    expect(session.rules()->dispatch_sensor(left_wrapped), "Real-data FD wrapped dispatch failed");
    expect_audio(3000);

    auto right = make_context(0xfe, 269, 30, 25);
    expect(session.rules()->dispatch_sensor(right) && right.writeback == 1 && right.x == 266 &&
               right.vx == -25 && right.cooldown == 2 && right.lockout == 0,
           "Real-data FE reflection mismatch");
    expect_audio(8500);
    auto right_reject = make_context(0xfe, 269, 30, -10);
    expect(session.rules()->dispatch_sensor(right_reject) && right_reject.writeback == 0 &&
               right_reject.x == 269 && right_reject.vx == -10 && right_reject.cooldown == 2 &&
               session.rules()->take_events().empty(),
           "Real-data FE direction refusal mismatch");
    auto right_wrapped = make_context(0xfe, 269, 30, std::numeric_limits<std::int16_t>::max());
    expect(session.rules()->dispatch_sensor(right_wrapped), "Real-data FE wrapped dispatch failed");
    expect_audio(5900);
    std::cout << "[PASS] real-data FC/FD/FE debounce, reflection, pitch and cooldown boundaries\n";
}

void check_right_sink(const Arguments& arguments) {
    const epic::core::DataDirectory data(arguments.data);
    epic::platform::PlaySession session(data, 1, true, true);
    session.reset_interactive();
    static_cast<void>(session.rules()->take_events());
    auto* ep1 = dynamic_cast<epic::game::Ep1RulesRuntime*>(session.rules());
    expect(ep1 != nullptr, "Real-data right-sink rules runtime is absent");
    const auto make_context = [&](const std::uint8_t value, const int x, const int y) {
        epic::game::SensorContext context;
        context.physics = &session.physics();
        context.ball_index = 0;
        context.value = value;
        context.layer = 0;
        context.x = static_cast<std::int16_t>(x);
        context.y = static_cast<std::int16_t>(y);
        context.lockout = session.physics().sensor_lockout();
        context.cooldown = session.physics().sensor_cooldown();
        context.tilted = false;
        return context;
    };
    const auto advance = [&](epic::game::SensorContext& context, const std::uint8_t target) {
        unsigned guard = 0;
        while (ep1->right_sink_timer() != target) {
            expect(session.rules()->dispatch_sensor(context), "Real-data right-sink timer was refused");
            expect(++guard < 100U, "Real-data right-sink timer did not reach its target");
        }
    };

    auto context = make_context(0xf6, 260, 212);
    expect(session.rules()->dispatch_sensor(context) && ep1->right_sink_timer() == 79 &&
               ep1->right_sink_count() == 1 && ep1->bonus_ramps() == 1 &&
               ep1->player_state(0).req_basic_io == 4 && ep1->player_state(0).req_ai == 4 &&
               ep1->player_state(0).req_ai2 == 4 && ep1->player_state(0).req_database == 2 &&
               ep1->player_state(0).sink_count_for_gate == 1,
           "Real-data F6 right-sink entry mismatch");
    const auto entry_events = session.rules()->take_events();
    expect(entry_events.size() == 2 && entry_events[0].kind == epic::game::RuleEventKind::audio &&
               entry_events[0].value == 11 && entry_events[1].kind == epic::game::RuleEventKind::lamp &&
               entry_events[1].value == 54 && entry_events[1].auxiliary == 2,
           "Real-data right-sink entry event order mismatch");
    expect(session.rules()->dispatch_sensor(context) && ep1->right_sink_timer() == 78 &&
               ep1->right_sink_count() == 1 && session.rules()->take_events().empty(),
           "Real-data right-sink entry incremented twice");

    advance(context, 74);
    expect(session.rules()->score(0) == 50000 && session.rules()->score_refreshes() == 1 &&
               ep1->left_lane_msg_toggle() == 1,
           "Real-data first right-sink award mismatch");
    auto events = session.rules()->take_events();
    expect(events.size() == 4 && events[0].kind == epic::game::RuleEventKind::audio_sweep &&
               events[0].value == 10 && events[0].extra == 14000 &&
               events[1].kind == epic::game::RuleEventKind::message && events[1].value == 1537 &&
               events[1].auxiliary == 3 && events[2].kind == epic::game::RuleEventKind::unsupported &&
               events[2].handler == "EP1.message.effect" && events[2].value == 3 &&
               events[2].auxiliary == 1537 && events[3].kind == epic::game::RuleEventKind::score_refresh,
           "Real-data first right-sink award event order mismatch");
    const auto* presentation = session.rules()->presentation();
    expect(presentation != nullptr && !presentation->message && presentation->message_serial == 0,
           "Real-data effect-3 right-sink message fabricated presentation state");

    advance(context, 40);
    events = session.rules()->take_events();
    expect(ep1->right_sink_timer() == 40 && events.size() == 3 &&
               events[0].kind == epic::game::RuleEventKind::lamp && events[0].value == 54 &&
               events[1].kind == epic::game::RuleEventKind::lamp && events[1].value == 55 &&
               events[2].kind == epic::game::RuleEventKind::audio && events[2].value == 11,
           "Real-data right-sink timer-40 actions mismatch");
    advance(context, 0);
    expect(context.writeback == 1 && context.x == 247 && context.y == 232 && context.vx == -120 &&
               context.vy == 90 && context.lockout == 15,
           "Real-data right-sink eject mismatch");
    events = session.rules()->take_events();
    expect(events.size() == 2 && events[0].kind == epic::game::RuleEventKind::audio &&
               events[0].value == 11 && events[1].kind == epic::game::RuleEventKind::lamp &&
               events[1].value == 55 && events[1].auxiliary == 1,
           "Real-data right-sink eject event order mismatch");

    context = make_context(0xf7, 0, 0);
    expect(session.rules()->dispatch_sensor(context) && ep1->right_sink_timer() == 79 &&
               ep1->right_sink_count() == 2 && ep1->bonus_ramps() == 2 &&
               ep1->player_state(0).sink_count_for_gate == 2,
           "Real-data direct F7 second entry mismatch");
    static_cast<void>(session.rules()->take_events());
    advance(context, 74);
    expect(session.rules()->score(0) == 100000 && session.rules()->score_refreshes() == 2 &&
               ep1->left_lane_msg_toggle() == 0,
           "Real-data second right-sink award mismatch");
    events = session.rules()->take_events();
    expect(events.size() == 3 && events[1].kind == epic::game::RuleEventKind::message &&
               events[1].value == 1561 && events[1].auxiliary == 3 &&
               events[2].kind == epic::game::RuleEventKind::score_refresh,
           "Real-data closed-gate second message or unsupported dedup mismatch");
    advance(context, 0);
    static_cast<void>(session.rules()->take_events());

    context = make_context(0xf6, 220, 212);
    const auto initial_gate_buffer = session.physics().collision_buffer();
    expect(session.rules()->dispatch_sensor(context) && ep1->right_sink_timer() == 79 &&
               ep1->right_sink_count() == 3 && ep1->bonus_ramps() == 3 &&
               ep1->player_state(0).sink_count_for_gate == 3 && ep1->player_state(0).gate0_open == 1,
           "Real-data third right-sink entry did not open gate0");
    events = session.rules()->take_events();
    expect(events.size() == 3 && events[0].kind == epic::game::RuleEventKind::audio &&
               events[0].value == 11 && events[1].kind == epic::game::RuleEventKind::lamp &&
               events[1].value == 61 && events[1].auxiliary == 2 &&
               events[2].kind == epic::game::RuleEventKind::lamp && events[2].value == 54 &&
               events[2].auxiliary == 2,
           "Real-data third right-sink entry event order mismatch");
    auto expected_gate_buffer = initial_gate_buffer;
    for (const auto offset : epic::game::ep1_gate0_test_offsets) {
        expected_gate_buffer.at(offset) = 1;
    }
    expect(session.physics().collision_buffer() == expected_gate_buffer,
           "Real-data gate0 changed pixels outside the exact 24-offset set");
    advance(context, 74);
    expect(session.rules()->score(0) == 150000 && session.rules()->score_refreshes() == 3 &&
               ep1->left_lane_msg_toggle() == 1,
           "Real-data third right-sink award mismatch");
    events = session.rules()->take_events();
    expect(events.size() == 3 && events[1].kind == epic::game::RuleEventKind::message &&
               events[1].value == 1537,
           "Real-data third right-sink message mismatch");
    advance(context, 0);
    static_cast<void>(session.rules()->take_events());

    auto perturbed_gate_buffer = expected_gate_buffer;
    for (const auto offset : epic::game::ep1_gate0_test_offsets) {
        perturbed_gate_buffer.at(offset) = 0x5a;
    }
    perturbed_gate_buffer.at(0) = 0x6b;
    session.physics().write_ep1_collision_pixels(epic::game::ep1_gate0_test_offsets, 0x5a);
    constexpr std::array<std::uint32_t, 1> sentinel{0U};
    session.physics().write_ep1_collision_pixels(sentinel, 0x6b);
    expect(session.physics().collision_buffer() == perturbed_gate_buffer,
           "Real-data gate perturbation setup mismatch");
    for (const auto offset : epic::game::ep1_gate0_test_offsets) {
        expected_gate_buffer.at(offset) = 1;
    }
    expected_gate_buffer.at(0) = 0x6b;

    context = make_context(0xf7, 0, 0);
    expect(session.rules()->dispatch_sensor(context) && ep1->right_sink_count() == 4 &&
               ep1->bonus_ramps() == 4 && ep1->player_state(0).sink_count_for_gate == 4 &&
               ep1->player_state(0).gate0_open == 1,
           "Real-data direct F7 gate-open re-entry mismatch");
    events = session.rules()->take_events();
    expect(events.size() == 3 && events[1].kind == epic::game::RuleEventKind::lamp &&
               events[1].value == 61 && session.physics().collision_buffer() == expected_gate_buffer,
           "Real-data gate-open re-entry did not repeat the exact gate writes");
    advance(context, 74);
    expect(session.rules()->score(0) == 200000 && session.rules()->score_refreshes() == 4 &&
               ep1->left_lane_msg_toggle() == 0,
           "Real-data fourth right-sink award mismatch");
    events = session.rules()->take_events();
    expect(events.size() == 3 && events[1].kind == epic::game::RuleEventKind::message &&
               events[1].value == 1583 && events[1].auxiliary == 3,
           "Real-data open-gate 1583 message mismatch");
    advance(context, 0);
    static_cast<void>(session.rules()->take_events());

    session.rules()->ball_lost(session.physics());
    expect(ep1->player_state(0).gate0_open == 1 && ep1->player_state(0).sink_count_for_gate == 4 &&
               ep1->bonus_ramps() == 4 && session.physics().collision_buffer() == expected_gate_buffer &&
               session.rules()->score(0) == 200000,
           "Real-data ordinary ball loss did not preserve gate0 state");
    static_cast<void>(session.rules()->take_events());

    epic::game::Ep1RulesTestAccess::set_kicker_lit(*ep1, 0, 2);
    context = make_context(0xf6, 220, 212);
    expect(session.rules()->dispatch_sensor(context) && ep1->right_sink_timer() == 79,
           "Real-data non-1 ordinary entry was refused");
    static_cast<void>(session.rules()->take_events());
    advance(context, 74);
    expect(session.rules()->score(0) == 250000 && session.rules()->score_refreshes() == 5 &&
               ep1->player_state(0).kicker_lit == 2 && ep1->left_lane_msg_toggle() == 1 &&
               ep1->right_sink_timer() == 74,
           "Real-data non-1 ordinary award mismatch");
    events = session.rules()->take_events();
    expect(events.size() == 3 && events[0].kind == epic::game::RuleEventKind::audio_sweep &&
               events[1].kind == epic::game::RuleEventKind::message && events[1].value == 1537 &&
               events[2].kind == epic::game::RuleEventKind::score_refresh &&
               events[2].value == 250000 && events[2].auxiliary == 5,
           "Real-data non-1 ordinary event order mismatch");
    advance(context, 0);
    static_cast<void>(session.rules()->take_events());

    session.rules()->new_game(session.physics());
    expect(ep1->player_state(0).gate0_open == 0 && ep1->player_state(0).sink_count_for_gate == 0 &&
               ep1->right_sink_count() == 0 && ep1->bonus_ramps() == 0 &&
               ep1->left_lane_msg_toggle() == 0 && session.physics().collision_buffer() == initial_gate_buffer,
           "Real-data new game did not reset gate0 and the initial collision buffer");
    std::cout << "[PASS] real-data right-sink gate opening, 1583, persistence, non-1 ordinary and reset\n";
}

void check_gate_kickback(const Arguments& arguments) {
    const epic::core::DataDirectory data(arguments.data);
    epic::platform::PlaySession session(data, 1, true, true);
    session.reset_interactive();
    static_cast<void>(session.rules()->take_events());
    auto* ep1 = dynamic_cast<epic::game::Ep1RulesRuntime*>(session.rules());
    expect(ep1 != nullptr, "Real-data M3j rules runtime is absent");
    const auto initial_buffer = session.physics().collision_buffer();
    const auto make_context = [&](const std::uint8_t value, const int x, const int y,
                                  const std::uint8_t layer, const bool tilted) {
        epic::game::SensorContext context;
        context.physics = &session.physics();
        context.ball_index = 0;
        context.value = value;
        context.layer = layer;
        context.x = static_cast<std::int16_t>(x);
        context.y = static_cast<std::int16_t>(y);
        context.lockout = session.physics().sensor_lockout();
        context.cooldown = session.physics().sensor_cooldown();
        context.tilted = tilted;
        return context;
    };
    const auto complete_right_sink = [&]() {
        auto context = make_context(0xf6, 260, 212, 0, false);
        expect(session.rules()->dispatch_sensor(context), "Real-data M3j setup entry was refused");
        unsigned guard = 0;
        while (ep1->right_sink_timer() != 0) {
            expect(session.rules()->dispatch_sensor(context), "Real-data M3j setup timer was refused");
            expect(++guard < 100U, "Real-data M3j setup did not eject");
        }
    };
    for (unsigned entry = 0; entry < 3; ++entry) {
        complete_right_sink();
    }
    expect(session.rules()->score(0) == 150000 && ep1->player_state(0).gate0_open == 1 &&
               ep1->player_state(0).sink_count_for_gate == 3 && ep1->left_lane_msg_toggle() == 1,
           "Real-data M3j gate setup mismatch");
    auto expected_open = initial_buffer;
    for (const auto offset : epic::game::ep1_gate0_test_offsets) {
        expected_open.at(offset) = 1;
    }
    expect(session.physics().collision_buffer() == expected_open,
           "Real-data M3j setup changed pixels outside gate0");
    static_cast<void>(session.rules()->take_events());

    auto kickback = make_context(0xf8, 29, 391, 0, false);
    kickback.vx = 77;
    kickback.vy = 88;
    expect(session.rules()->dispatch_sensor(kickback) && ep1->gate_timer() == 120 &&
               ep1->player_state(0).gate0_open == 1 && ep1->player_state(0).sink_count_for_gate == 3 &&
               kickback.writeback == 1 && kickback.x == 29 && kickback.y == 391 &&
               kickback.vx == 0 && kickback.vy == -300 && kickback.lockout == 15 && kickback.layer == 0,
           "Real-data left-kickback entry mismatch");
    auto events = session.rules()->take_events();
    expect(events.size() == 3 && events[0].kind == epic::game::RuleEventKind::lamp &&
               events[0].handler == "EP1.F8.left_kickback" && events[0].value == 59 &&
               events[0].auxiliary == 2 && events[1].kind == epic::game::RuleEventKind::lamp &&
               events[1].value == 61 && events[1].auxiliary == 1 &&
               events[2].kind == epic::game::RuleEventKind::audio && events[2].value == 3,
           "Real-data left-kickback event order mismatch");
    expect(session.physics().collision_buffer() == expected_open,
           "Real-data left-kickback changed the open-gate pixel values");

    auto perturbed = expected_open;
    for (const auto offset : epic::game::ep1_gate0_test_offsets) {
        perturbed.at(offset) = 0x5a;
    }
    perturbed.at(0) = 0x6b;
    session.physics().write_ep1_collision_pixels(epic::game::ep1_gate0_test_offsets, 0x5a);
    constexpr std::array<std::uint32_t, 1> sentinel{0U};
    session.physics().write_ep1_collision_pixels(sentinel, 0x6b);
    auto expected_closed = perturbed;
    for (const auto offset : epic::game::ep1_gate0_test_offsets) {
        expected_closed.at(offset) = 0xeb;
    }
    for (unsigned frame = 0; frame < 119; ++frame) {
        ep1->frame_timers(session.physics());
    }
    expect(ep1->gate_timer() == 1 && ep1->player_state(0).gate0_open == 1 &&
               ep1->player_state(0).sink_count_for_gate == 3 &&
               session.physics().collision_buffer() == perturbed && session.rules()->take_events().empty(),
           "Real-data gate closed before frame 120");
    ep1->frame_timers(session.physics());
    expect(ep1->gate_timer() == 0 && ep1->player_state(0).gate0_open == 0 &&
               ep1->player_state(0).sink_count_for_gate == 0 && ep1->right_sink_count() == 3 &&
               ep1->bonus_ramps() == 3 && ep1->left_lane_msg_toggle() == 1 &&
               session.rules()->score(0) == 150000 &&
               session.physics().collision_buffer() == expected_closed,
           "Real-data frame-120 gate close mismatch");
    events = session.rules()->take_events();
    expect(events.size() == 1 && events[0].kind == epic::game::RuleEventKind::lamp &&
               events[0].handler == "EP1.frame_timers.gate0" && events[0].value == 61 &&
               events[0].auxiliary == 1,
           "Real-data gate-close event mismatch");

    session.rules()->new_game(session.physics());
    expect(ep1->gate_timer() == 0 && ep1->player_state(0).gate0_open == 0 &&
               ep1->player_state(0).sink_count_for_gate == 0 && ep1->right_sink_count() == 0 &&
               ep1->bonus_ramps() == 0 && ep1->left_lane_msg_toggle() == 0 &&
               session.rules()->score(0) == 0 && session.physics().collision_buffer() == initial_buffer,
           "Real-data M3j new-game reset mismatch");
    static_cast<void>(session.rules()->take_events());

    auto layer_one = make_context(0xf8, 29, 391, 1, true);
    expect(session.rules()->dispatch_sensor(layer_one) && layer_one.layer == 1 &&
               ep1->gate_timer() == 120 && ep1->player_state(0).gate0_open == 1,
           "Real-data F8 layer-1 tilted kickback mismatch");
    std::cout << "[PASS] real-data M3j kickback, 120-frame close, exact pixels, reset and layer tilt\n";
}

void check_kicker_award(const Arguments& arguments) {
    const epic::core::DataDirectory data(arguments.data);
    epic::platform::PlaySession session(data, 1, true, true);
    session.reset_interactive();
    static_cast<void>(session.rules()->take_events());
    auto* ep1 = dynamic_cast<epic::game::Ep1RulesRuntime*>(session.rules());
    expect(ep1 != nullptr, "Real-data M3k rules runtime is absent");
    const auto make_context = [&](const std::uint8_t value, const int x, const int y) {
        epic::game::SensorContext context;
        context.physics = &session.physics();
        context.ball_index = 0;
        context.value = value;
        context.layer = 0;
        context.x = static_cast<std::int16_t>(x);
        context.y = static_cast<std::int16_t>(y);
        context.lockout = session.physics().sensor_lockout();
        context.cooldown = session.physics().sensor_cooldown();
        context.tilted = false;
        return context;
    };

    auto fb = make_context(0xfb, 98, 30);
    expect(session.rules()->dispatch_sensor(fb) && ep1->player_state(0).kicker_lit == 1 &&
               ep1->player_state(0).req_ai2 == 0x10 && ep1->bonus_left_lanes() == 1 &&
               ep1->mode() == 0 && session.rules()->score(0) == 0 && fb.lockout == 15,
           "Real-data FB mode-0 mismatch");
    auto events = session.rules()->take_events();
    expect(events.size() == 3 && events[0].kind == epic::game::RuleEventKind::audio_sweep &&
               events[0].value == 13 && events[0].auxiliary == 10 && events[0].extra == 16000 &&
               events[1].kind == epic::game::RuleEventKind::lamp && events[1].value == 7 &&
               events[1].auxiliary == 3 && events[2].kind == epic::game::RuleEventKind::message &&
               events[2].value == 910 && events[2].auxiliary == 1,
           "Real-data FB mode-0 event order mismatch");

    auto context = make_context(0xf6, 260, 212);
    expect(session.rules()->dispatch_sensor(context) && ep1->right_sink_timer() == 79,
           "Real-data kicker right-sink entry was refused");
    static_cast<void>(session.rules()->take_events());
    for (unsigned call = 1; call < 5; ++call) {
        expect(session.rules()->dispatch_sensor(context), "Real-data kicker award timer was refused");
    }
    expect(ep1->player_state(0).bumper_value == 40000 && ep1->player_state(0).kicker_lit == 0 &&
               ep1->left_lane_msg_toggle() == 0 && ep1->right_sink_timer() == 74 &&
               session.rules()->score(0) == 0 && session.rules()->score_refreshes() == 0,
           "Real-data kicker award state mismatch");
    events = session.rules()->take_events();
    expect(events.size() == 5 && events[0].kind == epic::game::RuleEventKind::audio_sweep &&
               events[0].value == 10 && events[0].extra == 14000 &&
               events[1].kind == epic::game::RuleEventKind::lamp && events[1].value == 7 &&
               events[1].auxiliary == 1 && events[2].kind == epic::game::RuleEventKind::number_text &&
               events[2].value == 40000 && events[2].auxiliary == 2471 &&
               events[3].kind == epic::game::RuleEventKind::message && events[3].value == 2455 &&
               events[3].auxiliary == 9 && events[4].kind == epic::game::RuleEventKind::audio_sweep &&
               events[4].value == 13 && events[4].extra == 18000,
           "Real-data kicker award event order mismatch");
    const auto* presentation = session.rules()->presentation();
    expect(presentation != nullptr && presentation->message && presentation->message->mode == 9 &&
               presentation->message->position == 320 &&
               presentation->message->effect_support == epic::game::MessageEffectSupport::animated &&
               presentation->message->bytes.size() >= 5 &&
               std::equal(presentation->message->bytes.end() - 5, presentation->message->bytes.end(),
                          std::array<std::uint8_t, 5>{'4', '0', '0', '0', '0'}.begin()),
           "Real-data kicker number/message mismatch");

    for (unsigned frame = 0; frame < 98; ++frame) {
        ep1->after_gravity(session.physics());
    }
    expect(presentation->message && presentation->message->counter == 99,
           "Real-data effect9 did not reach counter 99");
    const auto frame99 = session.render(false, 0);
    ep1->after_gravity(session.physics());
    expect(presentation->message->counter == 100, "Real-data effect9 did not reach counter 100");
    const auto frame100 = session.render(false, 0);
    expect(frame99.pixels != frame100.pixels, "Real-data effect9 frame 100 did not move dots");
    ep1->after_gravity(session.physics());
    const auto frame101 = session.render(false, 0);
    expect(frame100.pixels != frame101.pixels, "Real-data effect9 frame 101 did not move dots");
    for (unsigned frame = 101; frame < 105; ++frame) {
        ep1->after_gravity(session.physics());
    }
    expect(presentation->message->counter == 105, "Real-data effect9 did not reach counter 105");
    events = session.rules()->take_events();
    expect(events.size() == 1 && events[0].kind == epic::game::RuleEventKind::audio &&
               events[0].handler == "EP1.render_frame.effect9" && events[0].value == 14,
           "Real-data effect9 counter-105 sound mismatch");
    ep1->after_gravity(session.physics());
    expect(session.rules()->take_events().empty(), "Real-data effect9 repeated its counter-105 sound");
    for (unsigned frame = 106; frame < 180; ++frame) {
        ep1->after_gravity(session.physics());
    }
    expect(presentation->message && presentation->message->counter == 180,
           "Real-data effect9 did not remain active at counter 180");
    ep1->after_gravity(session.physics());
    expect(!presentation->message && presentation->message_counter == 0,
           "Real-data effect9 did not expire at counter 181");
    static_cast<void>(session.rules()->take_events());
    ep1->after_gravity(session.physics());
    ep1->after_gravity(session.physics());
    expect(session.rules()->take_events().empty() && !presentation->message,
           "Real-data effect9 emitted events after expiry");

    unsigned guard = 0;
    while (ep1->right_sink_timer() != 0) {
        expect(session.rules()->dispatch_sensor(context), "Real-data kicker eject timer was refused");
        expect(++guard < 100U, "Real-data kicker right-sink did not eject");
    }
    session.physics().set_ball(0, epic::game::BallState{100, 100});
    session.rules()->kicker(session.physics(), 0, 0xcf);
    expect(session.rules()->score(0) == 40000, "Real-data next bumper did not use 40000");
    ep1->before_gravity(session.physics());
    expect(session.rules()->score_refreshes() == 1, "Real-data next bumper refresh mismatch");

    epic::platform::PlaySession legacy(data, 1, true, false);
    legacy.reset_interactive();
    static_cast<void>(legacy.rules()->take_events());
    auto* legacy_ep1 = dynamic_cast<epic::game::Ep1RulesRuntime*>(legacy.rules());
    expect(legacy_ep1 != nullptr, "Real-data no-presentation M3k runtime is absent");
    epic::game::Ep1RulesTestAccess::set_kicker_lit(*legacy_ep1, 0, 1);
    epic::game::SensorContext denied;
    denied.physics = &legacy.physics();
    denied.value = 0xf6;
    denied.x = 260;
    denied.y = 212;
    const auto before_context = denied;
    const auto before_player = legacy_ep1->player_state(0);
    const auto before_buffer = legacy.physics().collision_buffer();
    expect(!legacy.rules()->dispatch_sensor(denied) && denied == before_context &&
               legacy_ep1->player_state(0) == before_player &&
               legacy.physics().collision_buffer() == before_buffer && legacy_ep1->right_sink_timer() == 0,
           "Real-data no-presentation kicker refusal mutated state");
    events = legacy.rules()->take_events();
    expect(events.size() == 1 && events[0].kind == epic::game::RuleEventKind::unsupported &&
               events[0].handler == "EP1.right_sink.kicker_presentation",
           "Real-data no-presentation kicker refusal was not explicit");
    std::cout << "[PASS] real-data M3k FB, number_text/effect9, next bumper and no-presentation refusal\n";
}

void check_diverter(const Arguments& arguments) {
    const epic::core::DataDirectory data(arguments.data);
    epic::platform::PlaySession session(data, 1, true, true);
    session.reset_interactive();
    static_cast<void>(session.rules()->take_events());
    auto* ep1 = dynamic_cast<epic::game::Ep1RulesRuntime*>(session.rules());
    expect(ep1 != nullptr, "Real-data S2 rules runtime is absent");
    const auto make_context = [&](const int x, const int y, const bool tilted) {
        epic::game::SensorContext context;
        context.physics = &session.physics();
        context.ball_index = 0;
        context.value = 0xf8;
        context.layer = 1;
        context.x = static_cast<std::int16_t>(x);
        context.y = static_cast<std::int16_t>(y);
        context.tilted = tilted;
        context.vx = 77;
        context.vy = 88;
        return context;
    };
    const auto perturb = [&]() {
        session.physics().write_ep1_collision_pixels(epic::game::ep1_diverter_test_offsets, 0x5a);
        session.physics().write_ep1_collision_pixels(epic::game::ep1_diverter_test_sentinels, 0x6b);
        epic::game::Ep1RulesTestAccess::set_diverter_outside(session.physics(), 0xa5);
    };
    const auto expected_buffer = [&](const std::uint8_t value) {
        auto expected = session.physics().collision_buffer();
        for (const auto offset : epic::game::ep1_diverter_test_offsets) {
            expected.at(offset) = value;
        }
        return expected;
    };

    epic::game::Ep1RulesTestAccess::set_center_hole_timer(*ep1, 56);
    epic::game::Ep1RulesTestAccess::set_millions_count(*ep1, 2);
    epic::game::Ep1RulesTestAccess::set_diverter_state(*ep1, 0);
    perturb();
    auto context = make_context(10, 252, true);
    auto expected = expected_buffer(0x00);
    expect(session.rules()->dispatch_sensor(context) && ep1->center_hole_timer() == 54 &&
               ep1->millions_count() == 2 && ep1->player_state(0).diverter_state == 1 &&
               context.layer == 0 && context.writeback == 1 && context.vx == 0 &&
               context.vy == 0 && context.lockout == 1 &&
               session.physics().collision_buffer() == expected &&
               session.physics().collision_buffer()[epic::game::ep1_diverter_raw_alias_sentinel] == 0x6b &&
               session.physics().ep1_diverter_outside_value() == 0x00,
           "Real-data S2 left-hole timer-55 mismatch");
    auto events = session.rules()->take_events();
    expect(events.size() == 5 && events[0].kind == epic::game::RuleEventKind::audio &&
               events[0].value == 11 && events[1].kind == epic::game::RuleEventKind::lamp &&
               events[1].value == 58 && events[1].auxiliary == 1 &&
               events[2].value == 53 && events[2].auxiliary == 2 &&
               events[3].value == 57 && events[3].auxiliary == 2 &&
               events[4].value == 60 && events[4].auxiliary == 2,
           "Real-data S2 left-hole event order mismatch");

    epic::game::Ep1RulesTestAccess::set_diverter_state(*ep1, 0);
    perturb();
    context = make_context(83, 268, true);
    expected = expected_buffer(0x01);
    expect(session.rules()->dispatch_sensor(context) &&
               ep1->player_state(0).diverter_state == 1 && ep1->center_hole_timer() == 54 &&
               context.layer == 1 && context.writeback == 0 && context.vx == 77 &&
               context.vy == 88 && context.lockout == 20 &&
               session.physics().collision_buffer() == expected &&
               session.physics().ep1_diverter_outside_value() == 0x01,
           "Real-data S2 diverter 0-to-1 mismatch");
    events = session.rules()->take_events();
    expect(events.size() == 4 && events[0].kind == epic::game::RuleEventKind::audio_rate &&
               events[0].value == 22000 && events[1].kind == epic::game::RuleEventKind::audio &&
               events[1].value == 10 && events[1].auxiliary == 22000 &&
               events[2].kind == epic::game::RuleEventKind::lamp && events[2].value == 60 &&
               events[2].auxiliary == 2 && events[3].value == 57 && events[3].auxiliary == 2,
           "Real-data S2 diverter 0-to-1 event order mismatch");
    static_cast<void>(session.rules()->take_sound_plays());
    session.rules()->frame_counters(session.physics());
    const auto plays = session.rules()->take_sound_plays();
    // The left hole's queued sound 11 comes first, then the diverter's one-shot.
    expect(plays.size() == 2 && plays[0].sample == 11 && plays[0].rate_hz == 11000 &&
               plays[1].sample == 10 && plays[1].rate_hz == 22000,
           "Real-data S2 diverter sound mismatch");

    epic::game::Ep1RulesTestAccess::set_diverter_state(*ep1, 1);
    perturb();
    context = make_context(83, 268, true);
    expected = expected_buffer(0xc0);
    expect(session.rules()->dispatch_sensor(context) &&
               ep1->player_state(0).diverter_state == 0 &&
               session.physics().collision_buffer() == expected &&
               session.physics().ep1_diverter_outside_value() == 0xc0,
           "Real-data S2 diverter 1-to-0 mismatch");
    events = session.rules()->take_events();
    expect(events.size() == 4 && events[2].auxiliary == 1 && events[3].auxiliary == 1,
           "Real-data S2 diverter 1-to-0 lamp mismatch");

    epic::game::Ep1RulesTestAccess::set_diverter_state(*ep1, 0);
    epic::game::Ep1RulesTestAccess::set_diverter_outside_available(*ep1, false);
    perturb();
    context = make_context(83, 268, false);
    const auto before_context = context;
    const auto before_player = ep1->player_state(0);
    const auto before_buffer = session.physics().collision_buffer();
    const auto before_presentation = *ep1->presentation();
    expect(!session.rules()->dispatch_sensor(context) && context == before_context &&
               ep1->player_state(0) == before_player &&
               session.physics().collision_buffer() == before_buffer &&
               session.physics().ep1_diverter_outside_value() == 0xa5 &&
               *ep1->presentation() == before_presentation,
           "Real-data S2 refusal mutated state or presentation");
    events = session.rules()->take_events();
    expect(events.size() == 1 && events[0].kind == epic::game::RuleEventKind::unsupported &&
               events[0].handler == "EP1.F8.diverter.pixels",
           "Real-data S2 refusal diagnostic mismatch");
    std::cout << "[PASS] real-data S2 left-hole/diverter pixels, outside byte, events and fail-closed refusal\n";
}

void check_right_hole(const Arguments& arguments) {
    const epic::core::DataDirectory data(arguments.data);
    epic::platform::PlaySession session(data, 1, true, true);
    session.reset_interactive();
    static_cast<void>(session.rules()->take_events());
    auto* ep1 = dynamic_cast<epic::game::Ep1RulesRuntime*>(session.rules());
    expect(ep1 != nullptr, "Real-data S3a rules runtime is absent");
    const auto make_context = [&](const int x, const int y, const bool tilted) {
        epic::game::SensorContext context;
        context.physics = &session.physics();
        context.ball_index = 0;
        context.value = 0xf8;
        context.layer = 1;
        context.x = static_cast<std::int16_t>(x);
        context.y = static_cast<std::int16_t>(y);
        context.tilted = tilted;
        context.vx = 77;
        context.vy = 88;
        return context;
    };

    epic::game::Ep1RulesTestAccess::set_phys_complete(*ep1, 0, 1);
    epic::game::Ep1RulesTestAccess::set_phys_armed(*ep1, 0, 1);
    epic::game::Ep1RulesTestAccess::set_test_step(*ep1, 0, 12);
    epic::game::Ep1RulesTestAccess::set_diverter_outside_available(*ep1, false);
    epic::game::Ep1RulesTestAccess::set_diverter_outside(session.physics(), 0xa5);
    const auto initial_buffer = session.physics().collision_buffer();
    auto context = make_context(145, 229, true);
    expect(session.rules()->dispatch_sensor(context) && ep1->right_hole_timer() == 49 &&
               ep1->right_hole_count() == 1 && ep1->bonus_phys_holes() == 1 &&
               (ep1->player_state(0).req_database & 1U) != 0 && context.layer == 1 &&
               context.x == 145 && context.y == 229 && context.writeback == 1 &&
               context.vx == 0 && context.vy == 0 && context.lockout == 1 &&
               session.physics().collision_buffer() == initial_buffer &&
               session.physics().ep1_diverter_outside_value() == 0xa5,
           "Real-data S3a right-hole entry mismatch");
    auto events = session.rules()->take_events();
    expect(events.size() == 2 && events[0].kind == epic::game::RuleEventKind::audio &&
               events[0].value == 11 && events[1].kind == epic::game::RuleEventKind::lamp &&
               events[1].value == 55 && events[1].auxiliary == 2,
           "Real-data S3a entry event order mismatch");
    for (const std::uint8_t expected : {std::uint8_t{48}, std::uint8_t{47}, std::uint8_t{46}}) {
        expect(session.rules()->dispatch_sensor(context) && ep1->right_hole_timer() == expected &&
                   ep1->right_hole_count() == 1 && session.rules()->take_events().empty(),
               "Real-data S3a hold countdown mismatch");
    }
    const auto writes_before = ep1->presentation()->lamp_writes.size();
    expect(session.rules()->dispatch_sensor(context) && ep1->right_hole_timer() == 44 &&
               ep1->player_state(0).phys_level == 1 && ep1->player_state(0).phys_complete == 1 &&
               ep1->player_state(0).test_step == 0 && session.rules()->score(0) == 0,
           "Real-data S3a level-zero action mismatch");
    events = session.rules()->take_events();
    expect(events.size() == 8 && events[0].kind == epic::game::RuleEventKind::lamp &&
               events[0].value == 10 && events[0].auxiliary == 3 &&
               events[6].kind == epic::game::RuleEventKind::message &&
               events[6].value == 1484 && events[6].auxiliary == 9 &&
               events[7].kind == epic::game::RuleEventKind::audio && events[7].value == 10,
           "Real-data S3a level-zero event order mismatch");
    const auto& writes = ep1->presentation()->lamp_writes;
    expect(writes.size() == writes_before + 6U && writes[writes_before].slot == 10 &&
               writes[writes_before].state == 3,
           "Real-data S3a level-zero lamp write mismatch");
    for (std::size_t index = 0; index < 5; ++index) {
        expect(writes[writes_before + index + 1U].slot == 13U + index &&
                   writes[writes_before + index + 1U].state == 1,
               "Real-data S3a test-lamp order mismatch");
    }
    expect(ep1->presentation()->message.has_value() &&
               ep1->presentation()->message->ds_offset == 1484 &&
               ep1->presentation()->message->mode == 9 &&
               ep1->presentation()->message->position == 640,
           "Real-data S3a level-zero presentation mismatch");

    epic::game::Ep1RulesTestAccess::set_right_hole_timer(*ep1, 1);
    context.writeback = 0;
    context.vx = 77;
    context.vy = 88;
    context.lockout = 0;
    expect(session.rules()->dispatch_sensor(context) && ep1->right_hole_timer() == 0 &&
               context.x == 239 && context.y == 236 && context.vx == -190 &&
               context.vy == 90 && context.lockout == 15 && context.layer == 1,
           "Real-data S3a eject mismatch");
    events = session.rules()->take_events();
    expect(events.size() == 2 && events[0].kind == epic::game::RuleEventKind::audio &&
               events[0].value == 11 && events[1].value == 55 && events[1].auxiliary == 1,
           "Real-data S3a eject event mismatch");

    session.rules()->new_game(session.physics());
    static_cast<void>(session.rules()->take_events());
    epic::game::Ep1RulesTestAccess::set_phys_level(*ep1, 0, 2);
    epic::game::Ep1RulesTestAccess::set_test_step(*ep1, 0, 12);
    epic::game::Ep1RulesTestAccess::set_right_hole_timer(*ep1, 46);
    const auto pointer = epic::game::Ep1RulesTestAccess::read_ds(*ep1, 0x06d9, 2);
    expect(pointer.size() == 2, "Real-data S3a body-table read failed");
    const std::uint32_t expected_ds = static_cast<std::uint32_t>(pointer[0]) |
                                      (static_cast<std::uint32_t>(pointer[1]) << 8U);
    expect(expected_ds == 1765U, "Real-data S3a supported body-table baseline changed");
    context = make_context(246, 229, true);
    expect(session.rules()->dispatch_sensor(context) && ep1->right_hole_timer() == 44 &&
               ep1->player_state(0).phys_armed == 1 && ep1->player_state(0).test_step == 12 &&
               session.rules()->score(0) == 5000000 && session.rules()->score_refreshes() == 1 &&
               context.layer == 1 && context.writeback == 1 && context.lockout == 1,
           "Real-data S3a ordinary level-2 award mismatch");
    events = session.rules()->take_events();
    expect(events.size() == 4 && events[0].kind == epic::game::RuleEventKind::audio_sweep &&
               events[0].value == 7 && events[0].extra == 9000 &&
               events[1].kind == epic::game::RuleEventKind::lamp && events[1].value == 42 &&
               events[1].auxiliary == 2 && events[2].kind == epic::game::RuleEventKind::message &&
               events[2].value == expected_ds && events[2].auxiliary == 257 &&
               events[3].kind == epic::game::RuleEventKind::score_refresh,
           "Real-data S3a ordinary event order mismatch");
    expect(ep1->presentation()->message.has_value() &&
               ep1->presentation()->message->ds_offset == expected_ds &&
               ep1->presentation()->message->mode_word == 257 &&
               ep1->presentation()->message->position == 3200,
           "Real-data S3a body presentation mismatch");

    epic::game::Ep1RulesTestAccess::set_phys_level(*ep1, 0, 8);
    epic::game::Ep1RulesTestAccess::set_phys_armed(*ep1, 0, 0);
    epic::game::Ep1RulesTestAccess::set_phys_complete(*ep1, 0, 0);
    epic::game::Ep1RulesTestAccess::set_right_hole_timer(*ep1, 46);
    epic::game::Ep1RulesTestAccess::set_right_hole_count(*ep1, 7);
    epic::game::Ep1RulesTestAccess::set_bonus_phys_holes(*ep1, 8);
    epic::game::Ep1RulesTestAccess::set_mode_state(*ep1, 6, 30, 40);
    epic::game::Ep1RulesTestAccess::set_presentation_tilt(*ep1, true);
    context = make_context(145, 229, false);
    const auto before_context = context;
    const auto before_player = ep1->player_state(0);
    const auto before_buffer = session.physics().collision_buffer();
    const auto before_balls = session.physics().balls();
    const auto before_presentation = *ep1->presentation();
    const auto before_score = session.rules()->score(0);
    expect(!session.rules()->dispatch_sensor(context) && context == before_context &&
               ep1->player_state(0) == before_player &&
               session.physics().collision_buffer() == before_buffer &&
               session.physics().balls() == before_balls &&
               *ep1->presentation() == before_presentation &&
               session.rules()->score(0) == before_score && ep1->right_hole_timer() == 46 &&
               ep1->right_hole_count() == 7 && ep1->bonus_phys_holes() == 8 &&
               ep1->game_state().mode == 6 && ep1->game_state().mode_seconds == 30 &&
               ep1->game_state().mode_frame == 40,
           "Real-data S3a invalid-level refusal mutated state");
    events = session.rules()->take_events();
    expect(events.size() == 1 && events[0].kind == epic::game::RuleEventKind::unsupported &&
               events[0].handler == "EP1.F8.right_hole.state" && events[0].value == 8 &&
               events[0].auxiliary == 8U,
           "Real-data S3a invalid-level refusal diagnostic mismatch");

    epic::platform::PlaySession scanned(data, 1, true, true);
    scanned.reset_interactive();
    static_cast<void>(scanned.rules()->take_events());
    static_cast<void>(frame_events(scanned.physics()));
    auto* scanned_ep1 = dynamic_cast<epic::game::Ep1RulesRuntime*>(scanned.rules());
    expect(scanned_ep1 != nullptr, "Real-data S3a scan runtime is absent");
    epic::game::Ep1RulesTestAccess::set_phys_level(*scanned_ep1, 0, 2);
    epic::game::Ep1RulesTestAccess::set_right_hole_timer(*scanned_ep1, 46);
    for (std::size_t index = 0; index < scanned.physics().balls().size(); ++index) {
        scanned.physics().set_ball(index, epic::game::BallState{});
    }
    scanned.physics().set_ball(0, epic::game::BallState{246, 229, 0, 0, 0, 0, 1});
    scanned.physics().set_tilted(true);
    scanned.physics().set_sensor_lockout(0);
    scanned.physics().set_sensor_cooldown(0);
    const auto dispatched_before = scanned.physics().sensor_dispatched_total();
    const auto handled_before = scanned.physics().sensor_handled_total();
    const auto scan_events = frame_events(scanned.physics());
    expect(scanned_ep1->right_hole_timer() == 44 && scanned.rules()->score(0) == 5000000 &&
               scanned.rules()->score_refreshes() == 1 &&
               scanned_ep1->player_state(0).phys_armed == 1 &&
               scanned.physics().sensor_dispatched_total() == dispatched_before + 1U &&
               scanned.physics().sensor_handled_total() == handled_before + 1U,
           "Real-data S3a right-hole scan mismatch");
    std::size_t active = 0;
    for (const auto& ball : scanned.physics().balls()) {
        active += ball.active != 0 ? 1U : 0U;
    }
    const auto refreshes = std::count_if(scan_events.begin(), scan_events.end(), [](const auto& event) {
        return event.kind == epic::game::RuleEventKind::score_refresh;
    });
    expect(active == 1 && refreshes == 1,
           "Real-data S3a scan awarded twice or created a multiball slot");
    std::cout << "[PASS] real-data S3a right-hole entry/action/award/refusal and layer-1 scan\n";
}

void check_armed_drop(const Arguments& arguments) {
    const epic::core::DataDirectory data(arguments.data);
    epic::platform::PlaySession session(data, 1, true, true);
    session.reset_interactive();
    static_cast<void>(session.rules()->take_events());
    auto* ep1 = dynamic_cast<epic::game::Ep1RulesRuntime*>(session.rules());
    expect(ep1 != nullptr, "Real-data S3b rules runtime is absent");
    const auto make_context = [&]() {
        epic::game::SensorContext context;
        context.physics = &session.physics();
        context.ball_index = 0;
        context.value = 0xf4;
        context.layer = 0;
        context.x = 49;
        context.y = 245;
        return context;
    };

    epic::game::Ep1RulesTestAccess::set_drop_targets(*ep1, 0, {1, 1, 0});
    epic::game::Ep1RulesTestAccess::set_phys_level(*ep1, 0, 1);
    epic::game::Ep1RulesTestAccess::set_phys_armed(*ep1, 0, 1);
    epic::game::Ep1RulesTestAccess::set_test_step(*ep1, 0, 12);
    ep1->show_message(910, 1, 3840);
    expect(ep1->presentation()->message.has_value(), "Real-data S3b previous message is absent");
    const auto previous = *ep1->presentation()->message;
    const auto previous_controls = epic::game::Ep1RulesTestAccess::read_ds(*ep1, 0x0b3a, 5);
    auto context = make_context();
    expect(session.rules()->dispatch_sensor(context) &&
               (ep1->player_state(0).drop_targets == std::array<std::uint8_t, 3>{0, 0, 0}) &&
               ep1->player_state(0).target_bank_count == 1 &&
               ep1->player_state(0).phys_level == 2 && ep1->player_state(0).phys_armed == 0 &&
               ep1->player_state(0).test_step == 0 &&
               (ep1->player_state(0).req_ai & 8U) != 0 &&
               (ep1->player_state(0).req_activate & 1U) != 0 &&
               session.rules()->score(0) == 1000000 && session.rules()->score_refreshes() == 1 &&
               context.lockout == 15,
           "Real-data S3b armed level 1-to-2 progression mismatch");
    expect(ep1->presentation()->message.has_value() && *ep1->presentation()->message == previous &&
               epic::game::Ep1RulesTestAccess::read_ds(*ep1, 0x0b3a, 5) == previous_controls,
           "Real-data S3b effect 8 changed the previous message or DS controls");
    const auto& writes = ep1->presentation()->lamp_writes;
    expect(writes.size() == 14 && writes[8].slot == 13 && writes[12].slot == 17 &&
               writes[13].slot == 42 && writes[13].state == 3,
           "Real-data S3b physical lamp order mismatch");
    for (std::size_t index = 0; index < 5; ++index) {
        expect(writes[8U + index].slot == 13U + index && writes[8U + index].state == 1,
               "Real-data S3b test-lamp order mismatch");
    }
    auto events = session.rules()->take_events();
    expect(events.size() == 19 && events[15].kind == epic::game::RuleEventKind::message &&
               events[15].value == 881 && events[15].auxiliary == 8 &&
               events[16].kind == epic::game::RuleEventKind::unsupported &&
               events[16].handler == "EP1.message.effect" && events[16].value == 8 &&
               events[17].kind == epic::game::RuleEventKind::score_refresh &&
               events[18].kind == epic::game::RuleEventKind::audio && events[18].value == 1,
           "Real-data S3b armed event order mismatch");

    session.rules()->new_game(session.physics());
    static_cast<void>(session.rules()->take_events());
    epic::game::Ep1RulesTestAccess::set_drop_targets(*ep1, 0, {1, 1, 0});
    epic::game::Ep1RulesTestAccess::set_phys_level(*ep1, 0, 6);
    epic::game::Ep1RulesTestAccess::set_phys_armed(*ep1, 0, 1);
    epic::game::Ep1RulesTestAccess::set_test_step(*ep1, 0, 12);
    context = make_context();
    expect(session.rules()->dispatch_sensor(context) && ep1->player_state(0).phys_level == 7 &&
               ep1->player_state(0).phys_armed == 0 && ep1->player_state(0).test_step == 0 &&
               session.rules()->score(0) == 1000000,
           "Real-data S3b level 6-to-7 boundary mismatch");
    events = session.rules()->take_events();
    const auto has_881 = std::any_of(events.begin(), events.end(), [](const auto& event) {
        return event.kind == epic::game::RuleEventKind::message && event.value == 881;
    });
    const auto has_47 = std::any_of(events.begin(), events.end(), [](const auto& event) {
        return event.kind == epic::game::RuleEventKind::lamp && event.value == 47;
    });
    expect(!has_881 && !has_47,
           "Real-data S3b new level 7 emitted a forbidden lamp or hint");
    for (std::uint32_t slot = 13; slot <= 17; ++slot) {
        expect(std::any_of(events.begin(), events.end(), [slot](const auto& event) {
            return event.kind == epic::game::RuleEventKind::lamp && event.value == slot &&
                   event.auxiliary == 1;
        }), "Real-data S3b new level 7 omitted a test-lamp reset");
    }

    session.rules()->new_game(session.physics());
    static_cast<void>(session.rules()->take_events());
    epic::game::Ep1RulesTestAccess::set_drop_targets(*ep1, 0, {1, 1, 0});
    epic::game::Ep1RulesTestAccess::set_phys_level(*ep1, 0, 8);
    epic::game::Ep1RulesTestAccess::set_phys_armed(*ep1, 0, 1);
    epic::game::Ep1RulesTestAccess::set_test_step(*ep1, 0, 12);
    epic::game::Ep1RulesTestAccess::set_presentation_tilt(*ep1, true);
    context = make_context();
    context.tilted = false;
    const auto before_context = context;
    const auto before_player = ep1->player_state(0);
    const auto before_buffer = session.physics().collision_buffer();
    const auto before_balls = session.physics().balls();
    const auto before_presentation = *ep1->presentation();
    expect(!session.rules()->dispatch_sensor(context) && context == before_context &&
               ep1->player_state(0) == before_player &&
               session.physics().collision_buffer() == before_buffer &&
               session.physics().balls() == before_balls &&
               *ep1->presentation() == before_presentation && session.rules()->score(0) == 0 &&
               session.rules()->score_refreshes() == 0,
           "Real-data S3b unsafe armed refusal mutated state");
    events = session.rules()->take_events();
    expect(events.size() == 1 && events[0].kind == epic::game::RuleEventKind::unsupported &&
               events[0].handler == "EP1.drop_targets.phys_state",
           "Real-data S3b unsafe armed diagnostic mismatch");
    std::cout << "[PASS] real-data S3b armed progression, level-7 boundary and atomic refusal\n";
}

void check_dmd_data_layout(const Arguments& arguments) {
    const epic::core::DataDirectory data(arguments.data);
    epic::platform::PlaySession session(data, 1, true, true);
    auto* ep1 = dynamic_cast<epic::game::Ep1RulesRuntime*>(session.rules());
    expect(ep1 != nullptr, "Real-data EP1 rules runtime is absent");
    const auto& layout = epic::game::Ep1RulesTestAccess::dmd_data_layout(*ep1);
    expect(layout.has_value(), "Real-data DMD data layout was not decoded");
    const auto& executable = session.assets().executable;
    const auto ds_u8 = [&](const std::uint16_t address) {
        return std::to_integer<std::uint8_t>(executable.bytes(executable.data_segment(), address, 1)[0]);
    };
    const auto ds_u16 = [&](const std::uint16_t address) {
        const auto bytes = executable.bytes(executable.data_segment(), address, 2);
        return static_cast<std::uint16_t>(std::to_integer<std::uint8_t>(bytes[0]) |
                                         (static_cast<std::uint16_t>(std::to_integer<std::uint8_t>(bytes[1])) << 8U));
    };

    // Independent literal addresses, not addresses supplied by the decoder.
    expect(layout->list == 0x10c2 && layout->scratch == 0x10c0 && layout->effect == 0x0b3a &&
               layout->step == 0x0b3b && layout->counter == 0x0b3d && layout->fade == 0x0b3f &&
               layout->velocity == 0x0b40 && layout->wave == 0x0bf6 && layout->delay == 0x4586 &&
               layout->sound_rate == 0x0adc && layout->append_object_segment == 0x2623 &&
               layout->append_object_line_pointer == 0x050c && layout->append_font8 == 0xbc26 &&
               layout->append_font5 == 0xbe5e && layout->velocity_words == 50 &&
               layout->wave_words == 35 && layout->delay_words == 0x546 &&
               layout->delay_group_stride == 14 && layout->append_font8_stride == 8 &&
               layout->append_font5_stride == 5,
           "Real-data DMD literal layout addresses mismatch");
    expect(layout->initial_effect == 0 && layout->initial_step == 0 && layout->initial_counter == 0 &&
               layout->initial_fade == 0x3f && layout->initial_scratch == 0x7d64 &&
               layout->initial_sound_rate == 11000 && layout->initial_append_object_line_pointer == 0 &&
               layout->initial_effect == ds_u8(0x0b3a) && layout->initial_step == ds_u16(0x0b3b) &&
               layout->initial_counter == ds_u16(0x0b3d) && layout->initial_fade == ds_u8(0x0b3f) &&
               layout->initial_scratch == ds_u16(0x10c0) &&
               layout->initial_sound_rate == ds_u16(0x0adc),
           "Real-data DMD independent initial values mismatch");
    for (std::size_t index = 0; index < layout->velocity_values.size(); ++index) {
        const auto expected = ds_u16(static_cast<std::uint16_t>(0x0b40U + index * 2U));
        expect(std::bit_cast<std::uint16_t>(layout->velocity_values[index]) == expected,
               "Real-data DMD velocity table mismatch at independent address");
    }
    expect(layout->velocity_values[0] == 6 && layout->velocity_values[1] == 642 &&
               layout->velocity_values[2] == -2556 && layout->velocity_values[49] == 2560,
           "Real-data DMD independent velocity checkpoints mismatch");
    for (std::size_t index = 0; index < layout->wave_values.size(); ++index) {
        const auto expected = ds_u16(static_cast<std::uint16_t>(0x0bf6U + index * 2U));
        expect(std::bit_cast<std::uint16_t>(layout->wave_values[index]) == expected,
               "Real-data DMD wave table mismatch at independent address");
    }
    expect(layout->wave_values[3] == 320 && layout->wave_values[20] == -320 &&
               layout->wave_values[34] == 0,
           "Real-data DMD independent wave checkpoints mismatch");

    const auto object_pointer = executable.read_u16(executable.image_off(0x2623, 0x050c));
    expect(object_pointer == 0 && layout->initial_append_object_line_pointer == object_pointer,
           "Real-data DMD independent object pointer mismatch");
    expect(layout->append_font8 == 0xbc26 && layout->append_font5 == 0xbe5e &&
               0xbe5e == 0xbc26 + 71U * 8U && 0xbfc1 == 0xbe5e + 71U * 5U,
           "Real-data DMD font adjacency mismatch");
    const auto font8 = executable.bytes(0x2623, 0xbc26, 71U * 8U);
    const auto font5 = executable.bytes(0x2623, 0xbe5e, 71U * 5U);
    expect(font8.size() == 71U * 8U && font5.size() == 71U * 5U,
           "Real-data DMD independent font ranges mismatch");
    std::cout << "[PASS] real-data DMD data layout, independent addresses, live tables and initial values\n";
}

void check_test_hole(const Arguments& arguments) {
    const epic::core::DataDirectory data(arguments.data);
    epic::platform::PlaySession session(data, 1, true, true);
    session.reset_interactive();
    static_cast<void>(session.rules()->take_events());
    auto* ep1 = dynamic_cast<epic::game::Ep1RulesRuntime*>(session.rules());
    expect(ep1 != nullptr, "Real-data F5 rules runtime is absent");
    const auto make_context = [&]() {
        epic::game::SensorContext context;
        context.physics = &session.physics();
        context.ball_index = 0;
        context.value = 0xf5;
        context.layer = 0;
        context.x = 10;
        context.y = 16;
        return context;
    };

    auto context = make_context();
    expect(session.rules()->dispatch_sensor(context) && ep1->test_hole_timer() == 69 &&
               ep1->test_hole_count() == 1 && ep1->bonus_tests() == 1 &&
               (ep1->player_state(0).req_database & 8U) != 0 &&
               (ep1->player_state(0).req_ai2 & 8U) != 0 && context.writeback == 1 &&
               context.vx == 0 && context.vy == 0 && context.lockout == 1 &&
               session.rules()->score(0) == 0,
           "Real-data F5 entry mismatch");
    auto events = session.rules()->take_events();
    expect(events.size() == 2 && events[0].kind == epic::game::RuleEventKind::audio &&
               events[0].value == 11 && events[1].kind == epic::game::RuleEventKind::lamp &&
               events[1].value == 52 && events[1].auxiliary == 2,
           "Real-data F5 entry event order mismatch");
    expect(session.rules()->dispatch_sensor(context) && ep1->test_hole_timer() == 68 &&
               ep1->test_hole_count() == 1 && ep1->bonus_tests() == 1 &&
               session.rules()->take_events().empty(),
           "Real-data F5 hold mismatch");

    epic::game::Ep1RulesTestAccess::set_test_hole_timer(*ep1, 36);
    expect(session.rules()->dispatch_sensor(context) && ep1->test_hole_timer() == 35,
           "Real-data F5 timer-35 mismatch");
    events = session.rules()->take_events();
    expect(events.size() == 3 && events[0].kind == epic::game::RuleEventKind::lamp &&
               events[0].value == 52 && events[0].auxiliary == 1 &&
               events[1].kind == epic::game::RuleEventKind::lamp && events[1].value == 53 &&
               events[1].auxiliary == 2 && events[2].kind == epic::game::RuleEventKind::audio &&
               events[2].value == 11,
           "Real-data F5 timer-35 event order mismatch");

    epic::game::Ep1RulesTestAccess::set_test_hole_timer(*ep1, 66);
    epic::game::Ep1RulesTestAccess::set_test_hole_count(*ep1, 7);
    epic::game::Ep1RulesTestAccess::set_bonus_tests(*ep1, 8);
    epic::game::Ep1RulesTestAccess::set_mode_state(*ep1, 2, 30, 40);
    epic::game::Ep1RulesTestAccess::set_presentation_tilt(*ep1, true);
    context = make_context();
    context.tilted = false;
    const auto before_context = context;
    const auto before_player = ep1->player_state(0);
    const auto before_buffer = session.physics().collision_buffer();
    const auto before_balls = session.physics().balls();
    const auto before_presentation = *ep1->presentation();
    expect(!session.rules()->dispatch_sensor(context) && context == before_context &&
               ep1->player_state(0) == before_player &&
               session.physics().collision_buffer() == before_buffer &&
               session.physics().balls() == before_balls &&
               *ep1->presentation() == before_presentation && ep1->test_hole_timer() == 66 &&
               ep1->test_hole_count() == 7 && ep1->bonus_tests() == 8 &&
               session.rules()->score(0) == 0 && ep1->game_state().mode == 2 &&
               ep1->game_state().mode_seconds == 30 && ep1->game_state().mode_frame == 40,
           "Real-data F5 strict refusal mutated state or presentation");
    events = session.rules()->take_events();
    expect(events.size() == 1 && events[0].kind == epic::game::RuleEventKind::unsupported &&
               events[0].handler == "EP1.test_hole.dmd_strict",
           "Real-data F5 strict refusal diagnostic mismatch");

    epic::game::Ep1RulesTestAccess::set_test_hole_timer(*ep1, 65);
    context = make_context();
    expect(session.rules()->dispatch_sensor(context) && ep1->test_hole_timer() == 64 &&
               ep1->game_state().mode == 2 && ep1->game_state().mode_seconds == 30 &&
               ep1->game_state().mode_frame == 40 && session.rules()->take_events().empty(),
           "Real-data F5 post-action boundary mismatch");
    epic::game::Ep1RulesTestAccess::set_test_hole_timer(*ep1, 1);
    context = make_context();
    expect(session.rules()->dispatch_sensor(context) && ep1->test_hole_timer() == 0 &&
               context.writeback == 1 && context.x == 178 && context.y == 150 &&
               context.vx == -65 && context.vy == 170 && context.lockout == 15,
           "Real-data F5 eject mismatch");
    events = session.rules()->take_events();
    expect(events.size() == 2 && events[0].kind == epic::game::RuleEventKind::audio &&
               events[0].value == 11 && events[1].kind == epic::game::RuleEventKind::lamp &&
               events[1].value == 53 && events[1].auxiliary == 1,
           "Real-data F5 eject event mismatch");

    epic::platform::PlaySession scanned(data, 1, true, true);
    scanned.reset_interactive();
    static_cast<void>(scanned.rules()->take_events());
    static_cast<void>(frame_events(scanned.physics()));
    auto* scanned_ep1 = dynamic_cast<epic::game::Ep1RulesRuntime*>(scanned.rules());
    expect(scanned_ep1 != nullptr, "Real-data F5 scan runtime is absent");
    for (std::size_t index = 0; index < scanned.physics().balls().size(); ++index) {
        scanned.physics().set_ball(index, epic::game::BallState{});
    }
    scanned.physics().set_ball(0, epic::game::BallState{10, 16});
    scanned.physics().set_sensor_lockout(0);
    scanned.physics().set_sensor_cooldown(0);
    const auto dispatched_before = scanned.physics().sensor_dispatched_total();
    const auto handled_before = scanned.physics().sensor_handled_total();
    static_cast<void>(frame_events(scanned.physics()));
    expect(scanned_ep1->test_hole_timer() == 69 && scanned_ep1->test_hole_count() == 1 &&
               scanned_ep1->bonus_tests() == 1 &&
               scanned.physics().sensor_dispatched_total() == dispatched_before + 1U &&
               scanned.physics().sensor_handled_total() == handled_before + 1U,
           "Real-data F5 bbox scan mismatch");
    std::cout << "[PASS] real-data F5 entry/timer-35/strict refusal/post-action/eject and bbox scan\n";
}

void check_strict_test_hole(const Arguments& arguments) {
    using Access = epic::game::Ep1RulesTestAccess;
    const epic::core::DataDirectory data(arguments.data);
    // Independent literals: visits at levels 0..7 from step 0, straight from the
    // documented awards, including the raw 0x0EE27840 cells.
    constexpr std::array<std::array<std::uint32_t, 5>, 8> awards{{
        {0, 0, 0, 0, 0},
        {50000, 100000, 250000, 700000, 1500000},
        {1000000, 2000000, 3000000, 4000000, 5000000},
        {2000000, 4000000, 8000000, 12000000, 16000000},
        {5000000, 10000000, 15000000, 20000000, 25000000},
        {10000000, 15000000, 20000000, 25000000, 25000000},
        {15000000, 20000000, 25000000, 25000000, 249722944},
        {15000000, 20000000, 25000000, 25000000, 249722944},
    }};
    for (std::uint16_t level = 0; level < awards.size(); ++level) {
        epic::platform::PlaySession session(data, 1, true, true, false, false, true);
        session.reset_interactive();
        auto* ep1 = dynamic_cast<epic::game::Ep1RulesRuntime*>(session.rules());
        expect(ep1 != nullptr && ep1->strict_dmd(), "Real-data strict DMD runtime is absent");
        Access::set_phys_level(*ep1, 0, level);
        std::uint32_t score = 0;
        for (const auto award : awards[level]) {
            Access::set_test_hole_timer(*ep1, 66);
            epic::game::SensorContext context;
            context.physics = &session.physics();
            context.value = 0xf5;
            context.x = 10;
            context.y = 16;
            expect(ep1->dispatch_sensor(context) && ep1->test_hole_timer() == 64,
                   "Real-data strict F5 action mismatch");
            score += award;
            expect(ep1->score(0) == score, "Real-data strict F5 award mismatch");
            const bool first = !ep1->presentation()->strict_dmd->visible;
            const auto frame = session.render(false, 0);
            ep1->after_gravity(session.physics());
            const auto plotted = session.render(false, 0);
            expect(ep1->presentation()->strict_dmd->visible &&
                       ep1->presentation()->strict_dmd->dots.size() > 200U &&
                       ep1->presentation()->texts.size() == 1U &&
                       (!first || plotted.pixels != frame.pixels),
                   "Real-data strict F5 text was not plotted");
        }
    }

    // Both armed hints now reach the kernel with the real texts.
    epic::platform::PlaySession armed(data, 1, true, true, false, false, true);
    armed.reset_interactive();
    auto* armed_rules = dynamic_cast<epic::game::Ep1RulesRuntime*>(armed.rules());
    for (const auto& [ds, di] : {std::pair{881U, 3840}, std::pair{1458U, 3200}}) {
        armed_rules->show_message(ds, 8, di);
        unsigned frames = 0;
        do {
            armed_rules->after_gravity(armed.physics());
            expect(++frames <= 180U, "Real-data effect-8 hint never expired");
        } while (armed_rules->presentation()->message);
        expect(frames == 180U, "Real-data effect-8 hint was refused or expired early");
    }

    // A ball dropped on the real F5 pixels holds, is awarded and ejected by run_frame.
    epic::platform::PlaySession scanned(data, 1, true, true, false, false, true);
    scanned.reset_interactive();
    auto* ep1 = dynamic_cast<epic::game::Ep1RulesRuntime*>(scanned.rules());
    static_cast<void>(frame_events(scanned.physics()));
    for (std::size_t index = 0; index < scanned.physics().balls().size(); ++index) {
        scanned.physics().set_ball(index, epic::game::BallState{});
    }
    Access::set_phys_level(*ep1, 0, 1);
    scanned.physics().set_ball(0, epic::game::BallState{10, 16});
    scanned.physics().set_sensor_lockout(0);
    scanned.physics().set_sensor_cooldown(0);
    unsigned frames = 0;
    do {
        static_cast<void>(frame_events(scanned.physics()));
        expect(++frames < 400U, "Real-data strict F5 visit never ejected");
    } while (ep1->test_hole_timer() != 0);
    expect(ep1->score(0) == 50000 && ep1->test_hole_count() == 1 && ep1->player_state(0).test_step == 4 &&
               ep1->presentation()->message.has_value(),
           "Real-data strict F5 natural visit mismatch");
    std::cout << "[PASS] real-data S4c strict F5: 40 actions and a natural visit\n";
}

// The port hard-codes the sound block's numbers: compare them with the user's EXE.
void check_sound_words(const Arguments& arguments) {
    const epic::core::DataDirectory data(arguments.data);
    const epic::platform::PlaySession session(data, 1, true, true);
    const auto& executable = session.assets().executable;
    const auto word = [&](const std::uint16_t segment, const std::uint16_t offset) {
        const auto bytes = executable.bytes(segment, offset, 2);
        return static_cast<std::uint16_t>(std::to_integer<unsigned>(bytes[0]) |
                                         (std::to_integer<unsigned>(bytes[1]) << 8U));
    };
    // Operand address, operand, then the immediate that follows it.
    struct Word {
        std::uint16_t offset, address, value;
    };
    constexpr std::array words{
        Word{0x08c4, 0x0adc, 11000}, Word{0x08d3, 0x0014, 5},
        // Upward sweep: step, limit, reset. Downward sweep: the same.
        Word{0x0939, 0x0adc, 2000}, Word{0x093f, 0x0adc, 24000}, Word{0x0947, 0x0adc, 11000},
        Word{0x098b, 0x0adc, 1000}, Word{0x0991, 0x0adc, 3000}, Word{0x0999, 0x0adc, 11000},
        // Producers: rate, step sound, end sound.
        Word{0x2130, 0x0ae7, 9}, Word{0x2136, 0x0ae9, 0},
        Word{0x225f, 0x0adc, 10000}, Word{0x2265, 0x0ae7, 13}, Word{0x226b, 0x0ae9, 0},
        Word{0x2946, 0x0adc, 9000}, Word{0x294c, 0x0ae7, 7}, Word{0x2952, 0x0ae9, 0},
        Word{0x24c5, 0x0adc, 4000}, Word{0x24b9, 0x0ae1, 13}, Word{0x24bf, 0x0ae3, 10},
        Word{0x25a3, 0x0adc, 14000}, Word{0x2597, 0x0ae1, 10}, Word{0x259d, 0x0ae3, 0},
        Word{0x2611, 0x0adc, 18000}, Word{0x2605, 0x0ae1, 13}, Word{0x260b, 0x0ae3, 0},
        Word{0x2ebf, 0x0adc, 16000}, Word{0x2eb3, 0x0ae1, 13}, Word{0x2eb9, 0x0ae3, 10},
        Word{0x35c0, 0x0adc, 5000}, Word{0x35c6, 0x0ae1, 15}, Word{0x35cc, 0x0ae3, 0},
        Word{0x27ef, 0x0adc, 22000}, Word{0x27f5, 0x0adf, 10}, Word{0x2450, 0x0adf, 7},
        Word{0x2f6a, 0x0adf, 17}, Word{0x2fa7, 0x0adf, 17},
        // Queue: serve, plunger, fast wall, left and right flipper.
        Word{0x0acf, 0x0012, 5}, Word{0x0bb6, 0x0012, 0xf006}, Word{0x18e4, 0x0012, 3},
        Word{0x3d21, 0x0012, 0x1004}, Word{0x3dbf, 0x0012, 0xf004}};
    for (const auto& item : words) {
        expect(word(0x3223, item.offset) == item.address &&
                   word(0x3223, static_cast<std::uint16_t>(item.offset + 2U)) == item.value,
               "EP1 sound constant differs from the executable at " + std::to_string(item.offset));
    }
    // Sweep starts: counter byte = 1, upward (0x0ADE) or downward (0x0AE6).
    for (const auto& [offset, counter] :
         {std::pair{0x24b4, 0x0ade}, std::pair{0x2592, 0x0ade}, std::pair{0x2600, 0x0ade},
          std::pair{0x2eae, 0x0ade}, std::pair{0x35bb, 0x0ade}, std::pair{0x212b, 0x0ae6},
          std::pair{0x225a, 0x0ae6}, std::pair{0x2941, 0x0ae6}}) {
        expect(word(0x3223, static_cast<std::uint16_t>(offset)) == counter &&
                   (word(0x3223, static_cast<std::uint16_t>(offset + 2)) & 0xffU) == 1U,
               "EP1 sweep direction differs from the executable");
    }
    const auto ds = executable.data_segment();
    expect(word(ds, 0x0012) == 0xffff && word(ds, 0x0014) == 0 && word(ds, 0x0adc) == 11000 &&
               (word(ds, 0x0ade) & 0xffU) == 0 && word(ds, 0x0adf) == 0 &&
               (word(ds, 0x0ae5) & 0xffU) == 0 && (word(ds, 0x0ae6) & 0xffU) == 0,
           "EP1 initial sound state differs from the executable");
    std::cout << "[PASS] S4e sound constants, sweep directions and initial state match EP1.EXE\n";
}

// Multiball stores, texts and clock against the user's EXE, then played by run_frame
// from the real right-hole, FB and F5 pixels.
void check_multiball(const Arguments& arguments) {
    using Access = epic::game::Ep1RulesTestAccess;
    const epic::core::DataDirectory data(arguments.data);
    const epic::platform::PlaySession source(data, 1, true, true);
    const auto& executable = source.assets().executable;
    const auto word = [&](const std::uint16_t segment, const unsigned offset) {
        const auto bytes = executable.bytes(segment, static_cast<std::uint16_t>(offset), 2);
        return static_cast<std::uint16_t>(std::to_integer<unsigned>(bytes[0]) |
                                         (std::to_integer<unsigned>(bytes[1]) << 8U));
    };
    struct Store {
        std::uint16_t instruction, address, value;
    };
    constexpr std::array stores{
        // Levels 3/5: slots 0 and 1, sound, clock, mode.
        Store{0x29c7, 0x6a46, 284}, Store{0x29cd, 0x6a52, 318}, Store{0x29d3, 0x6a00, 0},
        Store{0x29d9, 0x6a0c, 0xfe70}, Store{0x29df, 0x6a3a, 1}, Store{0x29e5, 0x6a3c, 1},
        Store{0x29eb, 0x6a48, 284}, Store{0x29f1, 0x6a54, 336}, Store{0x29f7, 0x6a02, 0},
        Store{0x29fd, 0x6a0e, 0xfe84}, Store{0x2a03, 0x0012, 11}, Store{0x2a18, 0x5886, 30},
        Store{0x2a1e, 0x5888, 0}, Store{0x2a24, 0x588e, 1},
        // Level 7: clock, mode, slots 0 to 2, second sweep.
        Store{0x2a39, 0x5886, 30}, Store{0x2a3f, 0x5888, 0}, Store{0x2a45, 0x588e, 2},
        Store{0x2a4b, 0x6a46, 239}, Store{0x2a51, 0x6a52, 236}, Store{0x2a57, 0x6a3a, 1},
        Store{0x2a5d, 0x6a3c, 1}, Store{0x2a63, 0x6a48, 284}, Store{0x2a69, 0x6a54, 336},
        Store{0x2a6f, 0x6a02, 0}, Store{0x2a75, 0x6a0e, 0xfe70}, Store{0x2a7b, 0x6a3e, 1},
        Store{0x2a81, 0x6a4a, 178}, Store{0x2a87, 0x6a56, 150}, Store{0x2a8d, 0x6a04, 0},
        Store{0x2a93, 0x6a10, 0}, Store{0x2a9e, 0x0adc, 16000}, Store{0x2aa4, 0x0ae7, 16},
        Store{0x2aaa, 0x0ae9, 0}};
    for (const auto& store : stores) {
        expect(word(0x3223, store.instruction) == 0x06c7 &&
                   word(0x3223, store.instruction + 2U) == store.address &&
                   word(0x3223, store.instruction + 4U) == store.value,
               "EP1 multiball store differs from the executable at " + std::to_string(store.instruction));
    }
    const auto ds = executable.data_segment();
    constexpr std::array<std::uint16_t, 6> award_texts{1765, 1784, 1804, 1823, 1843, 1858};
    constexpr std::array<std::uint16_t, 5> mode_texts{1657, 1657, 1685, 1714, 1734};
    for (unsigned index = 0; index < award_texts.size(); ++index) {
        expect(word(ds, 0x06d9U + 2U * index) == award_texts[index], "EP1 award text table changed");
    }
    for (unsigned index = 0; index < mode_texts.size(); ++index) {
        expect(word(ds, 0x066fU + 2U * index) == mode_texts[index], "EP1 mode text table changed");
    }

    const auto active_balls = [](const epic::platform::PlaySession& session) {
        const auto& balls = session.physics().balls();
        return std::count_if(balls.begin(), balls.end(), [](const auto& ball) { return ball.active != 0; });
    };
    for (const bool strict : {false, true}) {
        for (const std::uint16_t level : {std::uint16_t{3}, std::uint16_t{5}, std::uint16_t{7}}) {
            epic::platform::PlaySession session(data, 1, true, true, false, false, strict);
            session.reset_interactive();
            auto& physics = session.physics();
            auto* ep1 = dynamic_cast<epic::game::Ep1RulesRuntime*>(session.rules());
            expect(ep1 != nullptr, "Real-data multiball runtime is absent");
            // Let the serve countdown end first: its last step clears any mode.
            for (unsigned frame = 0; frame < 20; ++frame) {
                static_cast<void>(frame_events(physics));
            }
            Access::set_phys_level(*ep1, 0, level);
            // Playfield layer, as when a ball rolls into the hole. The start never writes it.
            physics.set_ball(0, epic::game::BallState{246, 229});
            physics.set_sensor_lockout(0);
            physics.set_sensor_cooldown(0);
            unsigned frames = 0;
            while (ep1->mode() == 0) {
                static_cast<void>(frame_events(physics));
                expect(++frames < 60U, "Real-data right hole never started the multiball");
            }
            const bool three = level == 7;
            expect(ep1->mode() == (three ? 2 : 1) && ep1->score(0) == 5000000 &&
                       active_balls(session) == (three ? 3 : 2),
                   "Real-data multiball start mismatch");
            expect(physics.balls()[1].x >= 280 && physics.balls()[1].y < 336 && physics.balls()[1].vy < 0,
                   "Real-data second ball was not launched");

            // Both lane balls leave the lane upwards and reach the top of the table.
            if (!three) {
                bool first = false;
                bool second = false;
                for (unsigned frame = 0; frame < 55U; ++frame) {
                    static_cast<void>(frame_events(physics));
                    first = first || (physics.balls()[0].active != 0 && physics.balls()[0].y < 100);
                    second = second || (physics.balls()[1].active != 0 && physics.balls()[1].y < 100);
                }
                expect(first && second, "Real-data multiball launch did not reach the top");
            }

            // One clock second later the countdown shows 29.
            const auto start = ep1->game_state().mode_frame;
            for (unsigned frame = start; frame < 60U; ++frame) {
                static_cast<void>(frame_events(physics));
            }
            const auto& shown = *ep1->presentation();
            expect(active_balls(session) >= 2 && ep1->game_state().mode_seconds == 29 && shown.message &&
                       shown.message->ds_offset == (three ? 1685U : 1657U) && shown.texts.size() == 1U &&
                       shown.texts[0].bytes == std::vector<std::uint8_t>({'2', '9'}),
                   "Real-data multiball countdown mismatch");

            // Slot 1 collects the jackpot of its mode on the real sensor pixels.
            const auto before = ep1->score(0);
            physics.set_ball(1, three ? epic::game::BallState{10, 16} : epic::game::BallState{98, 30});
            physics.set_sensor_lockout(0);
            physics.set_sensor_cooldown(0);
            if (three && !strict) {
                continue; // --legacy-dmd still refuses the F5 action.
            }
            frames = 0;
            while (ep1->mode() != 0) {
                static_cast<void>(frame_events(physics));
                expect(++frames < 200U && active_balls(session) >= 1, "Real-data jackpot never scored");
            }
            expect(ep1->score(0) - before >= (three ? 60000000U : 15000000U) &&
                       ep1->game_state().mode_seconds == 0 && ep1->balls_remaining() == 3,
                   "Real-data jackpot mismatch");

            // Left alone, every ball drains and exactly one ball of the game is lost.
            frames = 0;
            while (ep1->balls_remaining() == 3) {
                static_cast<void>(frame_events(physics));
                expect(++frames < 20000U, "Real-data multiball never ended");
            }
            expect(ep1->balls_remaining() == 2 && ep1->mode() == 0, "Real-data multiball end mismatch");
        }
    }
    std::cout << "[PASS] S5a multiball: EXE stores and texts, starts at levels 3/5/7, countdown, "
                 "both jackpots and natural end\n";
}

// F9 constants against the user's EXE, then the real ramp pixels in run_frame.
void check_ramps(const Arguments& arguments) {
    using Access = epic::game::Ep1RulesTestAccess;
    const epic::core::DataDirectory data(arguments.data);
    const epic::platform::PlaySession source(data, 1, true, true);
    const auto& executable = source.assets().executable;
    const auto code = [&](const std::uint16_t offset, const std::vector<unsigned>& expected) {
        const auto bytes = executable.bytes(0x3223, offset, expected.size());
        for (std::size_t index = 0; index < expected.size(); ++index) {
            expect(std::to_integer<unsigned>(bytes[index]) == expected[index],
                   "EP1 ramp code differs from the executable at " + std::to_string(offset));
        }
    };
    const auto low = [](const unsigned value) { return value & 0xffU; };
    const auto high = [](const unsigned value) { return value >> 8U; };
    // mov word [address],value / mov byte [address],value / lea bx,[text] / add-adc score.
    const auto word_store = [&](const std::uint16_t at, const unsigned address, const unsigned value) {
        code(at, {0xc7, 0x06, low(address), high(address), low(value), high(value)});
    };
    const auto byte_store = [&](const std::uint16_t at, const unsigned address, const unsigned value) {
        code(at, {0xc6, 0x06, low(address), high(address), value});
    };
    const auto text = [&](const std::uint16_t at, const unsigned ds) {
        code(at, {0x8d, 0x1e, low(ds), high(ds)});
    };
    const auto score = [&](const std::uint16_t at, const std::uint32_t points) {
        code(at, {0x81, 0x06, 0x6d, 0x5a, low(points), high(points & 0xffffU)});
    };
    const auto mask = [&](const std::uint16_t at, const unsigned address, const unsigned value) {
        code(at, {0x80, 0x3e, low(address), high(address), value});
    };
    code(0x2ab8, {0x83, 0x3e, 0x30, 0x6a, 75});        // Left limit.
    code(0x2d4a, {0x81, 0x3e, 0x30, 0x6a, 0x18, 0x01}); // Right limit, 280.
    word_store(0x2ad6, 0x0ae1, 9); word_store(0x2adc, 0x0ae3, 8); word_store(0x2ae2, 0x0adc, 6000);
    word_store(0x2b3f, 0x0adc, 3000); word_store(0x2b45, 0x0ae1, 7); word_store(0x2b4b, 0x0ae3, 13);
    word_store(0x2d69, 0x0ae1, 0); word_store(0x2d6f, 0x0ae3, 8); word_store(0x2d75, 0x0adc, 16000);
    word_store(0x2dca, 0x0adc, 16000); word_store(0x2dd0, 0x0ae1, 16); word_store(0x2dd6, 0x0ae3, 5);
    word_store(0x2c19, 0x5888, 0xffd8); word_store(0x2c1f, 0x5886, 10); word_store(0x2c25, 0x588e, 4);
    word_store(0x2cab, 0x5888, 0xffce); word_store(0x2cb1, 0x5886, 10); word_store(0x2cb7, 0x588e, 4);
    word_store(0x2ced, 0x5886, 30); word_store(0x2cf3, 0x5888, 0xffe2); word_store(0x2cf9, 0x588e, 3);
    word_store(0x2dff, 0x5ab1, 99); word_store(0x2d37, 0x0adc, 8500);
    byte_store(0x2d32, 0x0ae5, 1); byte_store(0x2e9a, 0x676b, 35); byte_store(0x2b1e, 0x676b, 15);
    byte_store(0x2b35, 0x5aa2, 2); byte_store(0x2ce4, 0x5aa2, 1); byte_store(0x2df5, 0x5a84, 2);
    text(0x2b05, 1217); text(0x2b15, 1232); text(0x2b5f, 2498); text(0x2b6c, 2523); text(0x2bb2, 1087);
    text(0x2bd7, 1237); text(0x2c09, 1110); text(0x2c37, 1264); text(0x2c5f, 1128); text(0x2c72, 1294);
    text(0x2c9b, 1147); text(0x2cca, 1323); text(0x2ce9, 1171); text(0x2d40, 1352); text(0x2da2, 2416);
    text(0x2e05, 1621); text(0x2e15, 1608); text(0x1149, 2043);
    score(0x2aef, 100000000); score(0x2b78, 100000); score(0x2bb6, 5000000); score(0x2c0d, 10000000);
    score(0x2c63, 20000000); score(0x2c9f, 35000000); score(0x2daf, 15000000);
    mask(0x2b97, 0x5ab3, 0x07); mask(0x2bee, 0x5ab4, 0x0f); mask(0x2c44, 0x5ab5, 0x1f);
    mask(0x2c80, 0x5ab6, 0x0f); mask(0x2cd8, 0x5ab7, 1);
    // Activation sound: mask, step, limit, reset, sample.
    code(0x08f9, {0x24, 0x1f}); code(0x08ff, {0x81, 0x06, 0xdc, 0x0a, 0xf4, 0x01});
    code(0x0905, {0x81, 0x3e, 0xdc, 0x0a, 0x04, 0x29}); code(0x091b, {0xb8, 0x12, 0x00});
    // Dot-matrix effect 11: first moving counter, last counter, chime, one row up.
    code(0x4313, {0x80, 0x3e, 0x3a, 0x0b, 11}); code(0x431e, {0x83, 0x3e, 0x3d, 0x0b, 120});
    code(0x4325, {0x81, 0x3e, 0x3d, 0x0b, 150, 0}); code(0x4336, {0x83, 0x3e, 0x3d, 0x0b, 125});
    code(0x4359, {0x81, 0xad, 0xc0, 0x10, 0x40, 0x01}); code(0x4363, {0x3d, 0x40, 0x01, 0x77});

    // A ball resting on the sensor pixels of each zone, on the ramp layer.
    struct Zone {
        int first, last;
        std::uint8_t bit;
        std::uint32_t points;
    };
    std::size_t zones = 0;
    for (const bool strict : {false, true}) {
        for (const auto& zone : {Zone{0, 74, 1, 100000}, Zone{75, 280, 4, 0}, Zone{281, 319, 2, 0}}) {
            const auto& buffer = source.physics().collision_buffer();
            bool found = false;
            for (std::size_t offset = 0; offset < 320U * 380U && !found; ++offset) {
                const int column = static_cast<int>(offset % 320U);
                const int x = column - 7;
                if (buffer[offset] != 0xf9 || x < zone.first || x > zone.last || offset < 320U * 7U) {
                    continue;
                }
                epic::platform::PlaySession session(data, 1, true, true, false, false, strict);
                session.reset_interactive();
                auto* ep1 = dynamic_cast<epic::game::Ep1RulesRuntime*>(session.rules());
                expect(ep1 != nullptr, "Real-data ramp runtime is absent");
                static_cast<void>(frame_events(session.physics()));
                session.physics().set_ball(
                    0, epic::game::BallState{static_cast<std::int16_t>(x),
                                             static_cast<std::int16_t>(offset / 320U - 7U), 0, 0, 0, 0, 1});
                session.physics().set_sensor_lockout(0);
                session.physics().set_sensor_cooldown(0);
                static_cast<void>(frame_events(session.physics()));
                const auto& state = ep1->player_state(0);
                if (state.req_ai == 0) {
                    continue; // Another colour or a cooldown came first at this pixel.
                }
                found = true;
                ++zones;
                expect(state.req_basic_io == (zone.bit == 2 ? 0 : zone.bit) && state.req_ai == zone.bit &&
                           ep1->score(0) == zone.points && session.physics().sensor_lockout() == 35 &&
                           state.android_level == (zone.bit == 2 ? 1 : 0) &&
                           ep1->bonus_ramps() == (zone.bit == 4 ? 0 : 1),
                       "Real-data ramp zone mismatch");
            }
        }
    }
    expect(zones >= 4, "Real EP1 ramp pixels were not found in both ramps");

    // From the last objective to the super jackpot, clock included, on real texts.
    epic::platform::PlaySession session(data, 1, true, true, false, false, true);
    session.reset_interactive();
    auto* ep1 = dynamic_cast<epic::game::Ep1RulesRuntime*>(session.rules());
    for (unsigned frame = 0; frame < 20; ++frame) {
        static_cast<void>(frame_events(session.physics()));
    }
    Access::set_android_level(*ep1, 0, 5);
    Access::set_req_activate(*ep1, 0, 1);
    const auto shoot = [&](const int x) {
        epic::game::SensorContext context;
        context.physics = &session.physics();
        context.value = 0xf9;
        context.layer = 1;
        context.x = static_cast<std::int16_t>(x);
        context.y = 52;
        expect(ep1->dispatch_sensor(context), "Real-data ramp shot refused");
        static_cast<void>(session.rules()->take_events());
    };
    shoot(38);
    expect(ep1->mode() == 3 && ep1->presentation()->message->ds_offset == 1171,
           "Real-data android activation mismatch");
    unsigned sound18 = 0;
    for (unsigned frame = 0; frame < 90; ++frame) {
        session.physics().run_frame([&](const std::uint64_t, const unsigned, const epic::game::StepReport& report) {
            for (const auto& play : report.sound_plays) {
                sound18 += play.sample == 18 ? 1U : 0U;
            }
        });
        static_cast<void>(session.rules()->take_events());
    }
    expect(ep1->game_state().mode_seconds == 29 && ep1->presentation()->message->ds_offset == 1714 &&
               sound18 == 2,
           "Real-data super-jackpot clock or activation sound mismatch");
    const auto before = ep1->score(0);
    shoot(38);
    expect(ep1->score(0) - before == 100000000 && ep1->mode() == 0 &&
               ep1->presentation()->message->ds_offset == 1217 &&
               ep1->presentation()->texts.size() == 1U,
           "Real-data super jackpot mismatch");
    std::cout << "[PASS] S5b F9: EXE constants, " << zones
              << " real sensor zones, android activation, sound 18 and super jackpot\n";
}

// A ball on the real FB sensor: a restarted 13/10 sweep to its end, then both flippers.
void check_natural_sweep(const Arguments& arguments, const fs::path& temporary) {
    const epic::core::DataDirectory data(arguments.data);
    const auto scenario = temporary / "s4e-sweep.json";
    {
        std::ofstream output(scenario, std::ios::binary);
        output << "{\"name\":\"s4e-sweep\",\"table\":1,\"frames\":70,"
                  "\"ball\":{\"active\":1,\"x\":98,\"y\":30,\"vx\":0,\"vy\":0,"
                  "\"xf\":0,\"yf\":0,\"layer\":0},\"inputs\":[";
        for (unsigned frame = 0; frame < 70U; ++frame) {
            output << (frame == 0 ? "" : ",") << (frame < 60U ? 0 : 3);
        }
        output << "],\"on_drain\":\"continue\",\"serve_on_empty\":false,\"mode\":\"physics\"}\n";
    }
    epic::platform::PlaySession session(data, 1, true, true, false, false, true);
    const auto parsed = epic::game::parse_scenario_file(scenario);
    epic::platform::apply_play_scenario(session.physics(), parsed);
    std::vector<std::pair<std::uint64_t, epic::game::SoundPlay>> sweep;
    std::vector<std::pair<std::uint64_t, epic::game::SoundPlay>> flippers;
    std::optional<std::uint64_t> requested;
    for (std::uint32_t frame = 0; frame < 70U; ++frame) {
        session.physics().set_input(parsed.input(frame));
        session.physics().run_frame([&](std::uint64_t, unsigned, const epic::game::StepReport& report) {
            for (const auto& event : report.rule_events) {
                if (event.handler == "EP1.FB.left_lane" && event.kind == epic::game::RuleEventKind::audio_sweep) {
                    requested = frame; // Still on the sensor after its lockout, the ball restarts it.
                    sweep.clear();
                }
            }
            for (const auto& play : report.sound_plays) {
                if (play.sample == 13 || play.sample == 10) {
                    sweep.emplace_back(frame, play);
                } else if (play.sample == 4) {
                    flippers.emplace_back(frame, play);
                }
            }
        });
    }
    expect(requested && sweep.size() == 4 && flippers.size() == 1, "Real-data FB sweep is incomplete");
    for (std::size_t index = 0; index < 4; ++index) {
        const auto& [frame, play] = sweep[index];
        expect(frame == *requested + 8U * (index + 1U) && play.sample == (index < 3 ? 13 : 10) &&
                   play.rate_hz == (index < 3 ? 18000U + 2000U * index : 11000U),
               "Real-data FB sweep timing or rate mismatch");
    }
    // Both flippers rise in the same step: the right one replaces the left one.
    expect(flippers[0] == std::pair(std::uint64_t{61}, epic::game::SoundPlay{4, 15, 11000}),
           "Real-data flipper sound mismatch");

    const auto native = temporary / "s4e-native.wav";
    const auto app = temporary / "s4e-app.wav";
    const std::string data_path = arguments.data.string();
    run_success(arguments.physics, {"--data", data_path, "--table", "1", "--game", "--no-music", "--scenario",
                                    scenario.string(), "--wav", native.string()});
    run_success(arguments.pinball, {"--data", data_path, "--table", "1", "--game", "--no-music", "--headless",
                                    "--scenario", scenario.string(), "--wav", app.string()});
    const auto wav = read_bytes(native);
    expect(wav == read_bytes(app) &&
               std::any_of(wav.begin() + 44, wav.end(), [](const auto byte) { return byte != decltype(byte){}; }),
           "EP1 SFX WAV outputs differ or are silent");
    std::cout << "[PASS] S4e natural FB sweep, flipper sound and app/native SFX WAV parity; SHA-256 "
              << hash(wav) << '\n';
}

// Three players through both executables: two changes of player, then the whole game up to SCORES.
void check_players_cli(const Arguments& arguments, const fs::path& temporary) {
    const std::string data = arguments.data.string();
    const auto run = [&](const std::string& tag, const unsigned frames, const bool traced) {
        const auto scenario = temporary / ("s6a-" + tag + ".json");
        {
            std::ofstream output(scenario, std::ios::binary);
            output << "{\"name\":\"s6a-players\",\"table\":1,\"frames\":" << frames
                   << ",\"ball\":{\"active\":1,\"x\":284,\"y\":336,\"vx\":0,\"vy\":0,"
                      "\"xf\":0,\"yf\":0,\"layer\":0},\"inputs\":[";
            for (unsigned frame = 0; frame < frames; ++frame) {
                const unsigned phase = frame % 120U;
                // The long pause lets SCORES and the bonus alternate.
                const unsigned bits = frame >= 1500U && frame < 2300U ? 0U
                                      : phase < 45U                  ? 4U
                                      : phase < 100U                 ? 0U
                                      : phase % 10U < 5U             ? 1U
                                                                     : 2U;
                output << (frame == 0 ? "" : ",") << bits;
            }
            output << "],\"on_drain\":\"continue\",\"serve_on_empty\":true,\"mode\":\"physics\"}\n";
        }
        std::array<std::vector<std::byte>, 2> traces;
        std::array<std::vector<std::byte>, 2> images;
        for (std::size_t program = 0; program < 2; ++program) {
            const auto base = "s6a-" + tag + (program == 0 ? "-native" : "-app");
            const auto trace = temporary / (base + ".jsonl");
            const auto image = temporary / (base + ".bmp");
            std::vector<std::string> options{"--data", data, "--table", "1", "--game", "--players", "3",
                                             "--scenario", scenario.string(), "--snapshot", image.string()};
            if (traced) {
                options.insert(options.end(), {"--trace", trace.string()});
            }
            if (program != 0) {
                options.push_back("--headless");
            }
            run_success(program == 0 ? arguments.physics : arguments.pinball, options);
            images[program] = read_bytes(image);
            if (traced) {
                traces[program] = read_bytes(trace);
            }
        }
        expect(traces[0] == traces[1] && images[0] == images[1], "Three-player CLI outputs differ");
        return std::pair{traces[0], images[0]};
    };
    const auto [trace, turn] = run("turns", 720, true);
    expect(text(trace).find("\"current_player\":2,\"balls_remaining\":3,\"ball_number\":1") != std::string::npos &&
               text(trace).find("\"player_count\":3") != std::string::npos,
           "Three-player CLI trace never reached the third player");
    const auto waiting = run("waiting", 1800, false).second;
    const auto last = run("scores", 7300, false).second;
    expect(turn != waiting && waiting != last, "Three-player CLI images do not change");
    const auto refused = [&](std::vector<std::string> options) {
        options.insert(options.begin(), {"--data", data, "--table", "1", "--frames", "1"});
        for (const auto& program : {arguments.physics, arguments.pinball}) {
            auto command = options;
            if (program == arguments.pinball) {
                command.push_back("--headless");
            }
            expect(command_status(program, command) != 0, "An invalid --players command was accepted");
        }
    };
    refused({"--game", "--players", "0"});
    refused({"--game", "--players", "5"});
    refused({"--players", "2"});
    for (const char* mode : {"--legacy-ball-cycle", "--legacy-dmd", "--no-presentation"}) {
        refused({"--game", "--players", "2", mode});
    }
    std::cout << "[PASS] S6a three-player app/native CLI parity; trace SHA-256 " << hash(trace) << "; snapshots "
              << hash(turn) << ' ' << hash(waiting) << ' ' << hash(last) << '\n';
}

// The pause and quit screens: EXE bytes, a whole game against the same game interrupted, CLI parity.
void check_options_and_demo(const Arguments& arguments, const fs::path& temporary) {
    const epic::core::DataDirectory data(arguments.data);
    epic::game::GameOptions options;
    options.demo = true;
    epic::platform::PlaySession session(data, 1, true, true, true, true, true, options);
    const auto& executable = session.assets().executable;
    const auto code = [&](const std::uint16_t offset, const std::vector<unsigned>& expected) {
        const auto bytes = executable.bytes(executable.entry_cs(), offset, expected.size());
        for (std::size_t index = 0; index < expected.size(); ++index) {
            expect(std::to_integer<unsigned>(bytes[index]) == expected[index],
                   "EP1 option code differs at " + std::to_string(offset + index));
        }
    };
    // Hints: 280 frames, then the next pair, until the launch.
    code(0x0813, {0x83, 0x3e, 0x35, 0, 0, 0x75, 3, 0xeb, 0x7c, 0x90, 0xff, 6, 0x37, 0, 0x81, 0x3e, 0x37, 0, 0x18, 1, 0x76, 0xf1, 0xc7, 6, 0x37, 0, 0, 0, 0x8b});
    code(0x0b44, {0x80, 0x3e, 0x5a, 0x6c, 1, 0x74, 0x10, 0x2e, 0x80, 0x3e, 0x97, 2, 1, 0x74, 8, 0x2e, 0x80, 0x3e, 0x96, 2, 1, 0x75, 0x28});
    // The demo holds the plunger like a key until 700.
    code(0x0b5b, {0x81, 0x3e, 0x97, 0x58, 0xbc, 2, 0x77, 0x16, 0x83, 6, 0x97, 0x58, 0xc});
    // Its hands.
    code(0x0c48, {0x80, 0x3e, 0x5a, 0x6c, 1, 0x75, 0xe, 0x80, 0x3e, 0xb, 0, 0, 0x74, 0xa, 0xfe, 0xe, 0xb, 0, 0xeb, 0x10});
    code(0x0cb1, {0x81, 0xbd, 0x52, 0x6a, 0x5e, 1, 0x72, 0x3b, 0x81, 0xbd, 0x46, 0x6a, 0x8a, 0, 0x77, 0x15, 0x83, 0xbd, 0x46, 0x6a, 0x58, 0x72, 0x2c, 0x2e, 0xc6, 6, 0x8d, 2, 1, 0xc6, 6, 0xb, 0, 0xa});
    code(0x0cff, {0x80, 0x3e, 0xa, 0, 0, 0x75, 0x10, 0x2e, 0x80, 0x3e, 0x9b, 2, 0x80, 0x73, 0xc, 0xe8, 0xcc, 6, 0xc6, 6, 0xa, 0, 0x14, 0xfe, 0xe, 0xa, 0});
    // T, S)low.
    code(0x0d46, {0x2e, 0x80, 0x3e, 0x9b, 2, 0x1f, 0x75, 9, 0xc7, 6, 0x73, 0x58, 3, 0, 0xeb, 0x20});
    // A nudge moves the view.
    code(0x0e3c, {0x83, 0x2e, 0x38, 0x6a, 0xa, 0x83, 0x3e, 0x38, 0x6a, 0, 0x7d, 6, 0xc7, 6, 0x38, 0x6a, 0xa, 0});
    // Enter.
    code(0x0e9d, {0x80, 0x3e, 0xa, 0, 0, 0x75, 0x38, 0x2e, 0x80, 0x3e, 0x9b, 2, 0x1c, 0x75, 0x34, 0xc6, 6, 0xa, 0, 0x28, 0x80, 0x36, 0x35, 0xb, 1, 0xc7, 6, 0x83, 0x58, 0, 0, 0x80, 0x3e, 0x35, 0xb, 1, 0x75, 0xe, 0xc6, 6, 0x34, 0xb, 2, 0xc7, 6, 0x36, 0xb, 0xe0, 1, 0xeb, 0x10, 0x90, 0xc6, 6, 0x34, 0xb, 1, 0xc7, 6, 0x36, 0xb, 0xb5, 1});
    code(0x0ee7, {0x83, 6, 0x36, 0xb, 2, 0xff, 0xe, 0x32, 0xb});
    // M, S.
    code(0x0f64, {0x80, 0x3e, 0xa, 0, 0, 0x75, 0x4f, 0x2e, 0x80, 0x3e, 0x9b, 2, 0x32, 0x74, 3, 0xe9, 0x8e, 0, 0xc6, 6, 0xa, 0, 0x14});
    code(0x1015, {0x80, 0x36, 0x9a, 0x67, 1, 0x80, 0x3e, 0x9a, 0x67, 1, 0x74, 4, 0x8d, 0x1e, 0xf7, 0xa});
    // Fade-in.
    code(0x1323, {0xc0, 0xec, 2, 0x38, 0xa5, 0x12, 0x50, 0x73, 0xd, 0x2a, 0xa5, 0x12, 0x50, 0xc0, 0xec, 3, 0xfe, 0xc4, 0, 0xa5, 0x12, 0x50});
    code(0x1364, {0xfe, 0xc5, 0x80, 0xfd, 0x11, 0x75, 0xb1});
    // The view.
    code(0x30ed, {0x8b, 0xd0, 0xd1, 0xe8, 0x4e, 0x83, 0xfe, 0, 0x75, 0xf8, 0x3d, 0, 0, 0x75, 6, 0x83, 0xfa, 0, 0x74, 1, 0x40, 3, 6, 0x38, 0x6a});
    // No prompt for the demo.
    code(0x34c3, {0x80, 0x3e, 0x5a, 0x6c, 1, 0x74, 0x4d});

    // A whole game without a player.
    session.reset_interactive();
    unsigned frames = 0;
    for (; !session.rules()->left_game(); ++frames) {
        expect(frames < 60000U, "The demo never ended");
        session.physics().set_input(epic::game::FrameInput{});
        session.physics().run_frame();
    }
    const auto* shown = session.rules()->presentation();
    expect(session.rules()->score(0) > 0 && shown->demo && !shown->status_panel && shown->palette_dim_passes == 21,
           "The demo ended in an unexpected state");

    const auto run = [&](const std::string& tag, const std::vector<std::string>& extra) {
        std::array<std::vector<std::byte>, 2> traces;
        std::array<std::vector<std::byte>, 2> images;
        for (std::size_t program = 0; program < 2; ++program) {
            const auto base = "s7a-" + tag + (program == 0 ? "-native" : "-app");
            const auto trace = temporary / (base + ".jsonl");
            const auto image = temporary / (base + ".bmp");
            std::vector<std::string> command{"--data", arguments.data.string(), "--table", "1", "--game", "--window",
                                             "--snapshot", image.string(), "--trace", trace.string()};
            command.insert(command.end(), extra.begin(), extra.end());
            if (program != 0) {
                command.push_back("--headless");
            }
            run_success(program == 0 ? arguments.physics : arguments.pinball, command);
            traces[program] = read_bytes(trace);
            images[program] = read_bytes(image);
        }
        expect(traces[0] == traces[1] && images[0] == images[1], "EP1 option outputs differ: " + tag);
        return images[0];
    };
    const auto plain = run("wait", {"--frames", "200"});
    const auto intro = run("intro", {"--frames", "100", "--intro"});
    const auto demo = run("demo", {"--frames", "700", "--demo", "--balls", "5", "--gravity", "1"});
    expect(plain != intro && intro != demo && plain.size() == demo.size(), "EP1 option images do not change");
    for (const std::vector<std::string>& refused :
         {std::vector<std::string>{"--balls", "0"}, {"--gravity", "2"}, {"--demo", "--players", "2"},
          {"--demo", "--legacy-ball-cycle"}, {"--window"}}) {
        std::vector<std::string> command{"--data", arguments.data.string(), "--table", "1", "--frames", "1", "--game"};
        command.insert(command.end(), refused.begin(), refused.end());
        expect(command_status(arguments.physics, command) != 0, "An invalid EP1 option was accepted: " + refused[0]);
        command.push_back("--headless");
        expect(command_status(arguments.pinball, command) != 0, "An invalid EP1 option was accepted: " + refused[0]);
    }
    std::cout << "[PASS] S7a options: EXE constants, a whole " << frames << "-frame demo game scoring "
              << session.rules()->score(0) << ", app and native outputs equal\n";
}

void check_interruptions(const Arguments& arguments, const fs::path& temporary) {
    using epic::game::InputKey;
    const epic::core::DataDirectory data(arguments.data);
    epic::platform::PlaySession plain(data, 1, true, true, true, true, true);
    epic::platform::PlaySession stopped(data, 1, true, true, true, true, true);
    const auto& executable = plain.assets().executable;
    const auto code = [&](const std::uint16_t offset, const std::vector<unsigned>& expected) {
        const auto bytes = executable.bytes(executable.entry_cs(), offset, expected.size());
        for (std::size_t index = 0; index < expected.size(); ++index) {
            expect(std::to_integer<unsigned>(bytes[index]) == expected[index],
                   "EP1 pause/quit code differs at " + std::to_string(offset + index));
        }
    };
    // P: clear the panel, banner, P up, any key down, any key up, panel again.
    code(0x0dcb, {0x2e, 0x80, 0x3e, 0x9b, 2, 0x19, 0x75, 0x2a, 0x9a, 0x23, 0x5c});
    code(0x0dd8, {0x9a, 0xde, 0x49});
    code(0x0ddd, {0x2e, 0x80, 0x3e, 0x9b, 2, 0x19, 0x74, 0xf8, 0x2e, 0x80, 0x3e, 0x9b, 2, 0x80, 0x77, 0xf8,
                  0x2e, 0x80, 0x3e, 0x9b, 2, 0x80, 0x72, 0xf8, 0x9a, 0x23, 0x5c});
    code(0x3b16, {0x80, 0x3e, 0x72, 0x58, 1, 0x75, 9, 0xc7, 0x06, 0x8e, 0x58, 0, 0});
    // Escape or Q: text, then the added ball, Y or Z, J or N with two frames.
    code(0x0e8a, {0x2e, 0x80, 0x3e, 0x9b, 2, 1, 0x74, 8, 0x2e, 0x80, 0x3e, 0x9b, 2, 0x10, 0x75, 3, 0xe8, 0x40, 5});
    code(0x13ea, {0x8d, 0x1e, 0x7d, 0x0a, 0xb8, 3, 1, 0xbf, 0, 0xc8, 0xe8});
    code(0x149a, {0x2e, 0x80, 0x3e, 0x9b, 2, 0x30, 0x75, 0x1e, 0xc7, 0x06, 0x3c, 0x6a, 1, 0,
                  0xc7, 0x06, 0x48, 0x6a, 0x64, 0, 0xc7, 0x06, 0x54, 0x6a, 0xd2, 0,
                  0xc7, 0x06, 0x02, 0x6a, 0xd8, 0xff, 0xc7, 0x06, 0x0e, 0x6a, 0, 0,
                  0x2e, 0x80, 0x3e, 0x9b, 2, 0x15, 0x74, 0x32, 0x2e, 0x80, 0x3e, 0x9b, 2, 0x2c, 0x74, 0x2a,
                  0x2e, 0x80, 0x3e, 0x9b, 2, 0x24, 0x75, 8});
    code(0x14e0, {0x2e, 0x80, 0x3e, 0x9b, 2, 0x31, 0x75, 0x0f, 0xc7, 0x06, 0x3d, 0x0b, 0xff, 0xff,
                  0xe8, 0x58, 0xed, 0xe8, 0x55, 0xed});
    // Eighteen passes; GAME OVER only after a finished game.
    code(0x137a, {0x8a, 0xa5, 0x12, 0x50, 0x80, 0xfc, 0, 0x74, 9, 0xc0, 0xec, 3, 0xfe, 0xc4, 0x28, 0xa5, 0x12, 0x50});
    code(0x13bc, {0x80, 0xfd, 4, 0x75, 0x11, 0x80, 0x3e, 0xd2, 0x0a, 1, 0x75, 0x0a});
    code(0x13d2, {0xfe, 0xc5, 0x80, 0xfd, 0x12});

    unsigned pauses = 0;
    unsigned quits = 0;
    unsigned extra = 0;
    unsigned frames = 0;
    unsigned charge = 0;
    plain.reset_interactive();
    stopped.reset_interactive();
    auto& first = dynamic_cast<epic::game::Ep1RulesRuntime&>(*plain.rules());
    auto& second = dynamic_cast<epic::game::Ep1RulesRuntime&>(*stopped.rules());
    const auto run = [](epic::platform::PlaySession& session, const epic::game::FrameInput input) {
        session.physics().set_input(input);
        session.physics().run_frame();
    };
    for (; !first.game_over(); ++frames) {
        expect(frames < 80000U, "The interrupted game never ended");
        const auto& ball = plain.physics().balls()[0];
        const bool lane = ball.active == 1 && ball.layer == 0 && ball.x >= 280 && ball.y >= 330 &&
                          plain.physics().serve_delay() == 0;
        std::uint8_t bits = 0;
        if (first.simulation_paused()) {
            bits = frames % 8U == 0 ? 1 : 0;
        } else if (lane && charge < 38U) {
            bits = 4;
            ++charge;
        } else {
            charge = lane ? charge : 0;
            bits = ball.active == 1 && ball.y > 340 && ball.x < 280 && frames % 16U < 8U ? 3 : 0;
        }
        const epic::game::FrameInput input{bits};
        const bool quit = frames / 53U % 2U == 1U;
        run(plain, input);
        auto pressed = input;
        if (frames % 53U == 20U) {
            pressed.key = quit ? InputKey::quit : InputKey::pause;
        }
        run(stopped, pressed);
        if (second.play_interrupted()) {
            (quit ? quits : pauses) += 1U;
            const auto keys = quit ? std::vector{InputKey::quit, InputKey::none, InputKey::no, InputKey::no}
                                   : std::vector{InputKey::pause, InputKey::none, InputKey::other};
            for (const auto key : keys) {
                run(stopped, epic::game::FrameInput{key});
                ++extra;
                expect(second.play_interrupted(), "A pause ended too early");
            }
            if (quit) {
                run(stopped, {});
                ++extra;
            }
            run(stopped, input);
            ++extra;
        }
        expect(!second.play_interrupted(), "A pause did not end");
        expect(std::equal(plain.physics().balls().begin(), plain.physics().balls().end(),
                          stopped.physics().balls().begin()) &&
                   first.player_state(0) == second.player_state(0) &&
                   first.balls_remaining() == second.balls_remaining() &&
                   first.game_state().skill_lane_rng == second.game_state().skill_lane_rng &&
                   first.presentation()->lamp_states == second.presentation()->lamp_states &&
                   first.presentation()->status_panel == second.presentation()->status_panel &&
                   first.presentation()->palette_dim_passes == second.presentation()->palette_dim_passes &&
                   first.game_over() == second.game_over(),
               "An interrupted game drifted from the same game without interruption");
    }
    expect(pauses > 20U && quits > 20U && first.score(0) != 0, "The interrupted game proves too little");

    const auto cli = [&](const std::string& tag, const std::vector<std::pair<unsigned, const char*>>& parts) {
        const auto scenario = temporary / ("s6b-" + tag + ".json");
        {
            std::ofstream output(scenario, std::ios::binary);
            unsigned total = 0;
            for (const auto& part : parts) {
                total += part.first;
            }
            output << "{\"name\":\"s6b\",\"table\":1,\"frames\":" << total
                   << ",\"ball\":{\"active\":1,\"x\":284,\"y\":336,\"vx\":0,\"vy\":0,"
                      "\"xf\":0,\"yf\":0,\"layer\":0},\"inputs\":[";
            const char* separator = "";
            for (const auto& part : parts) {
                for (unsigned frame = 0; frame < part.first; ++frame) {
                    output << std::exchange(separator, ",") << part.second;
                }
            }
            output << "],\"on_drain\":\"continue\",\"serve_on_empty\":true,\"mode\":\"physics\"}\n";
        }
        std::array<std::vector<std::byte>, 2> traces;
        std::array<std::vector<std::byte>, 2> images;
        for (std::size_t program = 0; program < 2; ++program) {
            const auto base = "s6b-" + tag + (program == 0 ? "-native" : "-app");
            const auto trace = temporary / (base + ".jsonl");
            const auto image = temporary / (base + ".bmp");
            std::vector<std::string> options{"--data", data.root().string(), "--table", "1", "--game", "--scenario",
                                             scenario.string(), "--snapshot", image.string(), "--trace",
                                             trace.string()};
            if (program != 0) {
                options.push_back("--headless");
            }
            run_success(program == 0 ? arguments.physics : arguments.pinball, options);
            traces[program] = read_bytes(trace);
            images[program] = read_bytes(image);
        }
        expect(traces[0] == traces[1] && images[0] == images[1], "Pause/quit CLI outputs differ");
        return std::pair{hash(traces[0]), hash(images[0])};
    };
    const std::vector<std::pair<unsigned, const char*>> pause{{45, "4"}, {60, "0"}, {5, "{\"key\":\"pause\"}"}, {20, "0"}};
    auto quit = pause;
    quit.insert(quit.end(), {{3, "{\"key\":\"other\"}"}, {30, "0"}, {30, "{\"key\":\"quit\"}"}});
    auto left = quit;
    left.insert(left.end(), {{1, "{\"key\":\"yes\"}"}, {18, "0"}});
    const auto paused_output = cli("pause", pause);
    const auto quit_output = cli("quit", quit);
    const auto left_output = cli("left", left);
    expect(paused_output != quit_output && quit_output != left_output, "Pause/quit CLI outputs do not change");
    std::cout << "[PASS] S6b pause/quit: EXE constants, a " << frames << "-frame game equal to itself with " << pauses
              << " pauses and " << quits << " refused quits (" << extra << " extra frames), app/native CLI parity; trace SHA-256 "
              << left_output.first << "; snapshots " << paused_output.second << ' ' << quit_output.second << ' '
              << left_output.second << '\n';
}

// Both executables use the strict kernel by default; --legacy-dmd leaves it out.
void check_default_dmd_cli(const Arguments& arguments, const fs::path& scenario, const fs::path& temporary) {
    const std::string data = arguments.data.string();
    const auto native = temporary / "s4d-native.jsonl";
    const auto app = temporary / "s4d-app.jsonl";
    const auto native_image = temporary / "s4d-native.bmp";
    const auto app_image = temporary / "s4d-app.bmp";
    run_success(arguments.physics, {"--data", data, "--table", "1", "--game", "--scenario", scenario.string(),
                                    "--trace", native.string(), "--snapshot", native_image.string()});
    run_success(arguments.pinball, {"--data", data, "--table", "1", "--game", "--headless", "--scenario",
                                    scenario.string(), "--trace", app.string(), "--snapshot",
                                    app_image.string()});
    const auto bytes = read_bytes(native);
    expect(bytes == read_bytes(app) && read_bytes(native_image) == read_bytes(app_image) &&
               text(bytes).find("\"strict_dmd\":{\"visible\":true,\"grey\":63,\"dots\":[") != std::string::npos,
           "Default strict CLI outputs differ or contain no plotted frame");
    expect(command_status(arguments.physics, {"--data", data, "--table", "1", "--legacy-dmd", "--frames", "1",
                                              "--scenario", scenario.string()}) != 0,
           "Native --legacy-dmd was accepted without --game");
    const auto simple = temporary / "s4d-simple-cycle.jsonl";
    const auto simple_image = temporary / "s4d-simple-cycle.bmp";
    run_success(arguments.physics, {"--data", data, "--table", "1", "--game", "--legacy-ball-cycle", "--scenario",
                                    scenario.string(), "--trace", simple.string(), "--snapshot",
                                    simple_image.string()});
    expect(hash(read_bytes(simple)) == "093c7e42f8d4447c44aac50178ffc1414a2398cb34a5de56986bd899ab6623aa" &&
               hash(read_bytes(simple_image)) ==
                   "fec326e5f56b6b2cb70a183ae11bada6f05c43773450701eac86af688f3c2d13",
           "--legacy-ball-cycle no longer reproduces the S4d default output");
    expect(command_status(arguments.physics, {"--data", data, "--table", "1", "--legacy-ball-cycle", "--frames",
                                              "1", "--scenario", scenario.string()}) != 0,
           "Native --legacy-ball-cycle was accepted without --game");
    std::cout << "[PASS] S4d default strict DMD CLI app/native parity; trace SHA-256 " << hash(bytes)
              << "; snapshot SHA-256 " << hash(read_bytes(native_image)) << '\n';
}

void check_original_cycle(const Arguments& arguments) {
    const epic::core::DataDirectory data(arguments.data);
    epic::platform::PlaySession optin(data, 1, true, true, false, true);
    optin.reset_interactive();
    static_cast<void>(optin.rules()->take_events());
    epic::game::Ep1RulesTestAccess::set_score(*dynamic_cast<epic::game::Ep1RulesRuntime*>(optin.rules()), 0, 500);
    auto* ep1 = dynamic_cast<epic::game::Ep1RulesRuntime*>(optin.rules());
    expect(ep1 != nullptr && optin.original_ball_cycle() && ep1->original_ball_cycle(),
           "Real-data S1b opt-in was not propagated");
    static_cast<void>(frame_events(optin.physics())); // Flush reset_interactive's pending new_game event.
    optin.physics().set_ball(0, epic::game::BallState{100, 399});
    optin.physics().set_ball(1, epic::game::BallState{200, 399});
    epic::game::Ep1RulesTestAccess::set_mode_state(*ep1, 4, 30, 40);

    auto events = frame_events(optin.physics());
    expect(optin.physics().balls()[0].active == 1 && optin.physics().balls()[0].x == 284 &&
               optin.physics().serve_delay() == 6 && optin.rules()->balls_remaining() == 3 &&
               ep1->game_state().mode == 4 && ep1->game_state().mode_seconds == 30 &&
               ep1->game_state().mode_frame == 41 && events.empty(), // The clock ticks before the drain test.
           "Real-data S1b serve did not precede delayed ball loss");
    while (optin.physics().serve_delay() > 2) {
        events = frame_events(optin.physics());
    }
    expect(optin.physics().serve_delay() == 2 && optin.rules()->balls_remaining() == 3 &&
               events.size() == 1 && events[0].kind == epic::game::RuleEventKind::audio &&
               events[0].handler == "EP1.serve2" && events[0].value == 5,
           "Real-data S1b serve2 mismatch");
    events = frame_events(optin.physics());
    expect(optin.physics().serve_delay() == 1 && optin.rules()->balls_remaining() == 2 &&
               ep1->game_state().mode == 0 && ep1->game_state().mode_seconds == 0 &&
               ep1->game_state().mode_frame == 0 && events.size() > 3 &&
               events[0].kind == epic::game::RuleEventKind::lamp && events[0].value == 20 &&
               events[0].auxiliary == 1 && events[1].kind == epic::game::RuleEventKind::lamp &&
               events[1].value == 19 && events[1].auxiliary == 3 &&
               std::count_if(events.begin(), events.end(), [](const auto& event) {
                   return event.kind == epic::game::RuleEventKind::ball_lost;
               }) == 1,
           "Real-data S1b serve1/ball-loss mismatch");
    const auto* cycle_presentation = ep1->presentation();
    expect(cycle_presentation != nullptr && cycle_presentation->lamp_writes.size() == 13 &&
               cycle_presentation->lamp_writes[0].slot == 20 &&
               cycle_presentation->lamp_writes[0].state == 1 &&
               cycle_presentation->lamp_writes[1].slot == 19 &&
               cycle_presentation->lamp_writes[1].state == 3,
           "Real-data S1b presentation lamp order mismatch");

    optin.rules()->new_game(optin.physics());
    static_cast<void>(optin.rules()->take_events());
    optin.physics().set_ball(0, epic::game::BallState{100, 399});
    optin.physics().set_ball(1, epic::game::BallState{200, 100});
    epic::game::Ep1RulesTestAccess::set_mode_state(*ep1, 1, 30, 40);
    static_cast<void>(frame_events(optin.physics()));
    expect(ep1->game_state().mode == 0 && ep1->game_state().mode_seconds == 0 &&
               ep1->game_state().mode_frame == 0 && optin.rules()->balls_remaining() == 3,
           "Real-data S1b mode-1 drain clear mismatch");

    epic::platform::PlaySession simplified(data, 1, true, true);
    simplified.reset_interactive();
    static_cast<void>(simplified.rules()->take_events());
    static_cast<void>(frame_events(simplified.physics())); // Flush pending reset events before the A/B drain.
    simplified.physics().set_ball(0, epic::game::BallState{100, 399});
    events = frame_events(simplified.physics());
    expect(simplified.rules()->balls_remaining() == 2 && simplified.physics().serve_delay() == 6 &&
               std::any_of(events.begin(), events.end(), [](const auto& event) {
                   return event.kind == epic::game::RuleEventKind::ball_lost;
               }),
           "Real-data S1b default immediate path changed");
    std::cout << "[PASS] real-data S1b opt-in serve/countdown/mode drain and default compatibility\n";
}

// S5c constants against the user's EXE, then whole games played from the plunger.
void check_ball_cycle(const Arguments& arguments, const fs::path& temporary) {
    using Access = epic::game::Ep1RulesTestAccess;
    const epic::core::DataDirectory data(arguments.data);
    epic::platform::PlaySession single(data, 1, true, true, true, true, true);
    const auto& executable = single.assets().executable;
    const auto code = [&](const std::uint16_t offset, const std::vector<unsigned>& expected) {
        const auto bytes = executable.bytes(0x3223, offset, expected.size());
        for (std::size_t index = 0; index < expected.size(); ++index) {
            expect(std::to_integer<unsigned>(bytes[index]) == expected[index],
                   "EP1 ball-cycle code differs from the executable at " + std::to_string(offset));
        }
    };
    const auto low = [](const unsigned value) { return value & 0xffU; };
    const auto high = [](const unsigned value) { return value >> 8U; };
    // Start: text, position, effect, counter, lamp 4, lane 2.
    code(0x04b4, {0x8d, 0x1e, 0x71, 0x05, 0xbf, 0x00, 0xc8, 0xb8, 6, 0});
    code(0x04c1, {0xc7, 0x06, 0x3d, 0x0b, 50, 0, 0xc6, 0x06, 0x76, 0x5a, 3, 0xc7, 0x06, 0x2b, 0x0b, 2, 0});
    // Lane rotation, whole: either flipper key, latch, four lanes, four lamps, skill lamp.
    code(0x102e, {0x2e, 0x80, 0x3e, 0x8f, 0x02, 1, 0x74, 8, 0x2e, 0x80, 0x3e, 0x8d, 0x02, 1, 0x75, 0x3d});
    code(0x103e, {0x80, 0x3e, 0x31, 0x0b, 1, 0x74, 0x3b, 0xc6, 0x06, 0x31, 0x0b, 1});
    code(0x104a, {0x8a, 0x16, 0xd7, 0x5a, 0xa1, 0xd8, 0x5a, 0xa3, 0xd7, 0x5a, 0xa0, 0xda, 0x5a, 0xa2, 0xd9, 0x5a,
                  0x88, 0x16, 0xda, 0x5a});
    code(0x105e, {0xa1, 0xd7, 0x5a, 0xa3, 0x74, 0x5a, 0xa1, 0xd9, 0x5a, 0xa3, 0x76, 0x5a});
    code(0x106a, {0x8b, 0x1e, 0x2b, 0x0b, 0x83, 0xfb, 4, 0x73, 0x0d, 0xc6, 0x87, 0x74, 0x5a, 3, 0xeb, 6, 0x90,
                  0xc6, 0x06, 0x31, 0x0b, 0});
    // Launch: text, position, AX, then the guard of the counter clears.
    code(0x0ba4, {0x8d, 0x1e, 0x23, 0x03, 0xbf, 0xc0, 0x12, 0xb8, 1, 0});
    code(0x0bd3, {0x80, 0x3e, 0x6f, 0x09, 1});
    std::uint16_t clear = 0x0bda;
    for (const unsigned counter : {0x3a3U, 0x3a5U, 0x3a1U, 0x3a9U, 0x3a7U, 0x3abU}) {
        code(clear, {0xc7, 0x06, low(counter), high(counter), 0, 0});
        clear = static_cast<std::uint16_t>(clear + 6U);
    }
    // Tilt message, dimming, ten lamps, replay, multiplier loop.
    code(0x0e72, {0x8d, 0x1e, 0x3b, 0x0a, 0xb8, 0x02, 0x01, 0xbf, 0x00, 0xc8});
    code(0x32fa, {0xc0, 0xec, 3, 0xfe, 0xc4, 0x28, 0xa5, 0x12, 0x50});
    code(0x332e, {0x80, 0xfd, 3});
    for (unsigned lamp = 0; lamp < 10; ++lamp) {
        code(static_cast<std::uint16_t>(0x3344U + 5U * lamp), {0xc6, 0x06, 0x92 + lamp, 0x5a, 1});
    }
    code(0x3399, {0xbf, 0x00, 0x96, 0xb8, 0x08, 0x01, 0x8d, 0x1e, 0xff, 0x09});
    code(0x3400, {0xff, 0x0e, 0xc4, 0x5a, 0x83, 0x3e, 0xc4, 0x5a, 0, 0x7e});
    code(0x340d, {0xc7, 0x06, 0xc4, 0x5a, 1, 0});
    // End of game: prompt text and position, 250-frame limit, Enter.
    code(0x34ca, {0xbf, 0x64, 0xf5, 0x8d, 0x1e, 0xf3, 0x09});
    code(0x3507, {0x81, 0x3e, 0x86, 0x58, 0xfa, 0x00, 0x77});
    code(0x350f, {0x2e, 0x80, 0x3e, 0x9b, 0x02, 0x1c});
    // Next skill lane and the ball-start sweep.
    code(0x35a8, {0x83, 0xfb, 4, 0x72, 3, 0xbb, 3, 0});
    code(0x35be, {0xc7, 0x06, 0xdc, 0x0a, 0x88, 0x13, 0xc7, 0x06, 0xe1, 0x0a, 15, 0, 0xc7, 0x06, 0xe3, 0x0a, 0, 0});
    // Change of player: last player, ball number, then the block saved and loaded.
    code(0x343e, {0x8a, 0x1e, 0x60, 0x67, 0x88, 0x1e, 0x39, 0x03, 0xb7, 0, 0x38, 0x1e, 0x61, 0x67, 0x76, 3});
    code(0x3451, {0xfe, 0x06, 0x5f, 0x67, 0xc6, 0x06, 0x60, 0x67, 0});
    code(0x352f, {0xfe, 0x06, 0x60, 0x67, 0x4b, 0xd1, 0xe3, 0x8b, 0x9f, 0x71, 0x65, 0x8d, 0x3e, 0x6c, 0x5a,
                  0x8d, 0x0e, 0xe0, 0x5a, 0x2b, 0xcf});
    const auto ds_bytes = [&](const unsigned offset, const std::size_t count) {
        const auto bytes = executable.bytes(executable.data_segment(), static_cast<std::uint16_t>(offset), count);
        std::vector<unsigned> values;
        for (const auto byte : bytes) {
            values.push_back(std::to_integer<unsigned>(byte));
        }
        return values;
    };
    const auto pointers = ds_bytes(0x6571, 8);
    for (std::size_t player = 0; player < 4; ++player) {
        expect(ds_bytes(pointers[player * 2U] | (pointers[player * 2U + 1U] << 8U), 0x74) == ds_bytes(0x5a6c, 0x74),
               "An EP1 player block differs from the live one");
    }
    // Waiting screens: 300 and 600 frames, title, first row, GO PLAYER.
    code(0x04ea, {0x3d, 0x2c, 0x01, 0x74, 0x0e, 0x3d, 0x58, 0x02});
    code(0x3338, {0xc7, 0x06, 0xb0, 0x05, 0x96, 0});
    code(0x04fd, {0x8d, 0x1e, 0x3a, 0x03, 0xbf, 0x00, 0x32, 0xb8, 0x00, 0x01});
    for (unsigned row = 0; row < 4; ++row) {
        const std::array<std::uint16_t, 4> names{0x050a, 0x057c, 0x05ee, 0x065d};
        const std::array<std::uint16_t, 4> large{0x055f, 0x05d1, 0x0643, 0x06b2};
        const std::array<std::uint16_t, 4> small{0x056a, 0x05dc, 0x064e, 0x06bd};
        const std::array<std::uint16_t, 4> last_names{0x38ff, 0x395f, 0x39bf, 0x3a1c};
        const std::array<std::uint16_t, 4> last_scores{0x394d, 0x39ad, 0x3a0d, 0x3a6a};
        const unsigned down = row * 0x1900U;
        const unsigned name = 0x341U + row * 9U;
        code(names[row], {0x8d, 0x1e, low(name), high(name), 0xbf, low(0x5de2U + down), high(0x5de2U + down)});
        code(large[row], {0xbf, low(0x5ba4U + down), high(0x5ba4U + down), 0x9a, 0x26, 0x59});
        code(small[row], {0xbf, low(0x5e5aU + down), high(0x5e5aU + down), 0x9a, 0xac, 0x59});
        code(last_names[row], {0x8d, 0x1e, low(name), high(name), 0xbf, low(0x8368U + down), high(0x8368U + down)});
        code(last_scores[row], {0xbf, low(0x83d4U + down), high(0x83d4U + down), 0x9a, 0xac, 0x59});
    }
    code(0x06cc, {0x88, 0x1e, 0x6f, 0x03, 0x8d, 0x1e, 0x65, 0x03, 0xbf, 0x9e, 0xe7});
    // End: five dimming passes, GAME OVER for 410 frames, SCORES; the gate at each launch.
    code(0x13bc, {0x80, 0xfd, 4});
    code(0x383b, {0x8d, 0x1e, 0xa2, 0x05, 0xb8, 0x05, 0x01, 0xbf, 0x80, 0x70});
    code(0x389f, {0x81, 0x3e, 0x86, 0x58, 0x9a, 0x01});
    code(0x38de, {0x8d, 0x1e, 0x3a, 0x03, 0xbf, 0x80, 0x57, 0xb8, 0x00, 0x01});
    code(0x0bb1, {0xe8, 0xbc, 0x38});
    // SHOOT AGAIN stays out of reach: no byte sequence can store a one in its flag.
    for (const unsigned at : {0x33b8U, 0x3415U, 0x341cU}) {
        code(static_cast<std::uint16_t>(at), {0x85, 0x58});
    }
    code(0x33b6, {0xc6, 0x06, 0x85, 0x58, 0});
    code(0x341a, {0xc6, 0x06, 0x85, 0x58, 0});
    const auto image = executable.bytes(0x3223, 0, 0x5d00);
    std::size_t references = 0;
    for (std::size_t index = 0; index + 1U < image.size(); ++index) {
        references += image[index] == std::byte{0x85} && image[index + 1U] == std::byte{0x58} ? 1U : 0U;
    }
    expect(references == 3U, "EP1 has another reference to the extra-ball flag");
    // The scans behind the bonus table: text, position and the unit each counter adds.
    const std::string bonus_code = [&] {
        std::string result;
        for (const auto byte : executable.bytes(0x3223, 0x35d1, 0x3832U - 0x35d1U)) {
            result += static_cast<char>(std::to_integer<unsigned char>(byte));
        }
        return result;
    }();
    const auto contains = [&](const std::vector<unsigned>& expected) {
        std::string needle;
        for (const auto value : expected) {
            needle += static_cast<char>(value);
        }
        expect(bonus_code.find(needle) != std::string::npos, "EP1 bonus constants differ from the executable");
    };
    struct Line {
        unsigned text, position;
        std::uint32_t unit;
    };
    const std::array<Line, 5> bonus_lines{{{0x3ad, 0x3e94, 400000}, {0x3c8, 0x5294, 100000},
                                          {0x3e3, 0x6694, 200000}, {0x3fe, 0x7a94, 60000},
                                          {0x419, 0x8e94, 300000}}};
    for (const auto& line : bonus_lines) {
        contains({0x8d, 0x1e, low(line.text), high(line.text)});
        contains({0xbf, low(line.position), high(line.position)});
        contains({0xb8, low(line.unit), high(line.unit & 0xffffU), 0xba, line.unit >> 16U, 0});
    }
    contains({0xbf, 0x7a, 0xaa});
    contains({0xbf, 0x54, 0xc3});

    // Whole games: a scripted plunger and flippers, nothing placed by hand. Every ball end
    // must pay exactly what its screen announces.
    unsigned balls = 0, replays = 0, scored = 0, rotations = 0, with_skill = 0, moved = 0;
    std::uint64_t frames = 0;
    unsigned waiting_scores = 0;
    struct Game {
        unsigned players, hold;
    };
    const std::array<Game, 6> games{{{1, 30}, {1, 38}, {1, 45}, {2, 38}, {3, 45}, {4, 30}}};
    unsigned expected_balls = 0;
    for (const auto [players, hold] : games) {
        std::optional<epic::platform::PlaySession> several;
        if (players > 1) {
            several.emplace(data, 1, true, true, true, true, true, epic::game::GameOptions{players});
        }
        auto& session = several ? *several : single;
        expected_balls += 3U * players;
        bool prompted = false;
        session.reset_interactive();
        auto& rules = dynamic_cast<epic::game::Ep1RulesRuntime&>(*session.rules());
        auto& physics = session.physics();
        unsigned charge = 0;
        unsigned waited = 0;
        bool held = false;
        for (unsigned frame = 0; !rules.game_over(); ++frame, ++frames) {
            expect(frame < 80000U, "Scripted game never ended");
            const auto& ball = physics.balls()[0];
            const bool lane = ball.active == 1 && ball.layer == 0 && ball.x >= 280 && ball.y >= 330 &&
                              physics.serve_delay() == 0;
            std::uint8_t bits = 0;
            // Every fourth ball waits long enough to see SCORES, then the bonus again.
            const bool linger = players > 1 && balls % 4U == 1U;
            waited = lane ? waited + 1U : 0U;
            if (rules.simulation_paused()) {
                bits = frame % 8U == 0 ? 1 : 0; // Answers GAME OVER and SCORES, not PRESS ENTER.
            } else if (lane && linger && waited < 500U) {
                bits = 0;
            } else if (lane && charge < hold) {
                bits = 4;
                ++charge;
            } else {
                charge = lane ? charge : 0;
                if (ball.active == 1 && ball.y > 340 && ball.x < 280 && frame % 16U < 8U) {
                    bits = 3;
                }
            }
            const auto player = rules.current_player();
            std::vector<epic::game::Ep1PlayerState> others;
            for (std::size_t other = 0; other < 4; ++other) {
                others.push_back(rules.player_state(other));
            }
            const auto before = rules.score(player);
            const auto remaining = rules.balls_remaining();
            const auto counters = Access::bonus_counters(rules);
            const auto multiplier = rules.player_state(player).bonus_multiplier;
            const bool tilted = physics.tilted();
            const bool ending = physics.serve_delay() == 2;
            const bool paused = rules.simulation_paused();
            const auto rules_lanes = rules.player_state(player).top_lanes;
            auto lanes = rules_lanes;
            const auto skill_lane = rules.game_state().skill_lane;
            physics.set_input(epic::game::FrameInput{bits});
            const auto events = frame_events(physics);
            // One rotation per press, on running frames only, across balls.
            std::vector<std::pair<std::uint32_t, std::uint32_t>> turned, wanted;
            for (const auto& event : events) {
                if (event.handler == "EP1.flipper_lane_change") {
                    turned.emplace_back(event.value, event.auxiliary);
                }
            }
            if (!paused) {
                if ((bits & 3U) != 0 && !held) {
                    std::rotate(lanes.begin(), lanes.begin() + 1, lanes.end());
                    for (std::uint32_t index = 0; index < 4U; ++index) {
                        wanted.emplace_back(index + 2U, lanes[index]);
                    }
                    if (skill_lane < 4U) {
                        wanted.emplace_back(skill_lane + 2U, 3U);
                        ++with_skill;
                    }
                    ++rotations;
                    moved += lanes != rules_lanes ? 1U : 0U;
                }
                held = (bits & 3U) != 0;
            }
            expect(turned == wanted, "Lane rotation differs from the flipper presses");
            for (std::size_t other = 0; other < 4; ++other) {
                expect(other == player || rules.player_state(other) == others[other],
                       "A frame changed the state of a player who was not playing");
            }
            const auto& screen = *rules.presentation();
            prompted = prompted || (!screen.texts.empty() && screen.texts.back().ds_offset == 0x9f3U);
            waiting_scores += screen.message && screen.message->ds_offset == 0x33aU && !paused &&
                                      !rules.game_over() && screen.message->render_frames == 1
                                  ? 1U
                                  : 0U;
            if (!ending || physics.serve_delay() != 1) {
                expect(rules.balls_remaining() == remaining && rules.current_player() == player,
                       "A ball was lost outside the ball end");
                continue;
            }
            expect(std::none_of(events.begin(), events.end(), [](const auto& event) {
                       return event.kind == epic::game::RuleEventKind::unsupported;
                   }),
                   "The ball end refused a message");
            std::uint32_t bonus = 0;
            for (std::size_t index = 0; index < counters.size(); ++index) {
                bonus += tilted ? 0U : std::min<std::uint32_t>(counters[index], 99U) * bonus_lines[index].unit;
            }
            const auto& shown = *rules.presentation();
            if (shown.message->ds_offset == 0x9ffU) {
                expect(rules.balls_remaining() == remaining && rules.current_player() == player &&
                           rules.score(player) == before,
                       "Replayed ball mismatch");
                ++replays;
            } else {
                const bool last = player + 1U == players;
                expect(rules.balls_remaining() == remaining - (last ? 1U : 0U) &&
                           rules.current_player() == (!last ? player + 1U : remaining == 1U ? player : 0U),
                       "Turn order mismatch");
                expect(rules.score(player) == before + multiplier * bonus &&
                           shown.message->ds_offset == (bonus == 0 ? 0xabdU : 0x31dU),
                       "Paid bonus differs from its counters");
                ++balls;
                scored += bonus != 0 ? 1U : 0U;
            }
            expect(shown.palette_dim_passes == 3, "Ball end did not dim the palette");
            if (balls == 1U && bonus != 0) {
                epic::platform::write_bmp(temporary / "s5c-bonus.bmp",
                                          epic::platform::to_abgr(session.render(false, 160)));
            }
        }
        const auto& end = *rules.presentation();
        expect(prompted, "Last ball did not show PRESS ENTER");
        expect(end.message && end.message->ds_offset == 0x33aU && end.message->position == 0x5780 &&
                   end.texts.size() == 2U * players && end.palette_dim_passes == 8,
               "The game did not end on SCORES");
        expect(rules.balls_remaining() == 0, "Game ended with balls left");
        std::cout << "  " << players << " player(s):";
        for (unsigned player = 0; player < players; ++player) {
            const std::string text(end.texts[player * 2U + 1U].bytes.begin(), end.texts[player * 2U + 1U].bytes.end());
            expect(text.substr(text.find_last_of(' ') + 1U) == std::to_string(rules.score(player)),
                   "SCORES does not show a player's score");
            std::cout << ' ' << rules.score(player);
        }
        std::cout << '\n';
    }
    expect(balls == expected_balls && scored != 0, "Scripted games did not end every ball");
    expect(waiting_scores != 0, "Scripted games never showed the waiting SCORES screen");
    expect(rotations != 0 && moved != 0, "Scripted games never moved a lit lane");

    epic::core::Persistence store(temporary / "s5c-saves", arguments.data);
    epic::platform::ViewerOptions options;
    options.game = options.data_explicit = options.table_explicit = true;
    options.table = 1;
    epic::platform::HighScoreController controller;
    controller.update(options, single.rules(), 1, &store);
    expect(controller.entering() && controller.score() == single.rules()->score(0),
           "The paid final score did not reach the high-score prompt");
    std::cout << "[PASS] S5c/S6a ball cycle: EXE constants, six whole games for one to four players, " << balls << " balls (" << scored
              << " with a bonus, " << replays << " replays, " << rotations << " lane rotations (" << moved
              << " moving a lit lane, " << with_skill << " with the skill lamp), " << waiting_scores << " waiting SCORES, " << frames
              << " frames) and the high-score prompt\n";
}

void run_pair(const Arguments& arguments, const fs::path& temporary, const std::string_view kind,
              const std::vector<std::string_view>& expected, const bool omit_frames,
              const bool check_physics_only, const std::string_view expected_trace = "",
              const std::string_view expected_snapshot = "") {
    const fs::path scenario = temporary / (std::string(kind) + ".json");
    write_scenario(scenario, kind);
    const std::string tag(kind);
    const auto physics_trace = temporary / (tag + "-physics.jsonl");
    const auto physics_repeated = temporary / (tag + "-physics-repeated.jsonl");
    const auto pinball_trace = temporary / (tag + "-pinball.jsonl");
    const auto physics_snapshot = temporary / (tag + "-physics.bmp");
    const auto physics_repeated_snapshot = temporary / (tag + "-physics-repeated.bmp");
    const auto pinball_snapshot = temporary / (tag + "-pinball.bmp");
    const std::string data = arguments.data.string();
    const std::string scenario_text = scenario.string();

    const auto physics_arguments = [&](const fs::path& trace, const fs::path& snapshot) {
        std::vector<std::string> values{"--data", data, "--table", "1", "--game",
                                        "--legacy-dmd"};
        if (!omit_frames) {
            values.insert(values.end(), {"--frames", "1"});
        }
        values.insert(values.end(), {"--scenario", scenario_text, "--trace", trace.string(),
                                     "--snapshot", snapshot.string()});
        return values;
    };
    run_success(arguments.physics, physics_arguments(physics_trace, physics_snapshot));
    run_success(arguments.physics, physics_arguments(physics_repeated, physics_repeated_snapshot));
    std::vector<std::string> pinball_arguments{"--data", data, "--table", "1", "--game",
                                               "--legacy-dmd", "--headless"};
    if (!omit_frames) {
        pinball_arguments.insert(pinball_arguments.end(), {"--frames", "1"});
    }
    pinball_arguments.insert(pinball_arguments.end(), {"--scenario", scenario_text, "--trace",
                                                       pinball_trace.string(), "--snapshot",
                                                       pinball_snapshot.string()});
    run_success(arguments.pinball, pinball_arguments);
    const auto muted_trace = temporary / (tag + "-muted.jsonl");
    const auto muted_snapshot = temporary / (tag + "-muted.bmp");
    auto muted_arguments = physics_arguments(muted_trace, muted_snapshot);
    muted_arguments.push_back("--mute");
    run_success(arguments.physics, muted_arguments);

    const Bytes first = read_bytes(physics_trace);
    expect(first == read_bytes(physics_repeated) && first == read_bytes(pinball_trace),
           tag + " EP1 game CLI traces are not deterministic/identical");
    expect(std::count(first.begin(), first.end(), std::byte{10}) == 3,
           tag + " EP1 game scenario did not emit three steps");
    const Bytes snapshot = read_bytes(physics_snapshot);
    expect(snapshot == read_bytes(physics_repeated_snapshot) && snapshot == read_bytes(pinball_snapshot),
           tag + " EP1 game CLI snapshots are not deterministic/identical");
    expect(first == read_bytes(muted_trace) && snapshot == read_bytes(muted_snapshot),
           tag + " --mute changed the EP1 game trace or snapshot");
    const std::string trace_text = text(first);
    for (const auto needle : expected) {
        expect(trace_text.find(needle) != std::string::npos,
               tag + " EP1 game trace lacks expected invariant: " + std::string(needle));
    }
    if (!expected_trace.empty()) {
        expect(hash(first) == expected_trace, tag + " golden trace SHA-256 changed");
    }
    if (!expected_snapshot.empty()) {
        expect(hash(snapshot) == expected_snapshot, tag + " golden snapshot SHA-256 changed");
    }

    if (check_physics_only) {
        const auto off_trace = temporary / (tag + "-physics-only.jsonl");
        const auto off_snapshot = temporary / (tag + "-physics-only.bmp");
        run_success(arguments.physics,
                    {"--data", data, "--table", "1", "--frames", "1", "--scenario", scenario_text,
                     "--trace", off_trace.string(), "--snapshot", off_snapshot.string()});
        const Bytes off = read_bytes(off_trace);
        expect(text(off).find("\"rules\"") == std::string::npos &&
                   text(off).find("epic-physics-sandbox-v1") != std::string::npos,
               "Physics-only trace unexpectedly contains rules fields");
        const Bytes off_snapshot_bytes = read_bytes(off_snapshot);
        expect(off_snapshot_bytes != snapshot,
               "FA game score display did not change the real-data snapshot");
        if (tag == "fa") {
            expect(hash(off) == "2d0d9a3212d63f07f6081feb2567bcdbaa3bd1ea2846f74779bbae5f43113ae8" &&
                       hash(off_snapshot_bytes) ==
                           "db004476e8ae5523324f9b2fd350e8301cfeaec8776e63f4cd5b39218d8eda09",
                   "FA physics-only trace/BMP hash changed");
            const auto physics_muted_trace = temporary / (tag + "-physics-only-muted.jsonl");
            const auto physics_muted_snapshot = temporary / (tag + "-physics-only-muted.bmp");
            run_success(arguments.physics,
                        {"--data", data, "--table", "1", "--frames", "1", "--scenario", scenario_text,
                         "--no-audio", "--trace", physics_muted_trace.string(),
                         "--snapshot", physics_muted_snapshot.string()});
            expect(off == read_bytes(physics_muted_trace) &&
                       off_snapshot_bytes == read_bytes(physics_muted_snapshot),
                   "FA physics-only --no-audio changed trace/BMP bytes");
        }
    }
    std::cout << "[PASS] " << tag << " 3-step repeated CLI trace+BMP parity; trace SHA-256 "
              << hash(first) << "; snapshot SHA-256 " << hash(snapshot) << '\n';
}

// The label distinguishes historical M3a goldens from new port-only baselines
// on the same versioned M3A no-presentation compatibility path.
void run_m3a_golden(const Arguments& arguments, const fs::path& temporary, const std::string_view kind,
                    const std::string& expected_trace, const std::string& expected_snapshot,
                    const std::string_view label = "M3a") {
    const std::string label_text(label);
    const fs::path scenario = temporary / (std::string(kind) + "-m3a.json");
    write_scenario(scenario, kind);
    const std::string tag(kind);
    const auto native_trace = temporary / (tag + "-m3a-native.jsonl");
    const auto native_snapshot = temporary / (tag + "-m3a-native.bmp");
    const auto pinball_trace = temporary / (tag + "-m3a-pinball.jsonl");
    const auto pinball_snapshot = temporary / (tag + "-m3a-pinball.bmp");
    const auto native_muted_trace = temporary / (tag + "-m3a-native-muted.jsonl");
    const auto native_muted_snapshot = temporary / (tag + "-m3a-native-muted.bmp");
    const auto pinball_muted_trace = temporary / (tag + "-m3a-pinball-muted.jsonl");
    const auto pinball_muted_snapshot = temporary / (tag + "-m3a-pinball-muted.bmp");
    run_success(arguments.physics,
                {"--data", arguments.data.string(), "--table", "1", "--game", "--no-presentation",
                 "--scenario", scenario.string(), "--trace", native_trace.string(),
                 "--snapshot", native_snapshot.string()});
    run_success(arguments.pinball,
                {"--data", arguments.data.string(), "--table", "1", "--game", "--no-presentation",
                 "--headless", "--scenario", scenario.string(), "--trace", pinball_trace.string(),
                 "--snapshot", pinball_snapshot.string()});
    run_success(arguments.physics,
                {"--data", arguments.data.string(), "--table", "1", "--game", "--no-presentation",
                 "--mute", "--scenario", scenario.string(), "--trace", native_muted_trace.string(),
                 "--snapshot", native_muted_snapshot.string()});
    run_success(arguments.pinball,
                {"--data", arguments.data.string(), "--table", "1", "--game", "--no-presentation",
                 "--no-audio", "--headless", "--scenario", scenario.string(),
                 "--trace", pinball_muted_trace.string(), "--snapshot", pinball_muted_snapshot.string()});
    const Bytes native_trace_bytes = read_bytes(native_trace);
    const Bytes native_snapshot_bytes = read_bytes(native_snapshot);
    expect(native_trace_bytes == read_bytes(pinball_trace) &&
               native_snapshot_bytes == read_bytes(pinball_snapshot),
           tag + " " + label_text + " compatibility CLIs are not identical");
    expect(native_trace_bytes == read_bytes(native_muted_trace) &&
               native_snapshot_bytes == read_bytes(native_muted_snapshot) &&
               native_trace_bytes == read_bytes(pinball_muted_trace) &&
               native_snapshot_bytes == read_bytes(pinball_muted_snapshot),
           tag + " " + label_text + " muted/no-audio compatibility bytes changed");
    expect(hash(native_trace_bytes) == expected_trace && hash(native_snapshot_bytes) == expected_snapshot,
           tag + " " + label_text + " compatibility trace/BMP hash changed");
    expect(text(native_trace_bytes).find("\"presentation\":") == std::string::npos &&
               text(native_trace_bytes).find("epic-physics-game-m3a-v1") != std::string::npos,
           tag + " " + label_text + " compatibility trace gained presentation fields");
    std::cout << "[PASS] " << tag << ' ' << label_text << " --no-presentation golden trace SHA-256 "
              << expected_trace << "; BMP SHA-256 " << expected_snapshot << '\n';
}

void run_parity(const Arguments& arguments) {
    epic::test::synthetic::TempDirectory temporary;
    const fs::path fa = temporary.path() / "fa.json";
    write_scenario(fa, "fa");
    check_real_score_display(arguments, fa);
    check_fa_multiplier_cap(arguments);
    check_center_hole_objective(arguments);
    check_flipper_lane_rotation(arguments);
    check_m3f_cli(arguments, temporary.path());
    check_one_way_gates(arguments);
    check_right_sink(arguments);
    check_gate_kickback(arguments);
    check_diverter(arguments);
    check_right_hole(arguments);
    check_armed_drop(arguments);
    check_dmd_data_layout(arguments);
    check_test_hole(arguments);
    check_strict_test_hole(arguments);
    check_sound_words(arguments);
    check_multiball(arguments);
    check_ramps(arguments);
    check_natural_sweep(arguments, temporary.path());
    check_default_dmd_cli(arguments, fa, temporary.path());
    check_kicker_award(arguments);
    check_original_cycle(arguments);
    check_ball_cycle(arguments, temporary.path());
    check_players_cli(arguments, temporary.path());
    check_interruptions(arguments, temporary.path());
    check_options_and_demo(arguments, temporary.path());
    run_pair(arguments, temporary.path(), "fa",
             {"\"score\":2050000", "\"score_refreshes\":2", "\"handled\":1",
              "epic-physics-game-m3b-v2", "\"presentation\":", "\"ds_offset\":1076",
              "\"message_counter\":2", "\"lamp_draws\":[", "\"lamp_writes\":["},
             true, true);
    run_pair(arguments, temporary.path(), "f0",
             {"\"extra_gravity\":13", "\"layer\":1", "\"handled\":1", "\"sensor_lockout\":1"},
             false, false);
    run_pair(arguments, temporary.path(), "f1",
             {"\"extra_gravity\":0", "\"layer\":0", "\"handled\":1", "\"vx\":0,\"vy\":0"},
             false, false);
    run_pair(arguments, temporary.path(), "f2",
             {"\"score\":10000", "\"score_refreshes\":1", "\"handled\":1",
              "\"sensor_lockout\":15", "\"lamp_writes\":["},
             false, false,
             "ce442e7dde4416ac729f3aa7addf3ae0627b5266d9790caecb9247a9a3611f4b",
             "a98288835f697779c7c7fa7b7d4b451c5c7dbbd698546a553fa0e1691b000a84");
    run_pair(arguments, temporary.path(), "f3",
             {"\"score\":10000", "\"score_refreshes\":1", "\"handled\":1",
              "\"sensor_lockout\":15", "\"lamp_writes\":["},
             false, false,
             "e4040205b2edfae2ecf1ef676edeeffaafe9d747e782909b6b337224dbcf9971",
             "dcb677ffcad9520ea4ce875426be5dc8630546d3800d2ecfe7e8e4fc98cada34");
    run_pair(arguments, temporary.path(), "f4",
             {"\"score\":10000", "\"score_refreshes\":1", "\"handled\":1",
              "\"sensor_lockout\":15", "\"lamp_writes\":["},
             false, false,
             "e810c08ac58a8900cbd1352f692d93fa4729331b775aacdb2a5bdd29af041f53",
             "ef31da4a95389e3791563caac89799191ed3737a1ed3e45f969c6cbcfe9f62f1");
    // Aggregate scan invariant: handled/dispatched include other colours in
    // this region. Only the explicit handler event proves right-sink reachability.
    run_pair(arguments, temporary.path(), "f6right",
             {"\"score\":0", "\"score_refreshes\":0", "\"handled\":6",
              "\"dispatched\":6", "\"sensor_lockout\":1", "\"vx\":0,\"vy\":0",
              "\"handler\":\"EP1.right_sink\"", "\"value\":54,\"auxiliary\":2"},
             false, false,
             "ba2e66042a276836582b948e78abcf00fd105f7896aa9ad68d1bdfe26d36d3ba",
             "434e8fe1cddce0f97545645a39493f1dde25f2d25562fa03e30cab00355b8aba");
    run_pair(arguments, temporary.path(), "f8kickback",
             {"\"handler\":\"EP1.F8.left_kickback\"", "\"value\":59,\"auxiliary\":2",
              "\"sensor_lockout\":15", "\"vy\":-300"},
             false, false,
             "b187f383adc5c8e9627802fe8558e563397f2c95a59e61ebde3d8381e8702ff9",
             "853dcbfb86e18fd0e7660849e14d00079b5df9937877f2863549df1ed8db0649");
    run_pair(arguments, temporary.path(), "fbleft",
             {"\"handler\":\"EP1.FB.left_lane\"", "\"value\":7,\"auxiliary\":3",
              "\"value\":910,\"auxiliary\":1", "\"sensor_lockout\":15", "\"extra\":16000"},
             false, false,
             "8e611d6ebf96d7e7b0a563b36422d6125542628ac0bb8ea2eef1c8c77d0f796c",
             "43fbd42dfa988590a65127791e880bca26f327a81ec25ce0359ffb40c6e4ed5e");
    run_m3a_golden(arguments, temporary.path(), "fa",
                   "d09522d0f97c885d487666b4754dd56067ea502e8f3b6c4a56bac006d1c6ccbc",
                   "017f696279e1496c08be45d94308e21d9125fbff3bc6f10bd84d0ba649419801");
    run_m3a_golden(arguments, temporary.path(), "f0",
                   "7c05e44961371ed07f229af79e63358db3a33021af8a1963d96953e56a989e9d",
                   "51c587d426099de73089c4d7e93fb6f79a4c2e622afd7ac9597ea2fd99a48817");
    run_m3a_golden(arguments, temporary.path(), "f1",
                   "0f827e9dfe90330394e66f29b6146846dc0e4597999ad6cb943f12935f7a84c9",
                   "0a818abace6e1dda1e05955f55cfcaf17b2398d1e448e136dc712edacbd0dc9a");
    run_m3a_golden(arguments, temporary.path(), "f6right",
                   "bb27c5f1d6d824e1600542f7233d8799571293b377de3a4c6847e294c3646b1a",
                   "2af718a17d29fc96f93a99be64fe966ac895439b2ebfb63dd41788862aa58f54",
                   "M3h new port-only");
    run_m3a_golden(arguments, temporary.path(), "f8kickback",
                   "b51d1d64c650226fdfad64b62280657feec14bf4452cd19b19e79eb2fef1f355",
                   "570329e45b21683fa8c3dd01950d87ed1efae731589d7f15c8d453bfb9c18284",
                   "M3j new port-only");
    run_m3a_golden(arguments, temporary.path(), "fbleft",
                   "9e685edae1759d5c09e74386a56d91fc2e55b498eabfc21aab93c1c4e320b6e8",
                   "b1e536630cd1d277337bf9129e2b19484bc5ab2da5b828fc512e3b5339f01ad7",
                   "M3k new port-only");
    std::cout << "Static M3a/M3b/M3c/M3d/M3e/M3f/M3h/M3i/M3j/M3k scenarios are documented port invariants, not comparisons "
                 "with or proof of original execution; no EP1 hand scenarios were supplied\n";
}

void run_high_score_smoke(const Arguments& arguments) {
    epic::test::synthetic::TempDirectory temporary;
    const auto scenario_path = temporary.path() / "high-score-fa.json";
    write_scenario(scenario_path, "fa");
    const epic::core::DataDirectory data(arguments.data);
    // M3a is intentional: this exercises the compatibility rules path, not
    // only the additive M3b presentation renderer.
    epic::platform::PlaySession session(data, 1, true, false);
    session.reset_interactive();
    const auto scenario = epic::game::parse_scenario_file(scenario_path);
    epic::platform::apply_play_scenario(session.physics(), scenario);
    session.physics().set_input(epic::game::FrameInput{});
    session.physics().run_frame();
    expect(session.rules() != nullptr && session.rules()->score(0) == 2050000,
           "M3a high-score smoke did not obtain the real FA score");
    // The simplified public rules API owns the three-ball loop. Drive its
    // documented ball-lost boundary to reach a real game_over state without
    // changing production rules or any existing scenario/trace golden.
    for (unsigned ball = 0; ball < 3U; ++ball) {
        session.rules()->ball_lost(session.physics());
    }
    expect(session.rules()->game_over(), "M3a high-score smoke did not reach game over");

    epic::core::Persistence store(temporary.path() / "saves", arguments.data);
    epic::platform::ViewerOptions options;
    options.game = true;
    options.presentation_enabled = false;
    options.data_explicit = true;
    options.table_explicit = true;
    options.table = 1;
    epic::platform::HighScoreController controller;
    controller.update(options, session.rules(), 1, &store);
    expect(controller.entering(), "Qualifying M3a score did not open initials entry");
    const auto entry_frame = epic::platform::make_launcher_initials_frame(
        controller.initials(), 1, controller.score(), session.assets().palette.colors);
    epic::platform::write_bmp(temporary.path() / "high-score-entry.bmp",
                              epic::platform::to_abgr(entry_frame));
    controller.type('m');
    controller.type('5'); // Digits are refused and do not consume a cell.
    controller.type('a');
    controller.type('a');
    expect(controller.result(), "M3a high-score initials did not complete");
    expect(controller.saved_entry().has_value() && controller.saved_entry()->initials == "MAA",
           "M3a high-score initials normalization mismatch");
    expect(controller.rank() == 0U && controller.saved_entry()->score == 2050000,
           "M3a high-score rank/score mismatch");
    const auto result_frame = epic::platform::make_launcher_high_score_result_frame(
        1, *controller.saved_entry(), controller.rank(), session.assets().palette.colors);
    epic::platform::write_bmp(temporary.path() / "high-score-result.bmp",
                              epic::platform::to_abgr(result_frame));
    epic::core::Persistence restarted(temporary.path() / "saves", arguments.data);
    expect(restarted.highscores().entries(1).size() == 1U &&
               restarted.highscores().entries(1)[0].initials == "MAA" &&
               restarted.highscores().entries(1)[0].score == 2050000,
           "M3a high-score did not survive restart");
    std::cout << "[PASS] M3a real FA score 2050000, game-over initials, rank #1, atomic save/restart and BMP frames\n";
}

void run_smoke(const Arguments& arguments) {
    run_success(arguments.pinball,
                {"--data", arguments.data.string(), "--table", "1", "--game", "--smoke-test",
                 "--frames", "2", "--scale", "1"});
    std::cout << "[PASS] EP1 M3b/M3c game SDL dummy smoke (2 presented and simulated frames)\n";
    run_high_score_smoke(arguments);
}

void run_mute(const Arguments& arguments) {
    // CTest supplies dummy video and an invalid audio driver. Success therefore
    // proves that --mute never initializes the SDL audio subsystem/device.
    run_success(arguments.pinball,
                {"--data", arguments.data.string(), "--table", "1", "--game", "--smoke-test",
                 "--frames", "2", "--scale", "1", "--mute"});
    std::cout << "[PASS] EP1 game --mute smoke with invalid SDL audio driver\n";
}

void run_refusals(const Arguments& arguments) {
    for (int table = 1; table <= 13; ++table) {
        if (epic::game::game_rules_available(table)) {
            continue;
        }
        const std::string number = std::to_string(table);
        const int physics = command_status(arguments.physics,
                                           {"--data", arguments.data.string(), "--table", number,
                                            "--game", "--frames", "0"});
        expect(physics != 0, "epic-physics unexpectedly accepted EP" + number + " --game");
        const int pinball = command_status(arguments.pinball,
                                           {"--data", arguments.data.string(), "--table", number,
                                            "--game", "--headless", "--frames", "0"});
        expect(pinball != 0, "epic-pinball unexpectedly accepted EP" + number + " --game");
        std::cout << "[PASS] EP" << number << " --game refused by both CLIs (physics=" << physics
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

        if (arguments.mode == "all" || arguments.mode == "parity") {
            run_parity(arguments);
        }
        if (arguments.mode == "all" || arguments.mode == "smoke") {
            run_smoke(arguments);
        }
        if (arguments.mode == "all" || arguments.mode == "refusals") {
            run_refusals(arguments);
        }
        if (arguments.mode == "mute") {
            run_mute(arguments);
        }
        return 0;
    } catch (const std::exception& exception) {
        std::cerr << "EP1 game integration test failed: " << exception.what() << '\n';
        return 1;
    }
}
