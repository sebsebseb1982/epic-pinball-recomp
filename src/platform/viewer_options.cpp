#include "platform/viewer_options.h"

#include "game/table_rules.h"

#include "core/data_locator.h"
#include "core/persistence.h"
#include "game/scenario.h"
#include "platform/framebuffer.h"

#include <charconv>
#include <set>
#include <stdexcept>
#include <string_view>
#include <system_error>

namespace epic::platform {
namespace {

std::string take_value(int& index, const int argc, char* argv[], const std::string_view option) {
    if (index + 1 >= argc) {
        throw std::invalid_argument("Missing value after " + std::string(option));
    }
    std::string value(argv[++index]);
    if (value.empty()) {
        throw std::invalid_argument("Empty value after " + std::string(option));
    }
    return value;
}

template <typename Integer>
Integer parse_integer(const std::string& value, const std::string_view option) {
    Integer result{};
    const auto* begin = value.data();
    const auto* end = begin + value.size();
    const auto parsed = std::from_chars(begin, end, result);
    if (parsed.ec != std::errc{} || parsed.ptr != end) {
        throw std::invalid_argument("Invalid integer for " + std::string(option) + ": " + value);
    }
    return result;
}

std::filesystem::path normalized_absolute(const std::filesystem::path& path) {
    std::error_code error;
    auto absolute = std::filesystem::absolute(path, error);
    if (error) {
        throw std::runtime_error("Cannot resolve path: " + path.string());
    }
    auto canonical = std::filesystem::weakly_canonical(absolute, error);
    if (error) {
        return absolute.lexically_normal();
    }
    return canonical;
}

bool component_equal(const std::filesystem::path& left, const std::filesystem::path& right) {
#ifdef _WIN32
    return core::ascii_lower(left.string()) == core::ascii_lower(right.string());
#else
    return left == right;
#endif
}

bool path_is_within(const std::filesystem::path& directory, const std::filesystem::path& path) {
    const auto parent = normalized_absolute(directory);
    const auto child = normalized_absolute(path);
    auto parent_part = parent.begin();
    auto child_part = child.begin();
    for (; parent_part != parent.end(); ++parent_part, ++child_part) {
        if (child_part == child.end() || !component_equal(*parent_part, *child_part)) {
            return false;
        }
    }
    return true;
}

} // namespace

void check_game_table(const int table) {
    if (!game::game_rules_available(table)) {
        throw std::invalid_argument("--game is refused for EP" + std::to_string(table) +
                                    ": the rules of this table are not written yet");
    }
}

ViewerOptions parse_viewer_arguments(const int argc, char* argv[]) {
    ViewerOptions result;
    std::set<std::string> seen;
    std::int64_t frame_value = 0;
    bool camera_y_explicit = false;
    bool players_explicit = false;
    bool rules_explicit = false;
    bool intro_explicit = false;
    const auto once = [&seen](const std::string_view option) {
        if (!seen.emplace(option).second) {
            throw std::invalid_argument("Duplicate argument: " + std::string(option));
        }
    };

    for (int index = 1; index < argc; ++index) {
        const std::string_view argument(argv[index]);
        if (argument == "--help") {
            once(argument);
            result.help = true;
        } else if (argument == "--version") {
            once(argument);
            result.version = true;
        } else if (argument == "--viewer") {
            once(argument);
            result.viewer = true;
        } else if (argument == "--launcher") {
            once(argument);
            result.launcher = true;
        } else if (argument == "--menu") {
            once(argument);
            result.menu = true;
        } else if (argument == "--play") {
            once(argument);
            result.play = true;
        } else if (argument == "--game") {
            once(argument);
            result.game = true;
        } else if (argument == "--no-presentation") {
            once(argument);
            result.presentation_enabled = false;
            result.presentation_explicit = true;
        } else if (argument == "--flipper-lane-rotation") {
            once(argument);
            result.flipper_lane_rotation = true;
        } else if (argument == "--legacy-dmd") {
            once(argument);
            result.strict_dmd = false;
        } else if (argument == "--legacy-ball-cycle") {
            once(argument);
            result.legacy_ball_cycle = true;
        } else if (argument == "--players") {
            once(argument);
            const auto value = take_value(index, argc, argv, argument);
            result.players = parse_integer<unsigned>(value, argument);
            if (result.players == 0 || result.players > 4) {
                throw std::invalid_argument("--players requires an integer in 1..4");
            }
            players_explicit = true;
        } else if (argument == "--balls") {
            once(argument);
            result.balls = parse_integer<unsigned>(take_value(index, argc, argv, argument), argument);
            if (result.balls == 0 || result.balls > 9) {
                throw std::invalid_argument("--balls requires an integer in 1..9");
            }
            rules_explicit = true;
        } else if (argument == "--gravity") {
            once(argument);
            result.gravity = parse_integer<int>(take_value(index, argc, argv, argument), argument);
            if (result.gravity < -1 || result.gravity > 1) {
                throw std::invalid_argument("--gravity requires -1, 0 or 1");
            }
            rules_explicit = true;
        } else if (argument == "--demo") {
            once(argument);
            result.demo = true;
            rules_explicit = true;
        } else if (argument == "--intro" || argument == "--no-intro") {
            once("intro");
            result.intro = argument == "--intro";
            rules_explicit = rules_explicit || *result.intro;
            intro_explicit = true;
        } else if (argument == "--window") {
            once(argument);
            result.window = true;
        } else if (argument == "--mute" || argument == "--no-audio") {
            once("audio-disable");
            result.audio_enabled = false;
            result.sfx_enabled = false;
            result.music_enabled = false;
            result.audio_explicit = true;
            result.music_explicit = true;
        } else if (argument == "--no-music") {
            once(argument);
            result.music_enabled = false;
            result.music_explicit = true;
        } else if (argument == "--offline") {
            once(argument);
            result.offline = true;
        } else if (argument == "--fullscreen") {
            once(argument);
            result.fullscreen = true;
            result.fullscreen_explicit = true;
        } else if (argument == "--smoke-test") {
            once(argument);
            result.smoke_test = true;
        } else if (argument == "--headless") {
            once(argument);
            result.headless = true;
        } else if (argument == "--full") {
            once(argument);
            result.full = true;
        } else if (argument == "--data") {
            once(argument);
            result.data = take_value(index, argc, argv, argument);
            result.data_explicit = true;
        } else if (argument == "--saves") {
            once(argument);
            result.saves = take_value(index, argc, argv, argument);
            result.saves_explicit = true;
        } else if (argument == "--scenario") {
            once(argument);
            result.scenario = take_value(index, argc, argv, argument);
        } else if (argument == "--trace") {
            once(argument);
            result.trace = take_value(index, argc, argv, argument);
        } else if (argument == "--snapshot") {
            once(argument);
            result.snapshot = take_value(index, argc, argv, argument);
        } else if (argument == "--wav") {
            once(argument);
            result.wav = take_value(index, argc, argv, argument);
        } else if (argument == "--table") {
            once(argument);
            const auto value = take_value(index, argc, argv, argument);
            result.table = parse_integer<int>(value, argument);
            if (result.table < 1 || result.table > 13) {
                throw std::invalid_argument("--table requires an integer in 1..13");
            }
            result.table_explicit = true;
        } else if (argument == "--camera-y") {
            once(argument);
            const auto value = take_value(index, argc, argv, argument);
            result.camera_y = parse_integer<int>(value, argument);
            camera_y_explicit = true;
        } else if (argument == "--frames") {
            once(argument);
            const auto value = take_value(index, argc, argv, argument);
            frame_value = parse_integer<std::int64_t>(value, argument);
            result.frames_explicit = true;
        } else if (argument == "--scale") {
            once(argument);
            const auto value = take_value(index, argc, argv, argument);
            result.scale = parse_integer<unsigned>(value, argument);
            result.scale_explicit = true;
            if (result.scale == 0 || result.scale > maximum_output_scale) {
                throw std::invalid_argument("--scale requires an integer in 1..4");
            }
        } else {
            throw std::invalid_argument("Unknown argument: " + std::string(argument));
        }
    }

    if (result.help || result.version) {
        return result;
    }
    // Without a mode the program is the original game: its menu, on data/ unless --data is
    // given. This is what the PortMaster script starts.
    if (!result.play && !result.game && !result.viewer && !result.launcher && !result.headless &&
        (!result.smoke_test || result.saves_explicit) && !result.table_explicit && !camera_y_explicit &&
        !result.full && result.scenario.empty() && result.trace.empty() && result.snapshot.empty() &&
        result.wav.empty() && !players_explicit && !rules_explicit && !result.window) {
        result.menu = true;
    }
    const unsigned mode_count = static_cast<unsigned>(result.play) + static_cast<unsigned>(result.game) +
                                static_cast<unsigned>(result.viewer) + static_cast<unsigned>(result.menu) +
                                static_cast<unsigned>(result.launcher);
    if (mode_count > 1) {
        throw std::invalid_argument("--menu, --play, --game, --viewer and --launcher are different modes and cannot be combined");
    }
    if (!result.presentation_enabled && !result.game && !result.launcher) {
        throw std::invalid_argument("--no-presentation is valid only with --game or --launcher");
    }
    if (result.flipper_lane_rotation && !result.game) {
        throw std::invalid_argument("--flipper-lane-rotation is valid only with --game");
    }
    if (!result.strict_dmd && !result.game) {
        throw std::invalid_argument("--legacy-dmd is valid only with --game");
    }
    if (result.legacy_ball_cycle && !result.game) {
        throw std::invalid_argument("--legacy-ball-cycle is valid only with --game");
    }
    if (players_explicit && !result.game) {
        throw std::invalid_argument("--players is valid only with --game");
    }
    if (rules_explicit && !(result.game && result.original_ball_cycle())) {
        throw std::invalid_argument("--balls, --gravity, --demo and --intro require --game without --legacy-ball-cycle, "
                                    "--legacy-dmd or --no-presentation");
    }
    if (intro_explicit && !result.game) {
        throw std::invalid_argument("--intro and --no-intro are valid only with --game");
    }
    if (result.window && (!result.game || result.snapshot.empty() || !result.original_ball_cycle())) {
        throw std::invalid_argument("--window requires --game --snapshot without --legacy-ball-cycle, "
                                    "--legacy-dmd or --no-presentation");
    }
    if (result.demo && result.players > 1) {
        throw std::invalid_argument("--demo has one player");
    }
    if (result.players > 1 && !result.original_ball_cycle()) {
        throw std::invalid_argument("--players above 1 cannot be combined with --legacy-ball-cycle, "
                                    "--legacy-dmd or --no-presentation");
    }
    if (result.launcher) {
        if (!result.data_explicit) {
            throw std::invalid_argument("--launcher requires explicit --data DIR so the 13 native previews can be read");
        }
        if (result.headless || camera_y_explicit || result.full || !result.scenario.empty() ||
            !result.trace.empty() || !result.snapshot.empty() || !result.wav.empty()) {
            throw std::invalid_argument("--launcher is windowed and does not accept headless/camera/scenario/output options");
        }
    }
    if (result.menu && (result.headless || result.table_explicit || camera_y_explicit || result.full ||
                        !result.scenario.empty() || !result.trace.empty() || !result.snapshot.empty() ||
                        !result.wav.empty())) {
        throw std::invalid_argument("--menu is windowed and does not accept table/headless/camera/scenario/output options");
    }
    const bool game_scripted = result.game_scripted();
    if (!result.play && !result.game &&
        (!result.scenario.empty() || !result.trace.empty() || !result.wav.empty())) {
        throw std::invalid_argument("--scenario, --trace and --wav require --play --headless or --game");
    }
    if (!result.wav.empty() && !result.audio_enabled) {
        throw std::invalid_argument("--wav cannot be combined with --mute/--no-audio");
    }
    if (!result.wav.empty() && core::ascii_lower(result.wav.extension().string()) != ".wav") {
        throw std::invalid_argument("--wav requires a .wav filename");
    }
    if (result.play || result.game) {
        if (!result.data_explicit || !result.table_explicit) {
            throw std::invalid_argument(result.game
                                            ? "--game requires explicit --data DIR and --table N"
                                            : "--play requires explicit --data DIR and --table 1, 2 or 13");
        }
        if (result.game) {
            check_game_table(result.table);
            if (result.table != 1 && (!result.original_ball_cycle() || result.flipper_lane_rotation)) {
                throw std::invalid_argument("--legacy-ball-cycle, --legacy-dmd, --no-presentation and "
                                            "--flipper-lane-rotation exist for EP1 only");
            }
        }
        if (result.play && result.table != 1 && result.table != 2 && result.table != 13) {
            throw std::invalid_argument(
                "--play supports EP1/EP2 and limited EP13; EP7 is headless-only and EP3..EP6/EP8..EP12 are data_only");
        }
        if (camera_y_explicit || result.full) {
            throw std::invalid_argument("--camera-y and --full are viewer-only in play/game mode");
        }
        if (result.saves_explicit && (result.headless || game_scripted)) {
            throw std::invalid_argument("--saves is for windowed play/game/launcher; scripted outputs remain persistence-free");
        }
        if (result.headless && result.fullscreen) {
            throw std::invalid_argument("--fullscreen cannot be used with play/game --headless");
        }
        if (result.headless && result.smoke_test) {
            throw std::invalid_argument("--smoke-test and --headless cannot be combined with play/game");
        }
        if ((result.headless || game_scripted) && result.scale != 1) {
            throw std::invalid_argument("--scale above 1 is not valid for headless play/game snapshots");
        }
    }

    const bool scripted_play = result.play && result.headless;
    const bool scripted = scripted_play || game_scripted;
    if (result.frames_explicit) {
        if (scripted) {
            if (frame_value < 0 || frame_value > game::maximum_scenario_frames) {
                throw std::invalid_argument("--frames requires an integer in 0..1000000");
            }
        } else if (frame_value < 1 || frame_value > 10000) {
            throw std::invalid_argument("--frames requires an integer in 1..10000");
        }
        result.frames = static_cast<std::uint32_t>(frame_value);
    }

    if (!result.play && !result.game && !result.viewer && !result.menu && !result.launcher && !result.smoke_test && !result.headless) {
        throw std::invalid_argument("No mode selected; use --menu, --launcher, --viewer, --play, --game, --smoke-test or --headless");
    }
    if (scripted_play && !result.frames_explicit) {
        throw std::invalid_argument("--play --headless requires --frames N (0..1000000)");
    }
    if (game_scripted && !result.frames_explicit && result.scenario.empty()) {
        throw std::invalid_argument("--game headless requires --frames N or a scenario containing frames");
    }
    if ((result.play || result.game) && result.smoke_test && !result.headless && !result.frames_explicit) {
        throw std::invalid_argument("play/game --smoke-test requires --frames N (1..10000)");
    }
    if (!result.play && !result.game && (result.smoke_test || result.headless) && !result.frames_explicit) {
        throw std::invalid_argument("--smoke-test and --headless require --frames N");
    }
    if (result.frames_explicit && !result.smoke_test && !result.headless && !game_scripted) {
        throw std::invalid_argument("--frames is only valid with --smoke-test, --headless or scripted --game");
    }
    if (result.play && !result.headless &&
        (!result.scenario.empty() || !result.trace.empty() || !result.snapshot.empty() ||
         !result.wav.empty())) {
        throw std::invalid_argument("--scenario, --trace, --snapshot and --wav require --play --headless");
    }
    if (!result.snapshot.empty()) {
        if (!result.headless && !game_scripted) {
            throw std::invalid_argument("--snapshot requires --headless or scripted --game");
        }
        if (!result.play && !result.game &&
            core::ascii_lower(result.snapshot.extension().string()) != ".bmp") {
            throw std::invalid_argument("--snapshot requires a .bmp filename");
        }
        ensure_snapshot_outside_data(result);
    }
    if (result.play || result.game) {
        ensure_play_outputs_outside_data(result);
    }
    if (result.saves_explicit && (result.data_explicit || result.menu)) {
        core::ensure_persistence_outside_data(result.saves, result.data);
    }
    return result;
}

game::GameOptions ViewerOptions::game_options() const {
    game::GameOptions result;
    result.players = players;
    result.balls = balls;
    result.gravity = gravity;
    result.demo = demo;
    result.returns_to_menu = return_to_menu;
    result.intro = intro.value_or(game && original_ball_cycle() && !smoke_test && !game_scripted());
    result.sound = sfx_enabled || !audio_enabled;
    result.music = music_enabled || !audio_enabled;
    result.music_available = audio_enabled;
    return result;
}

std::string viewer_help() {
    return
        "epic-pinball RECOMP WIP - the original menu and its thirteen tables, custom launcher, static viewer, physics sandboxes\n\n"
        "Usage:\n"
        "  epic-pinball [--menu] [--data DIR] [--saves DIR] [--fullscreen] [--scale N]\n"
        "               [--mute | --no-audio] [--no-music] [--offline]   (the original's menu)\n"
        "  epic-pinball --data DIR --launcher [--table N] [--saves DIR] [--fullscreen] [--scale N]\n"
        "  epic-pinball --data DIR --viewer [--table N] [--fullscreen] [--scale N]\n"
        "  epic-pinball --data DIR --viewer --headless --frames N [--table N]\n"
        "               [--snapshot FILE.bmp] [--full | --camera-y N] [--scale N]\n"
        "  epic-pinball --smoke-test --frames N [--data DIR --table N]\n"
        "  epic-pinball --data DIR --table 1|2|13 --play [--fullscreen] [--scale N]\n"
        "  epic-pinball --data DIR --table 1|2|13 --play --headless [--scenario FILE]\n"
        "               --frames N [--trace FILE.jsonl] [--snapshot FILE.bmp] [--wav FILE.wav]\n"
        "  epic-pinball --data DIR --table 1 --game [--no-presentation | --legacy-dmd]\n"
        "               [--legacy-ball-cycle] [--flipper-lane-rotation] [--players N]\n"
        "               [--balls N] [--gravity N] [--demo] [--intro | --no-intro]\n"
        "               [--fullscreen] [--scale N]\n"
        "  epic-pinball --data DIR --table 1 --game [--headless] [--scenario FILE]\n"
        "               [--frames N] [--trace FILE.jsonl] [--snapshot FILE.bmp] [--wav FILE.wav]\n"
        "               [--mute | --no-audio] [--no-music]\n"
        "  epic-pinball --data DIR --table 1 --game --smoke-test --frames N\n"
        "  epic-pinball --data DIR --menu|--launcher --smoke-test --frames N [--saves DIR]\n"
        "  epic-pinball --version\n"
        "  epic-pinball --help\n\n"
        "Options:\n"
        "  --data DIR       Read EPn.EXE, EPn.DAT and IDn.DAT from DIR (default: data).\n"
        "  --table N        Select table 1..13 and start in table view.\n"
        "  --viewer         Run the real-data viewer (windowed unless --headless).\n"
        "  --menu           Run the original's menu, read from PINBALL.EXE and INTRO.PIN: titles,\n"
        "                   table list, table pages, rules, options, high scores and help. This is\n"
        "                   the default without another mode. The tables' options, volumes and high\n"
        "                   scores are kept as config.pin and hiscore.pin in the --saves directory;\n"
        "                   the first time they are copied from --data, which is never written.\n"
        "  --offline        Never look for updates. Otherwise a release asks once, in its main\n"
        "                   menu, whether it may ask GitHub for a newer one at each start.\n"
        "  --launcher       Run the custom M5a port launcher with 13 native names/previews,\n"
        "                   mode selection, options, persistent high scores and quit.\n"
        "                   This is NOT a reconstruction of the original PINBALL.EXE menu.\n"
        "  --play           Run EP1/EP2/EP13 PHYSICS SANDBOX/WIP - NO TABLE RULES.\n"
        "                   EP1=ep1_validated legacy scope; EP2=sandbox_validated\n"
        "                   bounded subset; EP13=sandbox_validated validated_table=13\n"
        "                   with only gravity slots 0..2/terms/decay, plunger, collision\n"
        "                   y/drain/serve and two-row outlines. EP7=M2f headless flat-wall only;\n"
        "                   EP3..EP6/EP8..EP12=data_only/refused.\n"
        "  --game           Run the EP1 M3a/M3b/M3c/M3d/M3e/M3f/M3h/M3i/M3j/M3k PARTIAL rules slice with sensor scan, F0/F1\n"
        "                   ramps, F2/F3/F4 base drop targets, selected scoring, handler lamps\n"
        "                   and dot-matrix messages.\n"
        "                   EP1 to EP13 all have their own rules.\n"
        "                   Scenario/trace/snapshot options imply scripted headless mode.\n"
        "                   --frames may be omitted when the scenario contains frames.\n"
        "  --no-presentation  Retain the M3a compatibility path: no lamp/DMD state or rendering;\n"
        "                   trace and 320x400/320x240 BMP bytes remain the M3a goldens.\n"
        "  --flipper-lane-rotation\n"
        "                   Rotate the FA top-lane lamps on a new flipper press. The default game\n"
        "                   already does, as the original; this only adds it to the --legacy-* and\n"
        "                   --no-presentation modes. Valid only with --game.\n"
        "  --legacy-dmd     Replace the default EP1 dot-matrix kernel (message effects 1, 3, 8,\n"
        "                   9 and 11, F5 test-hole hint, awards and jackpot) by the earlier static\n"
        "                   approximation. Kept to reproduce pre-S4c traces and snapshots.\n"
        "                   The kernel is checked against static analysis only, never against\n"
        "                   the original running.\n"
        "  --legacy-ball-cycle\n"
        "                   Serve the next ball at once, without the bonus screen, TRY AGAIN, the\n"
        "                   random skill lane, PRESS ENTER or lane rotation. Kept for pre-S5c output;\n"
        "                   --legacy-dmd and --no-presentation already imply it.\n"
        "  --players N      One to four players taking turns, each with their own score, lamps and\n"
        "                   objectives (default 1). Valid only with --game; not available in the\n"
        "                   --legacy-* and --no-presentation modes.\n"
        "  --balls N        Balls per player, 1..9 (default 3), as the original's options menu.\n"
        "  --gravity N      -1, 0 or 1 added to the table's gravity, likewise.\n"
        "  --demo           The table plays by itself until a key is pressed, as in the original.\n"
        "  --intro          Fade in and scroll down the table before the game. A windowed game does\n"
        "                   it unless --no-intro is given; scripted ones only do it on request.\n"
        "  --fullscreen     Start windowed mode in desktop fullscreen.\n"
        "  --saves DIR      Read/write versioned settings.json and highscores.json in DIR.\n"
        "                   Default: %APPDATA%/epic-pinball on Windows or\n"
        "                   ~/.local/share/epic-pinball on Unix. Never writes inside --data.\n"
        "                   PortMaster can pass its conf/ directory explicitly.\n"
        "                   Used by the launcher and interactive EP1; other windowed\n"
        "                   modes opt in with --saves. No high-score submission occurs\n"
        "                   in scripted/headless modes; play/game refuse that combination.\n"
        "  --version        Print the viewer version and exit.\n"
        "  --help           Print this help and exit.\n"
        "  --smoke-test     Present N frames and exit. Without real-data options, uses\n"
        "                   a synthetic framebuffer and needs no original files.\n"
        "                   --launcher always requires --data and presents its custom menu.\n"
        "  --headless       Run without creating a window or initializing SDL.\n"
        "  --scenario FILE  Parse the same bounded JSON scenario as epic-physics.\n"
        "  --trace FILE     Write the same deterministic JSONL steps as epic-physics.\n"
        "  --frames N       Viewer/smoke: 1..10000. Play/game headless: 0..1000000.\n"
        "  --snapshot FILE  Write a bounded 24-bit BMP after headless rendering.\n"
        "                   The output must be outside --data and must not exist in data/.\n"
        "  --window         With --game --snapshot: the 320x240 game window instead of the full table.\n"
        "  --wav FILE       Render deterministic 48 kHz stereo PCM16 SFX offline. Game mode\n"
        "                   implies scripted headless and includes table PSM music by default;\n"
        "                   play requires --headless and remains silent without an explicit request.\n"
        "  --mute           Disable all SFX/music device/output; --no-audio is an alias. No --wav.\n"
        "  --no-music       Exclude PSM music from real-time device and offline WAV output;\n"
        "                   SFX and all other bytes remain (M4a WAV hash is preserved).\n"
        "  --full           Capture/show the full 320x400 table instead of 320x240 camera.\n"
        "  --camera-y N     Initial camera row; clamped to 0..160 (default: 0).\n"
        "  --scale N        Viewer output/play initial-window scale in 1..4 (default: 1).\n"
        "                   Play/game headless accepts only 1 to preserve snapshot parity.\n\n"
        "Without --table, the real viewer starts in the 13-table selector. --table starts\n"
        "directly in table view. Headless mode can also be used without --viewer.\n\n"
        "MENU keys: arrows and Enter, Escape to go back, F1 or Space as in the original; type the\n"
        "initials of a high score, Enter ends. Controller: D-pad, A or Start = Enter, B or Back =\n"
        "Escape, shoulders = page up/down; for initials Up/Down choose a letter, A the next one,\n"
        "B rubs out, Start ends. A finished game returns to the menu.\n\n"
        "LAUNCHER keys: arrows/D-pad select; Enter/A accepts; Escape/B goes back or quits\n"
        "at the root; Start accepts/launches. Options include fullscreen, scale 1..4,\n"
        "music/SFX switches, bounded volumes, interpolation and presentation. High scores\n"
        "use only the port's versioned highscores.json; HISCORE.PIN import is NOT done.\n\n"
        "Viewer keys: arrows select/move camera; Enter opens; Escape returns to selector\n"
        "or quits there; Tab/F7 toggles full table; O toggles raw playfield/overlays-only;\n"
        "F11 toggles fullscreen. Standard game-controller D-pad, A and B are supported.\n\n"
        "PLAY/GAME keys: Left Shift/Left and Right Shift/Right are flippers; either Ctrl\n"
        "is plunger; Space is plunger in the lane and nudge elsewhere; Z/comma = nudge A;\n"
        "/ = nudge B; Up/Down = look around while the ball waits; R = reset/new game;\n"
        "Tab/F7 = full table; Enter or left stick = hide/show the score panel; M = music;\n"
        "S = sounds; T = ball tracking speed, then S)low F)ast I)nstant;\n"
        "F11 = fullscreen. Controller: shoulders = flippers, A = plunger, X/Y = nudge,\n"
        "D-pad Up/Down = camera. --play Escape/Start opens the EP1/EP2/EP13 selector.\n"
        "--game: P or controller Back = pause, any key resumes; Escape, Q or Start asks\n"
        "QUIT? [Y/N]: Y or A leaves (to a launcher parent if any), N or B goes on, B on the\n"
        "keyboard adds a ball as in the original. After game over, or without the original\n"
        "ball cycle, Escape/Start leaves at once.\n"
        "Space starts a new game after game over. Focus loss clears input. A qualifying interactive EP1 score\n"
        "opens the custom initials prompt: A-Z types, arrows/D-pad edit, Enter/A/Start\n"
        "accepts, Escape cancels; the saved rank is shown before continuing.\n\n"
        "Play/game uses a bounded 59.94 Hz accumulator (maximum 0.1 s catch-up), holds\n"
        "each FrameInput for all 3 steps, and calls ClassicPhysics::run_frame(). Physics-only\n"
        "and --no-presentation images retain the CURRENT COLLISION BUFFER plus flipper/ball\n"
        "sprites and 320x400 full/320x240 camera snapshots. Default M3b instead keeps partial\n"
        "classic VRAM with opaque handler lamp A/B records, current flippers and fresh balls,\n"
        "adds window dots and appends a 20-row EP1 strip with 12x17 big digits: 320x420 full.\n"
        "The game window itself is the original's: 221 table rows over 19 rows of panel.\n"
        "Headless traces and unscaled snapshots use the same path as epic-physics. Outputs\n"
        "inside --data are refused. --wav uses the same diagnostic events without consuming\n"
        "or altering them: 48 kHz stereo PCM16, exact integer 2997/50 event/tick timing,\n"
        "four SFX voices, and additive PSM/libopenmpt music for --game by default, both\n"
        "offline and through the real-time SDL device. --play never requests automatic music.\n"
        "--no-music selects the byte-identical M4a SFX-only WAV path. Real-time SFX starts\n"
        "have callback-block granularity; music pause/resume/stop/start uses the SPSC queue.\n"
        "Pan, master/SFX/music gains and clipping are estimates, not measured fidelity.\n\n"
        "PHYSICS SANDBOX/WIP - NO TABLE RULES: no sensor dispatch (including EP2\n"
        "sensors.sprite_mask and EP13 sensors.lockout_per_ball), scoring, lamps,\n"
        "messages, audio or table modes. EP2's sandbox_validated label covers only its\n"
        "documented serve/plunger/drain-transfer/kicker subset. EP13's validated_table=13\n"
        "label covers only gravity slots 0..2 with bounded auxiliary add/sub terms and\n"
        "once-per-frame wrapping extra decay, step-20/max-800 jae plunger, collision\n"
        "y=381, drain y=399 with standard five-slot serve, and two-row flipper outlines.\n"
        "EP13 side/top/upper-kick/kick-override branches are statically unreachable and\n"
        "remain limitations, NOT dynamically validated. EP7 is headless M2f only; EP3..EP6 and\n"
        "EP8..EP12 remain data_only/refused interactively.\n\n"
        "EP1 GAME M3A/M3B/M3C/M3D/M3E/M3F/M3H/M3I/M3J/M3K/WIP - PARTIAL, NOT COMPLETE OR FAITHFUL EP1: the 15x14 scan uses\n"
        "occlusion LUTs, lockout/event cooldown, tilt filtering and always-FE=0xFE.\n"
        "Implemented semantics: F0/F1 ramp layer/writeback/extra-gravity; FC/FD/FE\n"
        "debounce/one-way gates; kicker pop bumper=10,000 initially and slingshot=5,000;\n"
        "F6 centre=500,000 per power level and 10,000,000 at level-ten reset; F6 entry also records\n"
        "req_database|4 and bonus_power_ups, the latter reset only on the tilted ball-end path;\n"
        "F8 left=\n"
        "millions_count*1,000,000 (count capped at 9); FA new lane=50,000, completed set=\n"
        "2,000,000 plus the lane award, and the documented increasing skill_value award.\n"
        "At multiplier 5, another completed set keeps score/lamps but emits no additional 1605 message.\n"
        "M3f flipper_lane_change (default since S5d) rotates top_lanes left on a new press, re-lights skill_lane\n"
        "with state 3, and clears its latch only when both flippers are released.\n"
        "M3h/M3i right sink (F6 x>=220/F7): ordinary path for kicker_lit!=1 and gated L25ae for ==1,\n"
        "objective bits/counters, 80-frame\n"
        "hold/eject, timer-75 +50,000 and toggle/gate messages 1537/1561/1583. Third and later\n"
        "entries write lamp61=2, gate0.open=1 and the exact 24 gate pixels to 0x01 before timer\n"
        "80/lamp 54; gate state persists across ordinary balls. Exactly kicker_lit==1 requires\n"
        "number_text/effect 9; other values take the ordinary path. Missing support is refused before\n"
        "mutation. M3j F8 left kickback writes vx=0/vy=-300, lamps 59/61, five-frame flash, sound 3,\n"
        "lockout 15, gate0=1/pixels 0x01 and gate_timer=120. The frame hook closes at zero with sink\n"
        "reset, lamp 61=1, gate0=0 and pixels 0xEB. M3k FB mode 0 records kicker_lit/req_ai2/\n"
        "bonus_left_lanes, lamp 7=3, sweep 13/10 at 16000, message 910 and lockout 15 without score.\n"
        "With number_text/effect 9 available, right-sink kicker_lit=1 adds 30000 to bumper_value,\n"
        "writes decimal digits and animates effect 9 (movement 100..180, sound 14 at 105, expiry 181)\n"
        "without direct score. Missing support or no-presentation requests with\n"
        "kicker_lit==1 are refused before mutation.\n"
        "F2/F3/F4 base bank: 10,000 per incomplete target and 1,000,000 per completed bank.\n"
        "F9 ramps: the right one links the computer, then the left one installs basic IO, AI, AI2\n"
        "and the database and activates the android as req_basic_io/req_ai/req_ai2/req_database/\n"
        "req_activate fill up. Modes 4 (virus, right ramp 15000000) and 3 (super jackpot, left ramp\n"
        "100000000) run on the same clock. A drained ball is served again after six frames: the\n"
        "original bonus screen is then paid once per multiplier step, or TRY AGAIN replays a ball\n"
        "that scored nothing. After three balls each, PRESS ENTER waits up to 251 frames for\n"
        "Enter or a fresh plunger press, then GAME OVER and the SCORES list wait for any control.\n"
        "Space, the plunger, Enter or R then starts a new game. The right hole starts the two- and three-ball multiballs of physical levels\n"
        "3/5 and 7 with their 30-second clock: FB then scores 15000000, F5 60000000 (not with\n"
        "--legacy-dmd). There is NO original HISCORE.PIN import. Interactive EP1 can save a new\n"
        "top-10 score through the custom three-letter M5a prompt; play/viewer/headless never submit\n"
        "scores. Other message effects and other F8 branches remain\n"
        "unimplemented.\n\n"
        "M3b/M3c/M3h/M3i/M3j/M3k lamps: three visits/frame, pending 1/2 draws first, then the phase/order table\n"
        "read from EP1.EXE; states 0..6, lampSprites 0/1/2 and exact handler lamp_writes are traced.\n"
        "Only handler ops are assigned: kicker 0/1/50/51 plus lamp_flash, FB/kicker 7, FA 2..5,\n"
        "F6-centre 32..41/53, right-sink 54/55/61, F8-left 53/57/58/59/60+kickback flash, and base drop targets 26..31. Other slots keep their\n"
        "EXE-baked raw state and are never assigned a new semantic meaning. Opaque A/B records use\n"
        "actual draw order; a zero record resets to the playfield and restores remaining lamps/current\n"
        "flippers before balls.\n\n"
        "Rendered M3b messages (DS,AX,DI): 1076,0001,1600; 1605,0101,3200; 1513 and 1522,0101,640;\n"
        "1192,0001,640 and 910,0001,3840. Right-sink 1537/1561/1583,0003,3200 messages are diagnostic\n"
        "only: AL=3 is explicitly unsupported and preserves the previous message/serial. Kicker\n"
        "2455,0009,320 uses the native effect-9 counter/dot animation and sound 14 at counter 105.\n"
        "Rendered bytes, number buffers and patched digits are read live from the user's EXE/DS.\n"
        "Font5/font8 dots use 11/16-pixel advances and 2-pixel rows. Centring scans at most 31 bytes\n"
        "and accepts at most 30 (width limits also apply); lowercase folds and unknown bytes are blank\n"
        "with advance. AH=2/5, missing fonts and unsupported effects are rejected explicitly. AL=1\n"
        "static dots/timeout and the decoded AL=9 movement are present; other effects remain absent.\n"
        "EP1 SFX follow the original's one-sound queue, live rate and rate sweeps. Trace audio\n"
        "records are the handlers' requests, not the sounds that finally play.\n"
        "M4b2 adds serialized real-time PSM transport and additive mixing beside deterministic\n"
        "offline PSM. Dummy callbacks are not a listening test, hard-real-time proof, or claim\n"
        "of original audio fidelity. The appended 20-row strip is a WIP\n"
        "composition, not a claim of original split-screen fidelity.\n"
        "Trace sandbox/format labels M3A/M3B are versioned compatibility IDs; M3c/M3d/M3e/M3f/M3h/M3i/M3j/M3k reuse them.\n"
        "--no-presentation disables these additive fields and retains M3a bytes. Kicker_lit=1 is\n"
        "refused there because number_text/effect 9 is unavailable.\n"
        "Static scenarios/goldens are invariants, not comparisons with original execution.\n"
        "Original executables are never run and data/ is unchanged.\n";
}

void ensure_snapshot_outside_data(const ViewerOptions& options) {
    if (!options.snapshot.empty() && path_is_within(options.data, options.snapshot)) {
        throw std::invalid_argument("Snapshot must be outside the --data directory");
    }
}

void ensure_play_outputs_outside_data(const ViewerOptions& options) {
    if (!options.trace.empty() && path_is_within(options.data, options.trace)) {
        throw std::invalid_argument("Trace must be outside the --data directory");
    }
    if (!options.snapshot.empty() && path_is_within(options.data, options.snapshot)) {
        throw std::invalid_argument("Snapshot must be outside the --data directory");
    }
    if (!options.wav.empty() && path_is_within(options.data, options.wav)) {
        throw std::invalid_argument("WAV must be outside the --data directory");
    }
    const auto same_file = [](const std::filesystem::path& left, const std::filesystem::path& right) {
        const auto a = normalized_absolute(left);
        const auto b = normalized_absolute(right);
        return path_is_within(a, b) && path_is_within(b, a);
    };
    if (!options.trace.empty() && !options.snapshot.empty() &&
        same_file(options.trace, options.snapshot)) {
        throw std::invalid_argument("--trace and --snapshot must be different files");
    }
    if (!options.trace.empty() && !options.wav.empty() && same_file(options.trace, options.wav)) {
        throw std::invalid_argument("--trace and --wav must be different files");
    }
    if (!options.snapshot.empty() && !options.wav.empty() && same_file(options.snapshot, options.wav)) {
        throw std::invalid_argument("--snapshot and --wav must be different files");
    }
}

} // namespace epic::platform
