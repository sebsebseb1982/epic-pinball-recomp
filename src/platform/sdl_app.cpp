#include "game/table_rules.h"
#include "platform/sdl_app.h"

#include "audio/sdl_audio.h"
#include "core/persistence.h"
#include "platform/frame_times.h"
#include "platform/framebuffer.h"
#include "platform/launcher.h"
#include "platform/launcher_sdl_input.h"
#include "platform/menu_app.h"
#include "platform/game_audio.h"
#include "platform/play_input.h"
#include "platform/play_sandbox.h"
#include "platform/play_sdl_input.h"
#include "platform/sdl_display.h"
#include "platform/viewer.h"
#include "platform/viewer_options.h"
#include "update/process.h"

#ifndef SDL_MAIN_HANDLED
#define SDL_MAIN_HANDLED
#endif
#include <SDL.h>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <ctime>
#include <iostream>
#include <memory>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <utility>

#ifndef EPIC_VERSION
#define EPIC_VERSION "dev"
#endif

namespace epic::platform {
namespace {

ViewerOptions apply_saved_settings(ViewerOptions options, const core::Settings& settings) {
    // Explicit command-line choices win over the stored launcher preferences.
    if (!options.fullscreen_explicit) {
        options.fullscreen = settings.fullscreen;
    }
    if (!options.scale_explicit) {
        options.scale = settings.scale;
    }
    if (!options.presentation_explicit) {
        options.presentation_enabled = settings.presentation_enabled;
    }
    if (!options.audio_explicit) {
        options.sfx_enabled = settings.sfx_enabled;
    }
    if (!options.music_explicit) {
        options.music_enabled = settings.music_enabled;
    }
    if (!options.audio_explicit || options.sfx_enabled || options.music_enabled) {
        options.audio_enabled = options.sfx_enabled || options.music_enabled;
    } else {
        options.audio_enabled = false;
    }
    options.master_volume = settings.master_volume;
    options.music_volume = settings.music_volume;
    options.sfx_volume = settings.sfx_volume;
    options.linear_interpolation = settings.interpolation == core::InterpolationSetting::linear;
    return options;
}

bool audio_device_needed(const ViewerOptions& options) {
    return options.audio_enabled &&
           (options.sfx_enabled || (options.game && options.music_enabled) || options.return_to_menu);
}

enum class Action { none, up, down, left, right, accept, back, full, overlays, fullscreen };

Action key_action(const SDL_Keycode key) {
    switch (key) {
    case SDLK_UP: return Action::up;
    case SDLK_DOWN: return Action::down;
    case SDLK_LEFT: return Action::left;
    case SDLK_RIGHT: return Action::right;
    case SDLK_RETURN:
    case SDLK_KP_ENTER: return Action::accept;
    case SDLK_ESCAPE: return Action::back;
    case SDLK_TAB:
    case SDLK_F7: return Action::full;
    case SDLK_o: return Action::overlays;
    case SDLK_F11: return Action::fullscreen;
    default: return Action::none;
    }
}

Action controller_action(const SDL_ControllerButtonEvent& event) {
    switch (event.button) {
    case SDL_CONTROLLER_BUTTON_DPAD_UP: return Action::up;
    case SDL_CONTROLLER_BUTTON_DPAD_DOWN: return Action::down;
    case SDL_CONTROLLER_BUTTON_DPAD_LEFT: return Action::left;
    case SDL_CONTROLLER_BUTTON_DPAD_RIGHT: return Action::right;
    case SDL_CONTROLLER_BUTTON_A: return Action::accept;
    case SDL_CONTROLLER_BUTTON_B: return Action::back;
    case SDL_CONTROLLER_BUTTON_Y: return Action::full;
    case SDL_CONTROLLER_BUTTON_X: return Action::overlays;
    case SDL_CONTROLLER_BUTTON_START: return Action::fullscreen;
    default: return Action::none;
    }
}

void apply_action(const Action action, Viewer* viewer, SdlDisplay& display, bool& quit,
                  const bool return_to_launcher = false) {
    if (action == Action::fullscreen) {
        display.toggle_fullscreen();
        return;
    }
    if (viewer == nullptr) {
        return;
    }
    if (viewer->screen() == ViewerScreen::selector) {
        switch (action) {
        case Action::up:
        case Action::left: viewer->select_delta(-1); break;
        case Action::down:
        case Action::right: viewer->select_delta(1); break;
        case Action::accept: viewer->open_selected(); break;
        case Action::back: quit = true; break;
        default: break;
        }
        return;
    }
    switch (action) {
    case Action::up: viewer->move_camera(-16); break;
    case Action::down: viewer->move_camera(16); break;
    case Action::left: viewer->select_delta(-1); break;
    case Action::right: viewer->select_delta(1); break;
    case Action::back:
        if (return_to_launcher) {
            quit = true;
        } else {
            viewer->back_to_selector();
        }
        break;
    case Action::full: viewer->toggle_full(); break;
    case Action::overlays: viewer->toggle_overlays(); break;
    default: break;
    }
}

IndexedFrame synthetic_frame(const ViewerOptions& options) {
    auto source = make_synthetic_playfield();
    return options.full ? source : extract_camera(source, Viewer::camera_height, options.camera_y);
}

std::unique_ptr<Viewer> make_real_viewer(const ViewerOptions& options) {
    const bool start_in_table = options.table_explicit || options.smoke_test;
    auto viewer = std::make_unique<Viewer>(options.data, options.table, start_in_table, false);
    viewer->set_full(options.full);
    viewer->set_camera_y(options.camera_y);
    return viewer;
}

int run_headless(const ViewerOptions& options) {
    ensure_snapshot_outside_data(options);
    auto viewer = options.uses_real_data() ? make_real_viewer(options) : nullptr;
    AbgrFrame output;
    for (unsigned frame = 0; frame < options.frames; ++frame) {
        const IndexedFrame indexed = viewer ? viewer->render() : synthetic_frame(options);
        output = to_abgr(indexed);
    }
    if (options.scale != 1) {
        output = scale_abgr(output, options.scale);
    }
    if (!options.snapshot.empty()) {
        write_bmp(options.snapshot, output);
    }

    std::cout << "VIEWER/WIP headless: frames=" << options.frames << ", output=" << output.width << 'x'
              << output.height << " ABGR8888";
    if (viewer) {
        const auto& assets = viewer->current_assets();
        std::cout << ", table=ID" << assets.table << ".DAT " << assets.name
                  << ", screen=" << (viewer->screen() == ViewerScreen::selector ? "selector" : "table");
    } else {
        std::cout << ", synthetic fixture";
    }
    std::cout << '\n';
    if (!options.snapshot.empty()) {
        std::cout << "Snapshot: " << options.snapshot << '\n';
    }
    return 0;
}

int run_windowed(const ViewerOptions& options) {
    auto viewer = options.uses_real_data() ? make_real_viewer(options) : nullptr;
    const bool selector = viewer && viewer->screen() == ViewerScreen::selector;
    const std::uint32_t initial_width = selector ? 640U : Viewer::playfield_width;
    const std::uint32_t initial_height = selector ? 480U
                                                  : (options.full ? Viewer::playfield_height
                                                                  : Viewer::camera_height);
    const auto title = [&viewer]() {
        return viewer ? viewer->window_title()
                      : "EPIC PINBALL VIEWER/WIP - SDL SMOKE TEST - SYNTHETIC / NO GAME";
    };
    SdlDisplay display(title(), initial_width, initial_height, options.scale, options.fullscreen,
                       options.smoke_test, options.linear_interpolation);

    std::uint64_t presented = 0;
    bool quit = false;
    AbgrFrame last_frame;
    while (!quit) {
        SDL_Event event{};
        while (SDL_PollEvent(&event) != 0) {
            if (event.type == SDL_QUIT) {
                quit = true;
            } else if (event.type == SDL_KEYDOWN) {
                apply_action(key_action(event.key.keysym.sym), viewer.get(), display, quit,
                             options.return_to_launcher);
            } else if (event.type == SDL_CONTROLLERBUTTONDOWN) {
                apply_action(controller_action(event.cbutton), viewer.get(), display, quit,
                             options.return_to_launcher);
            } else if (event.type == SDL_CONTROLLERDEVICEADDED) {
                display.open_controller(event.cdevice.which);
            }
        }
        if (quit && !options.smoke_test) {
            break;
        }

        const IndexedFrame indexed = viewer ? viewer->render() : synthetic_frame(options);
        last_frame = to_abgr(indexed);
        display.set_title(title());
        display.present(last_frame);
        ++presented;
        if (options.smoke_test && presented >= options.frames) {
            quit = true;
        } else if (!options.smoke_test) {
            SDL_Delay(16); // Presentation pacing only; there is no simulation step.
        }
    }

    if (options.smoke_test) {
        if (presented != options.frames) {
            throw std::runtime_error("SDL smoke test was interrupted before the requested frame count");
        }
        std::cout << "SDL smoke test passed: " << presented << " frames, "
                  << (viewer ? "real data" : "synthetic fixture") << ", last frame " << last_frame.width
                  << 'x' << last_frame.height << " ABGR8888\n";
    }
    return 0;
}

enum class PlayScreen { selector, table };

std::string play_window_title(const PlayScreen screen, const bool full, const int camera_y,
                              const int table, const bool game = false,
                              const bool presentation = true) {
    if (game) {
        std::string title = table != 1 ? "EP" + std::to_string(table) + " GAME/WIP - "
                            : presentation
                                ? "EP1 GAME M3B/M3C/M3D/M3E/M3F/M3H/M3I/M3J/M3K+M4A/M4B2/WIP - PARTIAL RULES/LAMPS/DMD/SFX/PSM - NO FULL BONUS/MODES - "
                                : "EP1 GAME M3A/M3C/M3D/M3E/M3F/M3H/M3I/M3J/M3K+M4A/M4B2/WIP - PARTIAL RULES/DIAGNOSTIC SFX/PSM - NO FULL BONUS/MODES - ";
        title += full ? (presentation ? "FULL 320x420" : "FULL 320x400")
                      : (presentation ? "CAMERA 320x260 Y=" : "CAMERA 320x240 Y=") +
                            std::to_string(camera_y);
        if (table != 1) {
            return title;
        }
        title += presentation ? " - HANDLER LAMPS + 20-ROW STRIP / SIMPLIFIED 3 BALLS"
                              : " - SCORE BIG DIGITS / SIMPLIFIED 3 BALLS";
        return title;
    }
    if (screen == PlayScreen::selector) {
        return "EP1/EP2/EP13 PLAY SELECTOR - ENTER/A OPEN - ESC/START QUIT - "
               "BOUNDED SANDBOXES / NO TABLE RULES";
    }
    std::string title;
    if (table == 1) {
        title = "EP1 PHYSICS SANDBOX/WIP - NO RULES - ";
    } else if (table == 2) {
        title = "EP2 SANDBOX_VALIDATED PHYSICS SUBSET - NO TABLE RULES - ";
    } else if (table == 13) {
        title = "EP13 LIMITED validated_table=13 SANDBOX - NO SENSORS/RULES - ";
    } else {
        throw std::logic_error("Play window title has no reviewed label for this table");
    }
    title += full ? "FULL 320x400" : "CAMERA 320x240 Y=" + std::to_string(camera_y);
    title += " - CURRENT COLLISION BUFFER + SPRITES / NOT VGA / NOT COMPLETE";
    return title;
}

void run_play_frame_with_audio(game::ClassicPhysics& physics, audio::SdlSfxAudio* sfx,
                               GameAudioStats& stats) {
    if (sfx == nullptr) {
        physics.run_frame();
        return;
    }
    physics.run_frame([&](const std::uint64_t, const unsigned, const game::StepReport& report) {
        // Real-time submission is deliberately block-granular. Offline WAV uses
        // the same sounds at exact game-frame sample positions instead.
        stats.add(submit_sound_plays(
            report.sound_plays,
            [&](const audio::AudioCommand& command) { return sfx->submit(command); }));
    });
}

// Started by the original's menu, a table uses the menu's window and gives its scores back.
int run_play_windowed(const ViewerOptions& options, core::Persistence* persistence = nullptr,
                      SdlDisplay* const menu_display = nullptr, TableResult* const result = nullptr) {
    const core::DataDirectory data(options.data);
    int selected_table = options.table;
    std::optional<PlaySession> session;
    session.emplace(data, selected_table, options.game, options.presentation_enabled,
                    options.lane_rotation(), options.original_ball_cycle(), options.strict_dmd,
                    options.game_options());
    session->reset_interactive();
    auto* physics = &session->physics();
    PlayCamera camera;
    PlayInputState inputs;
    PlayScreen screen = PlayScreen::table;
    bool full = false;
    bool quit = false;
    bool focused = true;

    // M5a high-score UI is deliberately outside RulesRuntime and outside all
    // headless/scripted paths. No rule event, trace or scenario byte is changed.
    HighScoreController high_score;
    bool high_score_ui_active = false;
    bool high_score_result_announced = false;
    bool high_score_result_presented = false;

    const std::uint32_t initial_height = options.game && options.presentation_enabled &&
                                                 !options.original_ball_cycle()
                                             ? Viewer::camera_height + 20U
                                             : Viewer::camera_height;
    std::optional<SdlDisplay> own_display;
    if (menu_display == nullptr) {
        own_display.emplace(play_window_title(screen, full, camera.y(), selected_table, options.game,
                                              options.presentation_enabled),
                            Viewer::playfield_width, initial_height, options.scale, options.fullscreen,
                            options.smoke_test, options.linear_interpolation);
    }
    SdlDisplay& display = menu_display == nullptr ? *own_display : *menu_display;

    std::optional<audio::SdlSfxAudio> sfx_audio;
    GameAudioStats audio_stats;
    if (audio_device_needed(options)) {
        // Bank/module loading, voice/buffer allocation and device creation are
        // all on the control thread. Only --game requests automatic PSM music;
        // --play loads the same SFX bank but stays silent without a request.
        sfx_audio.emplace(data, selected_table, 48000, mixer_options_for(options),
                          options.game && (options.music_enabled || options.original_ball_cycle()),
                          music_options_for(options));
        if (options.game && !options.music_enabled) {
            static_cast<void>(sfx_audio->submit(audio::make_music_stop_command())); // Until M.
        }
        sfx_audio->start();
    }

    if (options.smoke_test) {
        std::uint64_t presented = 0;
        while (presented < options.frames) {
            SDL_Event event{};
            while (SDL_PollEvent(&event) != 0) {
                if (event.type == SDL_QUIT) {
                    throw std::runtime_error("SDL play smoke test was interrupted");
                }
                if (event.type == SDL_CONTROLLERDEVICEADDED) {
                    display.open_controller(event.cdevice.which);
                }
            }
            physics->set_input(game::FrameInput{});
            run_play_frame_with_audio(*physics, sfx_audio ? &*sfx_audio : nullptr, audio_stats);
            if (const auto ball_y = play_camera_ball_y(physics->balls())) {
                camera.follow(*ball_y);
            }
            const IndexedFrame indexed = session->render(full, camera.y());
            const AbgrFrame output = to_abgr(indexed);
            display.set_title(play_window_title(screen, full, camera.y(), selected_table, options.game,
                                                options.presentation_enabled));
            display.present(output);
            ++presented;
        }
        if (options.game) {
            const auto* rules = session->rules();
            if (selected_table != 1) {
                std::cout << "EP" << selected_table << " GAME/WIP SDL smoke test passed: " << presented
                          << " frames, score=" << rules->score(rules->current_player()) << '\n';
            } else
            std::cout << (options.presentation_enabled ? "EP1 GAME M3B/M3C/M3D/M3E/M3F/M3H/M3I/M3J/M3K/WIP SDL smoke test passed: "
                                                       : "EP1 GAME M3A/WIP SDL smoke test passed: ")
                      << presented << " frames, score=" << rules->score(rules->current_player())
                      << (options.presentation_enabled
                              ? ", handler lamps + static DMD + 20-row strip / NOT COMPLETE EP1\n"
                              : ", big digits + partial rules / NOT COMPLETE EP1\n");
        } else if (selected_table == 1) {
            std::cout << "EP1 PHYSICS SANDBOX/WIP SDL smoke test passed: " << presented
                      << " frames, current collision buffer + sprites / NOT VGA\n";
        } else if (selected_table == 2) {
            std::cout << "EP2 sandbox_validated bounded-physics SDL smoke test passed: " << presented
                      << " frames, current collision buffer + sprites / NOT VGA / NOT COMPLETE\n";
        } else if (selected_table == 13) {
            std::cout << "EP13 limited validated_table=13 SDL smoke test passed: " << presented
                      << " frames; sensors/rules/unreachable gates NOT VALIDATED / NOT COMPLETE\n";
        } else {
            throw std::logic_error("SDL smoke output has no reviewed label for this table");
        }
        if (sfx_audio) {
            // Window presentation can finish before the audio thread's first
            // block. Bound the wait, then require rendered output and, when
            // requested, actual nonzero music/mix frames. Opening a dummy device
            // alone is not a smoke pass.
            const auto audio_ready = [&]() {
                return sfx_audio->rendered_frames() != 0 &&
                       (!sfx_audio->has_music() ||
                        (sfx_audio->music_rendered_frames() != 0 && sfx_audio->nonzero_frames() != 0));
            };
            for (unsigned attempt = 0; attempt < 2500 && !audio_ready(); ++attempt) {
                SDL_Delay(2);
            }
            if (!audio_ready()) {
                throw std::runtime_error("SDL dummy audio callback did not render the requested audio");
            }
            sfx_audio->stop();
            if (sfx_audio->callback_count() == 0 || sfx_audio->callback_errors() != 0 ||
                sfx_audio->dropped_commands() != 0 || audio_stats.dropped != 0) {
                throw std::runtime_error("SDL dummy audio reported callback/queue errors");
            }
            const auto callbacks = sfx_audio->callback_count();
            const double average_ns = callbacks == 0
                                          ? 0.0
                                          : static_cast<double>(sfx_audio->callback_total_ns()) /
                                                static_cast<double>(callbacks);
            std::cout << "SDL audio dummy-safe smoke: callbacks=" << callbacks
                      << " rendered_frames=" << sfx_audio->rendered_frames()
                      << " nonzero_frames=" << sfx_audio->nonzero_frames()
                      << " music=" << (sfx_audio->has_music() ? "on" : "off")
                      << " music_frames=" << sfx_audio->music_rendered_frames()
                      << " music_position=" << sfx_audio->music_position_seconds()
                      << " sounds=" << audio_stats.received << " submitted=" << audio_stats.submitted
                      << " dropped=" << audio_stats.dropped
                      << " queue_dropped=" << sfx_audio->dropped_commands()
                      << " callback_errors=" << sfx_audio->callback_errors()
                      << " callback_avg_ns=" << average_ns
                      << " callback_max_ns=" << sfx_audio->callback_max_ns()
                      << " / DUMMY COUNTERS ONLY; NO LISTENING OR GLITCH-FREE GUARANTEE\n";
        } else {
            std::cout << "SDL audio: muted/--no-audio; no audio device initialized\n";
        }
        return 0;
    }

    FrameAccumulator accumulator(physics->data().frame_rate_numerator,
                                 physics->data().frame_rate_denominator);
    using Clock = std::chrono::steady_clock;
    auto previous = Clock::now();
    bool timing_reset = false;
    FrameTimes times;

    const auto clear_inputs = [&]() {
        inputs.clear();
        physics->set_input(game::FrameInput{});
    };
    const auto reset_timing = [&]() {
        accumulator.reset();
        timing_reset = true;
    };
    const auto set_music_paused = [&](const bool paused) {
        if (sfx_audio && sfx_audio->has_music()) {
            static_cast<void>(sfx_audio->submit(paused ? audio::make_music_pause_command()
                                                       : audio::make_music_resume_command()));
        }
    };
    // The music starts after the fade-in and follows the M key.
    bool music_playing = options.music_enabled;
    const auto sync_music = [&]() {
        const bool wanted = session->rules() == nullptr ? options.music_enabled : session->rules()->music_on();
        if (options.game && session->original_ball_cycle() && wanted != music_playing && sfx_audio &&
            sfx_audio->has_music()) {
            static_cast<void>(sfx_audio->submit(wanted ? audio::make_music_start_command()
                                                       : audio::make_music_stop_command()));
            music_playing = wanted;
        }
    };
    const auto sync_high_score = [&]() {
        const bool active = high_score.entering() || high_score.result();
        if (active != high_score_ui_active) {
            clear_inputs();
            // The custom prompt is 640x480 while the EP1 camera window is
            // smaller. Resize the actual window as well as the logical frame;
            // present() alone would shrink the prompt into the old window.
            display.resize_window(active ? 640U : Viewer::playfield_width,
                                  active ? 480U : initial_height);
            set_music_paused(active);
            reset_timing();
            high_score_ui_active = active;
        }
        if (high_score.result() && !high_score_result_announced && high_score.saved_entry()) {
            const auto& entry = *high_score.saved_entry();
            std::cout << "HIGH SCORE saved: table=" << high_score.table() << " initials=" << entry.initials
                      << " score=" << entry.score << " rank=" << (high_score.rank() + 1U)
                      << " file=" << persistence->highscores_path().string() << '\n';
        }
        if (!high_score.result()) {
            high_score_result_presented = false;
        }
        high_score_result_announced = high_score.result();
        if (!high_score.error().empty()) {
            std::cerr << "High score was not saved: " << high_score.error() << '\n';
            high_score.clear_error();
        }
        if (high_score.acknowledged()) {
            quit = true;
        }
    };
    const auto update_high_score = [&]() {
        high_score.update(options, session->rules(), selected_table, persistence);
        sync_high_score();
    };
    const auto handle_high_score_action = [&](const LauncherAction action) {
        // Do not let a repeated Enter/A event skip the rank screen before it
        // has been presented at least once.
        if (high_score.result() && !high_score_result_presented) {
            return;
        }
        high_score.handle(action);
        sync_high_score();
    };
    const auto handle_high_score_key = [&](const SDL_KeyboardEvent& key) {
        if (high_score.result()) {
            if (key.keysym.sym == SDLK_RETURN || key.keysym.sym == SDLK_KP_ENTER ||
                key.keysym.sym == SDLK_SPACE) {
                handle_high_score_action(LauncherAction::accept);
            } else if (key.keysym.sym == SDLK_ESCAPE) {
                handle_high_score_action(LauncherAction::back);
            }
            return;
        }
        if (!high_score.entering()) {
            return;
        }
        switch (key.keysym.sym) {
        case SDLK_ESCAPE: high_score.cancel(); break;
        case SDLK_BACKSPACE: handle_high_score_action(LauncherAction::left); return;
        case SDLK_UP: handle_high_score_action(LauncherAction::up); return;
        case SDLK_DOWN: handle_high_score_action(LauncherAction::down); return;
        case SDLK_LEFT: handle_high_score_action(LauncherAction::left); return;
        case SDLK_RIGHT: handle_high_score_action(LauncherAction::right); return;
        case SDLK_RETURN:
        case SDLK_KP_ENTER: handle_high_score_action(LauncherAction::accept); return;
        default:
            if ((key.keysym.sym >= SDLK_a && key.keysym.sym <= SDLK_z) ||
                (key.keysym.sym >= 'A' && key.keysym.sym <= 'Z')) {
                if (key.repeat == 0) { // The Y that left the game may still be down.
                    high_score.type(static_cast<char>(key.keysym.sym));
                }
            }
            break;
        }
        sync_high_score();
    };
    const auto handle_high_score_button = [&](const Uint8 button) {
        // The same tested D-pad/A/B/Start translation as the launcher. Start
        // and Accept have identical meaning in HighScoreController.
        if (const auto action = launcher_action_for_button(button)) {
            handle_high_score_action(*action);
        }
    };
    const auto reset_simulation = [&]() {
        high_score.reset();
        high_score_ui_active = false;
        high_score_result_announced = false;
        high_score_result_presented = false;
        if (sfx_audio) {
            static_cast<void>(sfx_audio->submit(audio::make_stop_all_command()));
        }
        session->reset_interactive();
        clear_inputs();
        camera.reset();
        reset_timing();
    };
    const auto go_selector = [&]() {
        if (options.game || options.return_to_launcher || options.return_to_menu) {
            // Never offer an EP2/EP13 selector that could bypass --game refusals;
            // a launcher child returns directly to its custom parent menu.
            quit = true;
            return;
        }
        selected_table = session->table();
        screen = PlayScreen::selector;
        if (sfx_audio) {
            static_cast<void>(sfx_audio->submit(audio::make_stop_all_command()));
        }
        clear_inputs();
        reset_timing();
    };
    const auto resume_table = [&]() {
        screen = PlayScreen::table;
        clear_inputs();
        reset_timing();
    };

    const auto handle_control = [&](const PlaySource source, const PlayControl control,
                                    const bool pressed, const bool repeated) {
        inputs.set(source, control, pressed);
        if (control == PlayControl::none) {
            return;
        }
        if (control == PlayControl::fullscreen) {
            if (pressed && !repeated) {
                display.toggle_fullscreen();
            }
            return;
        }
        if (!pressed) {
            return;
        }
        if (screen == PlayScreen::selector) {
            if (control == PlayControl::back) {
                if (!repeated) {
                    quit = true;
                }
            } else if (!repeated && (control == PlayControl::left || control == PlayControl::camera_up)) {
                selected_table = cycle_play_selector_table(selected_table, -1);
            } else if (!repeated && (control == PlayControl::right || control == PlayControl::camera_down)) {
                selected_table = cycle_play_selector_table(selected_table, 1);
            } else if (!repeated &&
                       (control == PlayControl::accept ||
                        (control == PlayControl::plunger && source.device == PlayDevice::controller))) {
                if (selected_table != session->table()) {
                    // optional::reset closes the old SDL device before its mixer
                    // and optional music module are destroyed; replacements are
                    // then loaded on the control thread.
                    sfx_audio.reset();
                    session.emplace(data, selected_table, options.game, options.presentation_enabled,
                    options.lane_rotation(), options.original_ball_cycle(), options.strict_dmd,
                    options.game_options());
                    session->reset_interactive();
                    physics = &session->physics();
                    camera.reset();
                    accumulator = FrameAccumulator(physics->data().frame_rate_numerator,
                                                   physics->data().frame_rate_denominator);
                    if (audio_device_needed(options)) {
                        sfx_audio.emplace(data, selected_table, 48000, mixer_options_for(options),
                                          options.game && (options.music_enabled || options.original_ball_cycle()),
                          music_options_for(options));
                        sfx_audio->start();
                    }
                }
                resume_table();
            }
            return;
        }

        switch (control) {
        case PlayControl::back:
            // While a game runs in the original cycle, its own quit screen answers.
            if (!repeated && !(session->original_ball_cycle() && session->rules() != nullptr &&
                               !session->rules()->game_over())) {
                go_selector();
            }
            break;
        case PlayControl::reset:
            if (!repeated && !options.return_to_menu) { // The original has no such key.
                reset_simulation();
            }
            break;
        case PlayControl::full:
            if (!repeated) {
                full = !full;
            }
            break;
        case PlayControl::camera_up:
            camera.move_manual(-16);
            break;
        case PlayControl::camera_down:
            camera.move_manual(16);
            break;
        default:
            break;
        }
    };

    while (!quit) {
        timing_reset = false;
        SDL_Event event{};
        while (SDL_PollEvent(&event) != 0) {
            if (event.type == SDL_QUIT) {
                quit = true;
                if (result != nullptr) {
                    result->closed = true;
                }
                continue;
            }
            if (event.type == SDL_CONTROLLERDEVICEADDED) {
                display.open_controller(event.cdevice.which);
                continue;
            }
            if (high_score.entering() || high_score.result()) {
                if (event.type == SDL_KEYDOWN) {
                    handle_high_score_key(event.key);
                } else if (event.type == SDL_CONTROLLERBUTTONDOWN) {
                    handle_high_score_button(event.cbutton.button);
                }
                continue;
            }
            if (event.type == SDL_KEYDOWN || event.type == SDL_KEYUP) {
                // Scancode identifies the physical key on both press and release,
                // even if Shift/layout changes the translated keysym in between.
                const PlaySource source{PlayDevice::keyboard,
                                        static_cast<int>(event.key.keysym.scancode)};
                inputs.set_key(event.type == SDL_KEYDOWN ? input_key_for_key(event.key.keysym.sym)
                                                         : game::InputKey::none);
                handle_control(source, play_control_for_key(event.key.keysym.sym),
                               event.type == SDL_KEYDOWN, event.key.repeat != 0);
            } else if (event.type == SDL_CONTROLLERBUTTONDOWN ||
                       event.type == SDL_CONTROLLERBUTTONUP) {
                const PlaySource source{PlayDevice::controller, event.cbutton.button};
                inputs.set_key(event.type == SDL_CONTROLLERBUTTONDOWN ? input_key_for_button(event.cbutton.button)
                                                                      : game::InputKey::none);
                handle_control(source, play_control_for_button(event.cbutton.button),
                               event.type == SDL_CONTROLLERBUTTONDOWN, false);
            } else if (event.type == SDL_CONTROLLERDEVICEREMOVED) {
                inputs.clear(PlayDevice::controller);
                physics->set_input(inputs.frame_input());
            } else if (event.type == SDL_WINDOWEVENT) {
                if (event.window.event == SDL_WINDOWEVENT_FOCUS_LOST) {
                    focused = false;
                    clear_inputs();
                    set_music_paused(true);
                    reset_timing();
                } else if (event.window.event == SDL_WINDOWEVENT_FOCUS_GAINED) {
                    focused = true;
                    clear_inputs();
                    set_music_paused(false);
                    reset_timing();
                }
            } else if (event.type == SDL_APP_WILLENTERBACKGROUND) {
                focused = false;
                clear_inputs();
                set_music_paused(true);
                reset_timing();
            } else if (event.type == SDL_APP_DIDENTERFOREGROUND) {
                focused = true;
                clear_inputs();
                set_music_paused(false);
                reset_timing();
            }
        }

        const auto now = Clock::now();
        const auto elapsed = std::chrono::duration_cast<std::chrono::nanoseconds>(now - previous).count();
        previous = now;
        if (timing_reset) {
            accumulator.reset();
        } else if (screen == PlayScreen::table && focused && !high_score.entering() && !high_score.result()) {
            const unsigned frames = accumulator.advance(elapsed);
            for (unsigned frame = 0; frame < frames; ++frame) {
                // set_input is outside run_frame: these exact bits are held for
                // main-loop work and all three physics steps of this frame.
                physics->set_input(inputs.frame_input());
                run_play_frame_with_audio(*physics, sfx_audio ? &*sfx_audio : nullptr, audio_stats);
                sync_music();
                const auto ball_y = play_camera_ball_y(physics->balls());
                if (ball_y && !(session->rules() != nullptr && session->rules()->play_interrupted())) {
                    camera.follow(*ball_y);
                }
                update_high_score();
                if (session->rules() != nullptr && session->rules()->left_game() && !high_score.entering() &&
                    !high_score.result()) {
                    quit = true; // No score qualified: straight back to the menu.
                }
                if (high_score.entering()) {
                    break;
                }
            }
        } else {
            accumulator.reset();
        }
        if (quit) {
            break;
        }

        IndexedFrame indexed;
        if (high_score.entering()) {
            indexed = make_launcher_initials_frame(high_score.initials(), high_score.table(), high_score.score(),
                                                   session->assets().palette.colors,
                                                   options.players > 1 ? high_score.player() + 1U : 0U);
        } else if (high_score.result() && high_score.saved_entry()) {
            indexed = make_launcher_high_score_result_frame(high_score.table(), *high_score.saved_entry(),
                                                            high_score.rank(), session->assets().palette.colors);
        } else {
            indexed = screen == PlayScreen::table ? session->render(full, camera.y())
                                                  : session->selector(selected_table);
        }
        const AbgrFrame output = to_abgr(indexed);
        if (menu_display != nullptr) {
            // One window, one name.
        } else if (high_score.entering() || high_score.result()) {
            display.set_title("EPIC PINBALL PORT LAUNCHER M5A - CUSTOM HIGH SCORE - NOT ORIGINAL MENU");
        } else {
            display.set_title(play_window_title(screen, full, camera.y(), selected_table, options.game,
                                                options.presentation_enabled));
        }
        display.present(output);
        times.add(Clock::now() - now);
        if (high_score.result()) {
            high_score_result_presented = true;
        }
        SDL_Delay(1);
    }
    times.log("EP" + std::to_string(session->table()));
    if (sfx_audio) {
        sfx_audio->stop();
    }
    if (const auto* rules = session->rules(); result != nullptr && rules != nullptr) {
        for (std::size_t player = 0; player < std::min<std::size_t>(options.players, result->scores.size()); ++player) {
            result->scores[player] = rules->score(player);
        }
    }
    return 0;
}

int run_launcher_windowed(const ViewerOptions& options, core::Persistence& persistence) {
    auto initial = persistence.settings();
    if (options.fullscreen_explicit) initial.fullscreen = options.fullscreen;
    if (options.scale_explicit) initial.scale = options.scale;
    if (options.presentation_explicit) initial.presentation_enabled = options.presentation_enabled;
    if (options.audio_explicit) {
        initial.sfx_enabled = options.sfx_enabled;
        initial.music_enabled = options.music_enabled;
    } else if (options.music_explicit) {
        initial.music_enabled = options.music_enabled;
    }
    if (options.table_explicit) {
        initial.last_table = options.table;
        if ((initial.last_mode == "game" && !game::game_rules_available(options.table)) ||
            (initial.last_mode == "play" && options.table != 1 && options.table != 2 && options.table != 13)) {
            initial.last_mode = "viewer";
        }
    }
    LauncherModel model(initial);
    LauncherRenderer renderer(options.data);
    std::uint64_t saved_revision = model.revision();
    bool quit = false;
    std::uint64_t total_presented = 0;

    const auto save_model = [&]() {
        persistence.settings() = model.settings();
        persistence.save_settings();
        saved_revision = model.revision();
    };

    while (!quit) {
        bool launched = false;
        bool reconfigure = false;
        std::optional<SdlDisplay> display;
        display.emplace("EPIC PINBALL PORT LAUNCHER M5A - CUSTOM MENU - NOT ORIGINAL PINBALL.EXE",
                        640, 480, model.settings().scale, model.settings().fullscreen, options.smoke_test,
                        model.settings().interpolation == core::InterpolationSetting::linear);
        std::uint64_t presented = 0;
        while (!quit && !launched && !reconfigure) {
            SDL_Event event{};
            while (SDL_PollEvent(&event) != 0) {
                if (event.type == SDL_QUIT) {
                    if (options.smoke_test) {
                        throw std::runtime_error("SDL launcher smoke test was interrupted");
                    }
                    quit = true;
                } else if (event.type == SDL_CONTROLLERDEVICEADDED) {
                    display->open_controller(event.cdevice.which);
                } else if (!options.smoke_test && event.type == SDL_KEYDOWN) {
                    if (const auto action = launcher_action_for_key(event.key.keysym.sym)) {
                        model.handle(*action);
                    }
                } else if (!options.smoke_test && event.type == SDL_CONTROLLERBUTTONDOWN) {
                    if (const auto action = launcher_action_for_button(event.cbutton.button)) {
                        model.handle(*action);
                    }
                }
            }

            if (model.quit_requested()) {
                quit = true;
            }
            if (model.revision() != saved_revision) {
                save_model();
                reconfigure = true;
            }
            if (quit) {
                break;
            }
            if (auto request = model.take_launch_request()) {
                // Save last table/mode before entering the child, including when
                // the launch itself was the only revision.
                if (model.revision() != saved_revision) {
                    save_model();
                }
                display.reset();
                ViewerOptions child = options;
                child.launcher = false;
                child.viewer = false;
                child.play = false;
                child.game = false;
                child.headless = false;
                child.smoke_test = false;
                child.frames = 0;
                child.frames_explicit = false;
                child.full = false;
                child.camera_y = 0;
                child.scenario.clear();
                child.trace.clear();
                child.snapshot.clear();
                child.wav.clear();
                child.data_explicit = true;
                child.table_explicit = true;
                child.table = request->table;
                child.players = request->players;
                child.return_to_launcher = true;
                child.saves = persistence.directory();
                child.saves_explicit = true;
                // Menu changes are the most recent explicit choice for the child.
                child.fullscreen_explicit = false;
                child.scale_explicit = false;
                child.presentation_explicit = false;
                child.audio_explicit = false;
                child.music_explicit = false;
                child = apply_saved_settings(std::move(child), model.settings());
                if (request->mode == LauncherMode::viewer) {
                    child.viewer = true;
                    static_cast<void>(run_windowed(child));
                } else {
                    child.play = request->mode == LauncherMode::play;
                    child.game = request->mode == LauncherMode::game;
                    static_cast<void>(run_play_windowed(child, &persistence));
                }
                launched = true;
                model.handle(LauncherAction::back); // modes -> table list
                break;
            }
            if (reconfigure || quit) {
                break;
            }

            const auto frame = renderer.render(model, persistence.highscores());
            display->present(to_abgr(frame));
            ++presented;
            ++total_presented;
            if (options.smoke_test && presented >= options.frames) {
                quit = true;
            } else if (!options.smoke_test) {
                SDL_Delay(16);
            }
        }
        display.reset();
        if (launched || reconfigure) {
            continue;
        }
    }

    if (options.smoke_test) {
        if (total_presented != options.frames) {
            throw std::runtime_error("SDL launcher smoke test presented an unexpected frame count");
        }
        std::cout << "LAUNCHER/WIP SDL smoke test passed: " << total_presented
                  << " frames, 13 native tables/previews, custom port menu / NOT ORIGINAL PINBALL.EXE\n";
    }
    return 0;
}

} // namespace

int run_viewer_app(const int argc, char* argv[]) {
    const auto executable = update::current_executable(); // Before an update renames it.
    auto options = parse_viewer_arguments(argc, argv);
    if (options.help) {
        std::cout << viewer_help();
        return 0;
    }
    if (options.version) {
        std::cout << (options.menu ? "epic-pinball RECOMP/WIP "
                      : options.launcher
                          ? "epic-pinball CUSTOM PORT LAUNCHER M5A/WIP - NOT ORIGINAL PINBALL.EXE "
                          : options.game
                                ? options.table != 1 ? "epic-pinball GAME/WIP "
                                : (options.presentation_enabled
                                       ? "epic-pinball EP1 GAME M3B/M3C/M3D/M3E/M3F/M3H/M3I/M3J/M3K+M4A/M4B2/WIP - PARTIAL RULES/LAMPS/DMD/SFX/PSM RT+OFFLINE; NO FIDELITY/RT GUARANTEE "
                                       : "epic-pinball EP1 GAME M3A/M3C/M3D/M3E/M3F/M3H/M3I/M3J/M3K+M4A/M4B2/WIP - PARTIAL RULES/DIAGNOSTIC SFX/PSM RT+OFFLINE; NO FIDELITY/RT GUARANTEE ")
                                : (options.play ? "epic-pinball PHYSICS SANDBOX/WIP - NO RULES "
                                                : "epic-pinball VIEWER/WIP "))
                  << EPIC_VERSION << '\n';
        return 0;
    }

    const bool scripted_game = options.game_scripted();
    const bool interactive_game = high_score_entry_enabled(options);
    const bool needs_persistence = options.launcher || options.menu || interactive_game ||
                                   (options.saves_explicit && !options.headless && !scripted_game);
    std::optional<core::Persistence> persistence;
    if (needs_persistence) {
        // The store resolves an empty --saves value to the OS per-user default.
        // Its constructor also refuses any location inside the read-only data root.
        persistence.emplace(options.saves, options.data);
        for (const auto& path : persistence->quarantined_files()) {
            std::cerr << "Damaged persistence file preserved as " << path.string() << '\n';
        }
    }
    if (options.launcher) {
        return run_launcher_windowed(options, *persistence);
    }
    if (options.menu) {
        // config.pin keeps the menu's own switches and volumes; these only bound them.
        const auto given = options;
        options = apply_saved_settings(std::move(options), persistence->settings());
        options.sfx_enabled = given.sfx_enabled;
        options.music_enabled = given.music_enabled;
        options.audio_enabled = given.audio_enabled;
        options.presentation_enabled = true;
        if (!given.scale_explicit) {
            constexpr unsigned readable_scale = 3;
            options.scale = std::max(options.scale, readable_scale);
        }
        const bool updated = run_menu_windowed(
            options, persistence->directory(),
            [](const ViewerOptions& table, SdlDisplay& display) {
                TableResult result;
                static_cast<void>(run_play_windowed(table, nullptr, &display, &result));
                return result;
            },
            EPIC_VERSION, executable);
        if (updated && !update::relaunch(executable, argc, argv)) {
            std::cerr << "The update is installed: start the game again.\n";
        }
        return 0;
    }
    if (persistence && !options.headless && !scripted_game) {
        options = apply_saved_settings(std::move(options), persistence->settings());
    }
    if (options.play || options.game) {
        return (options.headless || scripted_game)
                   ? run_play_headless(options)
                   : run_play_windowed(options, persistence ? &*persistence : nullptr);
    }
    if (options.headless) {
        return run_headless(options);
    }
    return run_windowed(options);
}

} // namespace epic::platform
