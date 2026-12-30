#pragma once

#include "game/rules.h"

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>

namespace epic::platform {

struct ViewerOptions {
    std::filesystem::path data = "data";
    std::filesystem::path saves;
    std::filesystem::path scenario;
    std::filesystem::path trace;
    std::filesystem::path snapshot;
    std::filesystem::path wav;
    int table = 1;
    int camera_y = 0;
    std::uint32_t frames = 0;
    unsigned scale = 1;
    bool data_explicit = false;
    bool table_explicit = false;
    bool frames_explicit = false;
    bool scale_explicit = false;
    bool fullscreen_explicit = false;
    bool audio_explicit = false;
    bool music_explicit = false;
    bool presentation_explicit = false;
    bool saves_explicit = false;
    bool offline = false; // Never looks for updates.
    bool viewer = false;
    bool menu = false;     // The original's menu, PINBALL.EXE.
    bool launcher = false; // M5a custom port launcher; never the original menu.
    bool play = false; // M2 physics-only sandbox; never attaches rules.
    bool game = false; // Refused for the tables whose rules are not written.
    bool presentation_enabled = true; // M3b lamps/static DMD; --no-presentation retains M3a bytes.
    bool flipper_lane_rotation = false; // Forces the FA rotation in the compatibility modes.
    bool strict_dmd = true; // S4c raw-list DMD kernel and F5 timer-65 actions; --legacy-dmd disables.
    bool legacy_ball_cycle = false; // --legacy-ball-cycle: immediate next ball, no bonus.
    unsigned players = 1;           // --players 1..4, original ball cycle only.
    unsigned balls = 3;             // --balls 1..9, --gravity -1..1 and --demo: likewise.
    int gravity = 0;
    bool demo = false;
    bool window = false; // --window: the snapshot shows the 320x240 game window.
    std::optional<bool> intro; // --intro, --no-intro; by default only a windowed game has one.
    // The two older compatibility paths keep the cycle their bytes were recorded with.
    bool original_ball_cycle() const noexcept {
        return strict_dmd && presentation_enabled && !legacy_ball_cycle;
    }
    // The original always rotates (cs:102E); the same compatibility paths leave it out.
    bool lane_rotation() const noexcept { return flipper_lane_rotation || original_ball_cycle(); }
    bool audio_enabled = true;        // --mute/--no-audio disable device and offline SFX output.
    bool sfx_enabled = true;          // Persistent independent SFX switch; audio_enabled is the device/master switch.
    bool music_enabled = true;        // --no-music disables offline and real-time PSM music.
    unsigned master_volume = 90;      // Persistent mixer percentages; defaults preserve M4a/M4b2 gains.
    unsigned music_volume = 35;
    unsigned sfx_volume = 50;
    bool linear_interpolation = false;
    bool fullscreen = false;
    bool return_to_launcher = false;  // Internal child-mode flag, not a CLI option.
    bool return_to_menu = false;      // Likewise, for a table started by the original's menu.
    bool help = false;
    bool version = false;
    bool smoke_test = false;
    bool headless = false;
    bool full = false;

    // Smoke tests use a synthetic frame unless real-data options are present.
    // --play, --game, --viewer, --menu, --launcher and headless-only invocation require real data.
    bool uses_real_data() const noexcept {
        return play || game || viewer || menu || launcher || data_explicit || table_explicit || (headless && !smoke_test);
    }

    bool game_scripted() const noexcept {
        return game && (headless || !scenario.empty() || !trace.empty() || !snapshot.empty() || !wav.empty());
    }

    game::GameOptions game_options() const;
};

ViewerOptions parse_viewer_arguments(int argc, char* argv[]);
std::string viewer_help();
void ensure_snapshot_outside_data(const ViewerOptions& options);
void ensure_play_outputs_outside_data(const ViewerOptions& options);

// Throws for a table without written rules.
void check_game_table(int table);

} // namespace epic::platform
