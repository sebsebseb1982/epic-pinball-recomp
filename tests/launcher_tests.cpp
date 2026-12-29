#include "game/table_rules.h"
#include "test_framework.h"

#include "platform/launcher.h"

#ifdef EPIC_PLAY_HAS_SDL
#include "platform/launcher_sdl_input.h"
#include "platform/menu_keys.h"
#endif

#include <cstdint>
#include <string>
#include <vector>

namespace {

using epic::core::InterpolationSetting;
using epic::core::Settings;
using epic::platform::InitialsEntry;
using epic::platform::LauncherAction;
using epic::platform::LauncherMode;
using epic::platform::LauncherModel;
using epic::platform::LauncherScreen;

epic::platform::ViewerOptions parse_arguments(const std::vector<std::string>& arguments) {
    std::vector<std::string> storage;
    storage.emplace_back("epic-pinball");
    storage.insert(storage.end(), arguments.begin(), arguments.end());
    std::vector<char*> argv;
    for (auto& argument : storage) {
        argv.push_back(argument.data());
    }
    return epic::platform::parse_viewer_arguments(static_cast<int>(argv.size()), argv.data());
}

bool has_mode(const std::vector<LauncherMode>& modes, const LauncherMode mode) {
    for (const auto candidate : modes) {
        if (candidate == mode) {
            return true;
        }
    }
    return false;
}

} // namespace

TEST_CASE("launcher CLI parses saves and rejects ambiguous or scripted persistence") {
    const auto options = parse_arguments({"--launcher", "--data", "data", "--table", "2",
                                          "--saves", "conf", "--scale", "3", "--fullscreen"});
    CHECK(options.launcher && options.data_explicit && options.table_explicit);
    CHECK(options.table == 2 && options.saves == "conf" && options.saves_explicit);
    CHECK(options.scale == 3U && options.fullscreen && options.fullscreen_explicit);
    CHECK(options.uses_real_data());
    CHECK_THROWS(parse_arguments({"--launcher", "--data", "data", "--viewer"}));
    CHECK_THROWS(parse_arguments({"--launcher", "--data", "data", "--headless", "--frames", "1"}));
    CHECK_THROWS(parse_arguments({"--launcher", "--smoke-test", "--frames", "1"}));
    CHECK_THROWS(parse_arguments({"--launcher", "--data", "data", "--saves", "data/saves"}));
    const auto game = parse_arguments({"--data", "data", "--table", "1", "--game", "--saves", "conf"});
    CHECK(game.game && game.saves_explicit);
    CHECK_THROWS(parse_arguments({"--data", "data", "--table", "1", "--game", "--headless",
                                  "--frames", "1", "--saves", "conf"}));
}

TEST_CASE("S18 the original menu is what the program starts without another mode") {
    const auto portmaster = parse_arguments({"--data", "data", "--saves", "conf", "--fullscreen"});
    CHECK(portmaster.menu && !portmaster.launcher && portmaster.saves_explicit && portmaster.fullscreen);
    CHECK(parse_arguments({}).menu && parse_arguments({"--data", "data"}).menu);
    CHECK(parse_arguments({"--no-music", "--scale", "2"}).menu && parse_arguments({"--menu"}).uses_real_data());
    const auto smoke = parse_arguments({"--data", "data", "--saves", "conf", "--smoke-test", "--frames", "1"});
    CHECK(smoke.menu && smoke.smoke_test);
    CHECK(!parse_arguments({"--smoke-test", "--frames", "1"}).menu);
    CHECK_THROWS(parse_arguments({"--menu", "--launcher", "--data", "data"}));
    CHECK_THROWS(parse_arguments({"--menu", "--table", "2"}));
    CHECK_THROWS(parse_arguments({"--menu", "--headless", "--frames", "1"}));
    CHECK_THROWS(parse_arguments({"--menu", "--saves", "data/saves"}));
    CHECK_THROWS(parse_arguments({"--table", "2"}));
    CHECK_THROWS(parse_arguments({"--menu", "--players", "2"}));
    CHECK(!parse_arguments({"--data", "data", "--table", "1", "--game"}).game_options().returns_to_menu);
}

TEST_CASE("S5d lane rotation is the default and the compatibility modes need the flag") {
    const auto game = [](std::vector<std::string> extra) {
        extra.insert(extra.begin(), {"--data", "data", "--table", "1", "--game"});
        return parse_arguments(extra).lane_rotation();
    };
    CHECK(game({}) && game({"--flipper-lane-rotation"}));
    CHECK(parse_arguments({"--data", "data", "--launcher"}).lane_rotation());
    for (const auto* mode : {"--legacy-ball-cycle", "--legacy-dmd", "--no-presentation"}) {
        CHECK(!game({mode}) && game({mode, "--flipper-lane-rotation"}));
    }
}

TEST_CASE("M3f flipper lane rotation flag is game-only") {
    const auto options = parse_arguments({"--data", "data", "--table", "1", "--game",
                                          "--flipper-lane-rotation"});
    CHECK(options.game && options.flipper_lane_rotation);
    CHECK_THROWS(parse_arguments({"--data", "data", "--table", "1", "--play",
                                  "--flipper-lane-rotation"}));
    CHECK_THROWS(parse_arguments({"--data", "data", "--table", "1", "--game",
                                  "--flipper-lane-rotation", "--flipper-lane-rotation"}));
    CHECK(epic::platform::viewer_help().find("--flipper-lane-rotation") != std::string::npos);
}

TEST_CASE("S4d strict DMD is the default and --legacy-dmd is a game-only opt-out") {
    CHECK(parse_arguments({"--data", "data", "--table", "1", "--game"}).strict_dmd);
    CHECK(parse_arguments({"--data", "data", "--launcher"}).strict_dmd);
    CHECK(!parse_arguments({"--data", "data", "--table", "1", "--game", "--legacy-dmd"}).strict_dmd);
    CHECK_THROWS(parse_arguments({"--data", "data", "--table", "1", "--play", "--legacy-dmd"}));
    CHECK_THROWS(parse_arguments({"--data", "data", "--table", "1", "--game", "--legacy-dmd",
                                  "--legacy-dmd"}));
    CHECK(epic::platform::viewer_help().find("--legacy-dmd") != std::string::npos);
}

TEST_CASE("S5c original ball cycle is the default and both older paths keep the simplified one") {
    const auto game = [](std::vector<std::string> extra) {
        extra.insert(extra.begin(), {"--data", "data", "--table", "1", "--game"});
        return parse_arguments(extra).original_ball_cycle();
    };
    CHECK(game({}) && parse_arguments({"--data", "data", "--launcher"}).original_ball_cycle());
    CHECK(!game({"--legacy-ball-cycle"}) && !game({"--legacy-dmd"}) && !game({"--no-presentation"}));
    CHECK(!game({"--legacy-ball-cycle", "--legacy-dmd"}));
    CHECK_THROWS(game({"--legacy-ball-cycle", "--legacy-ball-cycle"}));
    CHECK_THROWS(parse_arguments({"--data", "data", "--table", "1", "--play", "--legacy-ball-cycle"}));
    CHECK(epic::platform::viewer_help().find("--legacy-ball-cycle") != std::string::npos);
}

TEST_CASE("S6a player count is bounded, game-only and needs the original cycle") {
    const auto game = [](std::vector<std::string> extra) {
        extra.insert(extra.begin(), {"--data", "data", "--table", "1", "--game"});
        return parse_arguments(extra).players;
    };
    CHECK(game({}) == 1 && game({"--players", "1"}) == 1 && game({"--players", "4"}) == 4);
    CHECK(game({"--players", "1", "--legacy-dmd"}) == 1);
    for (const auto* value : {"0", "5", "-1", "two", "2x"}) {
        CHECK_THROWS(game({"--players", value}));
    }
    CHECK_THROWS(game({"--players", "2", "--players", "2"}));
    for (const auto* mode : {"--legacy-ball-cycle", "--legacy-dmd", "--no-presentation"}) {
        CHECK_THROWS(game({"--players", "2", mode}));
    }
    CHECK_THROWS(parse_arguments({"--data", "data", "--table", "1", "--play", "--players", "2"}));
    CHECK_THROWS(parse_arguments({"--data", "data", "--launcher", "--players", "2"}));
    CHECK(epic::platform::viewer_help().find("--players") != std::string::npos);
}

TEST_CASE("S6a launcher chooses the players on the EP1 game line") {
    LauncherModel model;
    model.handle(LauncherAction::accept);
    model.handle(LauncherAction::right); // Other lines keep moving the cursor.
    CHECK(model.selected_mode() == LauncherMode::play && model.players() == 1);
    model.handle(LauncherAction::right);
    CHECK(model.selected_mode() == LauncherMode::game);
    for (const unsigned expected : {2U, 3U, 4U, 1U, 2U}) {
        model.handle(LauncherAction::right);
        CHECK(model.players() == expected && model.selected_mode() == LauncherMode::game);
    }
    model.handle(LauncherAction::left);
    model.handle(LauncherAction::left);
    CHECK(model.players() == 4);
    model.handle(LauncherAction::accept);
    CHECK((model.take_launch_request() == epic::platform::LaunchRequest{LauncherMode::game, 1, 4}));
    model.settings().presentation_enabled = false;
    model.handle(LauncherAction::right);
    CHECK(model.players() == 1 && !model.status().empty());
    model.handle(LauncherAction::accept);
    CHECK((model.take_launch_request() == epic::platform::LaunchRequest{LauncherMode::game, 1, 1}));
}

TEST_CASE("launcher exposes exactly the supported mode matrix") {
    for (int table = 1; table <= 13; ++table) {
        const auto modes = epic::platform::available_launcher_modes(table);
        CHECK(has_mode(modes, LauncherMode::viewer));
        CHECK(has_mode(modes, LauncherMode::play) == (table == 1 || table == 2 || table == 13));
        CHECK(has_mode(modes, LauncherMode::game) == epic::game::game_rules_available(table));
        CHECK(epic::platform::launcher_mode_available(LauncherMode::viewer, table));
        CHECK(epic::platform::launcher_mode_available(LauncherMode::play, table) ==
              (table == 1 || table == 2 || table == 13));
        CHECK(epic::platform::launcher_mode_available(LauncherMode::game, table) ==
              epic::game::game_rules_available(table));
    }
    CHECK(!epic::platform::launcher_mode_available(LauncherMode::viewer, 0));
    CHECK(!epic::platform::launcher_mode_available(LauncherMode::viewer, 14));
    CHECK_THROWS(epic::platform::available_launcher_modes(0));
    CHECK_THROWS(epic::platform::available_launcher_modes(14));
}

TEST_CASE("launcher keyboard navigation launches modes and refuses unavailable ones") {
    LauncherModel model;
    CHECK(model.screen() == LauncherScreen::tables);
    CHECK(model.selected_table() == 1);
    model.handle(LauncherAction::down); // EP2
    CHECK(model.selected_table() == 2);
    model.handle(LauncherAction::accept);
    CHECK(model.screen() == LauncherScreen::modes);
    model.handle(LauncherAction::down); // play
    CHECK(model.selected_mode() == LauncherMode::play);
    model.handle(LauncherAction::accept);
    const auto launch = model.take_launch_request();
    CHECK(launch.has_value());
    CHECK(launch->mode == LauncherMode::play && launch->table == 2);
    CHECK(!model.pending_launch());
    CHECK(model.settings().last_mode == "play" && model.settings().last_table == 2);

    model.handle(LauncherAction::back);
    int unwritten = 3;
    while (unwritten <= 13 && epic::game::game_rules_available(unwritten)) {
        ++unwritten;
    }
    if (unwritten <= 13) {
        model.select_table(unwritten);
        model.handle(LauncherAction::accept);
        // The mode cursor retains the last valid mode when possible; explicitly
        // select game and verify that it cannot bypass the missing rules.
        model.handle(LauncherAction::down);
        model.handle(LauncherAction::down);
        CHECK(model.selected_mode() == LauncherMode::game);
        model.handle(LauncherAction::accept);
        CHECK(!model.pending_launch());
        CHECK(model.status().find("RULES") != std::string::npos);
        model.handle(LauncherAction::back);
        CHECK(model.screen() == LauncherScreen::tables);
    }

    model.select_table(1);
    model.handle(LauncherAction::accept);
    model.handle(LauncherAction::down); // game (last mode was play)
    model.handle(LauncherAction::start); // controller Start is accept
    CHECK(model.pending_launch().has_value());
    CHECK(model.pending_launch()->mode == LauncherMode::game);
    model.handle(LauncherAction::back); // Same-event-queue cancellation.
    CHECK(!model.pending_launch());
}

TEST_CASE("launcher options are bounded and scores and quit are reachable") {
    LauncherModel model;
    // Move from EP1 to OPTIONS (index 13), then open it.
    for (unsigned index = 0; index < 13U; ++index) {
        model.handle(LauncherAction::down);
    }
    CHECK(model.selected_index() == 13U);
    model.handle(LauncherAction::accept);
    CHECK(model.screen() == LauncherScreen::options);
    model.handle(LauncherAction::down); // scale
    for (unsigned index = 0; index < 10U; ++index) {
        model.handle(LauncherAction::right);
    }
    CHECK(model.settings().scale == 4U);
    for (unsigned index = 0; index < 10U; ++index) {
        model.handle(LauncherAction::left);
    }
    CHECK(model.settings().scale == 1U);
    model.handle(LauncherAction::back);
    CHECK(model.screen() == LauncherScreen::tables);
    model.handle(LauncherAction::down); // high scores
    model.handle(LauncherAction::accept);
    CHECK(model.screen() == LauncherScreen::scores);
    CHECK(model.score_table() == 13); // EP13 was the last table row visited.
    model.handle(LauncherAction::right);
    CHECK(model.score_table() == 1);
    model.handle(LauncherAction::left);
    CHECK(model.score_table() == 13);
    model.handle(LauncherAction::back);
    model.handle(LauncherAction::down); // quit
    model.handle(LauncherAction::accept);
    CHECK(model.quit_requested());
}

TEST_CASE("initials entry supports keyboard normalization and gamepad editing") {
    InitialsEntry entry;
    entry.type('a');
    entry.type('B');
    entry.type('c');
    CHECK(entry.done());
    CHECK(entry.text() == "ABC");
    CHECK(epic::core::normalize_initials(entry.text()) == "ABC");
    entry.type('D'); // Already complete: input is bounded to three cells.
    CHECK(entry.text() == "ABC");

    InitialsEntry pad;
    pad.handle(LauncherAction::up); // A -> B
    pad.handle(LauncherAction::accept);
    pad.handle(LauncherAction::down); // A -> Z
    pad.handle(LauncherAction::accept);
    pad.handle(LauncherAction::up); // A -> B
    pad.handle(LauncherAction::start);
    CHECK(pad.done());
    CHECK(pad.text() == "BZB");
    CHECK(!pad.cancelled());

    InitialsEntry back;
    back.type('x');
    back.handle(LauncherAction::back);
    CHECK(back.position() == 0U);
    back.handle(LauncherAction::back);
    CHECK(back.cancelled());
    CHECK(back.text() == "XAA");
}

#ifdef EPIC_PLAY_HAS_SDL
TEST_CASE("launcher SDL key and gamepad mappings cover navigation accept back and start") {
    using epic::platform::LauncherAction;
    CHECK(epic::platform::launcher_action_for_key(SDLK_UP) == LauncherAction::up);
    CHECK(epic::platform::launcher_action_for_key(SDLK_DOWN) == LauncherAction::down);
    CHECK(epic::platform::launcher_action_for_key(SDLK_LEFT) == LauncherAction::left);
    CHECK(epic::platform::launcher_action_for_key(SDLK_RIGHT) == LauncherAction::right);
    CHECK(epic::platform::launcher_action_for_key(SDLK_RETURN) == LauncherAction::accept);
    CHECK(epic::platform::launcher_action_for_key(SDLK_ESCAPE) == LauncherAction::back);
    CHECK(!epic::platform::launcher_action_for_key(SDLK_a));
    CHECK(epic::platform::launcher_action_for_button(SDL_CONTROLLER_BUTTON_DPAD_UP) == LauncherAction::up);
    CHECK(epic::platform::launcher_action_for_button(SDL_CONTROLLER_BUTTON_DPAD_DOWN) == LauncherAction::down);
    CHECK(epic::platform::launcher_action_for_button(SDL_CONTROLLER_BUTTON_DPAD_LEFT) == LauncherAction::left);
    CHECK(epic::platform::launcher_action_for_button(SDL_CONTROLLER_BUTTON_DPAD_RIGHT) == LauncherAction::right);
    CHECK(epic::platform::launcher_action_for_button(SDL_CONTROLLER_BUTTON_A) == LauncherAction::accept);
    CHECK(epic::platform::launcher_action_for_button(SDL_CONTROLLER_BUTTON_B) == LauncherAction::back);
    CHECK(epic::platform::launcher_action_for_button(SDL_CONTROLLER_BUTTON_START) == LauncherAction::start);
    CHECK(!epic::platform::launcher_action_for_button(SDL_CONTROLLER_BUTTON_X));
}

namespace {

SDL_Event key_event(const SDL_Keycode sym, const SDL_Scancode place, const bool down = true, const bool repeat = false) {
    SDL_Event event{};
    event.type = down ? SDL_KEYDOWN : SDL_KEYUP;
    event.key.keysym.sym = sym;
    event.key.keysym.scancode = place;
    event.key.repeat = repeat ? 1 : 0;
    return event;
}

SDL_Event button_event(const SDL_GameControllerButton button, const bool down = true) {
    SDL_Event event{};
    event.type = down ? SDL_CONTROLLERBUTTONDOWN : SDL_CONTROLLERBUTTONUP;
    event.cbutton.button = static_cast<Uint8>(button);
    return event;
}

// The presses that the menu sees, one code per frame.
std::string pressed_codes(epic::platform::MenuKeys& keys) {
    std::string result;
    for (unsigned frame = 0; frame < 32; ++frame) {
        const auto before = keys.key();
        keys.next_frame();
        if (keys.key() != before && keys.key() < 0x80) {
            result += static_cast<char>(keys.key());
        }
    }
    return result;
}

} // namespace

TEST_CASE("S18 menu keys give PC keyboard codes, one per frame") {
    epic::platform::MenuKeys keys;
    CHECK(keys.key() == 0x80);
    keys.handle(key_event(SDLK_RETURN, SDL_SCANCODE_RETURN));
    keys.handle(key_event(SDLK_RETURN, SDL_SCANCODE_RETURN, true, true));
    keys.handle(key_event(SDLK_RETURN, SDL_SCANCODE_RETURN, false));
    keys.next_frame();
    CHECK(keys.key() == 0x1c); // Seen although it is already up.
    keys.next_frame();
    CHECK(keys.key() == 0x9c);
    keys.next_frame();
    CHECK(keys.key() == 0x9c);
    CHECK(keys.next_press()->character == 13 && keys.next_press()->scan_code == 0x1c && !keys.next_press());

    // A letter is the one written on the key: A of a French keyboard is at the place of Q.
    CHECK(epic::platform::pc_key_code(key_event(SDLK_a, SDL_SCANCODE_Q).key.keysym) == 0x1e);
    CHECK(epic::platform::pc_key_code(key_event(SDLK_m, SDL_SCANCODE_SEMICOLON).key.keysym) == 0x32);
    CHECK(epic::platform::pc_key_code(key_event(SDLK_F1, SDL_SCANCODE_F1).key.keysym) == 0x3b);
    CHECK(epic::platform::pc_key_code(key_event(SDLK_0, SDL_SCANCODE_0).key.keysym) == 0x0b);
    CHECK(epic::platform::pc_key_code(key_event(SDLK_LALT, SDL_SCANCODE_LALT).key.keysym) == 0);

    keys.handle(key_event(SDLK_DOWN, SDL_SCANCODE_DOWN));
    const auto arrow = keys.next_press();
    CHECK(arrow && arrow->character == 0 && arrow->scan_code == 0x50);
    keys.reset();
    keys.next_frame();
    CHECK(keys.key() == 0x80);

    keys.handle(button_event(SDL_CONTROLLER_BUTTON_B));
    keys.handle(button_event(SDL_CONTROLLER_BUTTON_B, false));
    CHECK(keys.next_press()->character == 27 && pressed_codes(keys) == "\x01");
}

TEST_CASE("S18 a controller chooses the initials letter by letter") {
    epic::platform::MenuKeys keys;
    const auto press = [&](const SDL_GameControllerButton button) {
        keys.handle(button_event(button));
        keys.handle(button_event(button, false));
        return pressed_codes(keys);
    };
    keys.typing_initials(true);
    CHECK(press(SDL_CONTROLLER_BUTTON_DPAD_UP) == "\x1e");       // A
    CHECK(press(SDL_CONTROLLER_BUTTON_DPAD_UP) == "\x0e\x30");  // B
    CHECK(press(SDL_CONTROLLER_BUTTON_DPAD_DOWN) == "\x0e\x1e");
    CHECK(press(SDL_CONTROLLER_BUTTON_A).empty());               // The next letter.
    CHECK(press(SDL_CONTROLLER_BUTTON_DPAD_DOWN) == "\x2c");     // Z
    CHECK(press(SDL_CONTROLLER_BUTTON_DPAD_RIGHT).empty());
    CHECK(press(SDL_CONTROLLER_BUTTON_DPAD_UP) == "\x1e");
    CHECK(press(SDL_CONTROLLER_BUTTON_B) == "\x0e");
    CHECK(press(SDL_CONTROLLER_BUTTON_DPAD_UP) == "\x1e");
    CHECK(press(SDL_CONTROLLER_BUTTON_A) == "\x1c"); // The third one ends.
    CHECK(press(SDL_CONTROLLER_BUTTON_B).empty());   // Nothing to rub out in the next name.
    keys.typing_initials(false);
    CHECK(press(SDL_CONTROLLER_BUTTON_DPAD_UP) == "\x48");
}
#endif

TEST_CASE("launcher project font frames are bounded and identifiable as custom") {
    InitialsEntry entry;
    entry.type('a');
    auto frame = epic::platform::make_launcher_initials_frame(entry, 1, 12345U);
    CHECK(frame.width == 640U && frame.height == 480U);
    CHECK(frame.pixels.size() == 640U * 480U);
    epic::platform::draw_launcher_text(frame, 0, 0, "test", 1);
    const epic::core::HighScoreEntry score{"ABC", 12345U, 1700000000U};
    const auto result = epic::platform::make_launcher_high_score_result_frame(1, score, 0U);
    CHECK(result.width == 640U && result.height == 480U);
    CHECK(result.pixels != frame.pixels);
    CHECK_THROWS(epic::platform::make_launcher_high_score_result_frame(1, score, 10U));
}
