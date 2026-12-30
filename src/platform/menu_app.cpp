#include "platform/menu_app.h"

#include "audio/sdl_audio.h"
#include "core/data_locator.h"
#include "core/menu_state.h"
#include "core/persistence.h"
#include "core/text_screen.h"
#include "platform/frame_times.h"
#include "platform/framebuffer.h"
#include "platform/game_audio.h"
#include "platform/launcher_sdl_input.h"
#include "platform/menu_keys.h"
#include "platform/updates.h"
#include "ui/main_menu.h"
#include "update/http_get.h"
#include "update/release.h"
#include "update/self_update.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <utility>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <io.h>
#include <windows.h>
#else
#include <unistd.h>
#endif

namespace epic::platform {
namespace {

namespace fs = std::filesystem;
using Clock = std::chrono::steady_clock;

constexpr const char* high_scores_name = "hiscore.pin";
constexpr const char* config_name = "config.pin";
constexpr const char* updates_name = "updates.cfg";
constexpr std::uint32_t shown_height = 240; // The monitor stretched the 200 lines to 4:3.
// 25.175 MHz over 800 dots and 449 lines: 70.086 retraces a second.
constexpr std::chrono::nanoseconds retrace{800LL * 449 * 1000000 * 1000 / 25175000};
constexpr unsigned quiet_retraces = 105; // A second and a half: the menu's texts are in place.
constexpr std::int32_t sample_rate = 8000; // cs:3BE4, the same for each sound of the menu.

AbgrFrame shown_frame(const ui::Picture& picture) {
    IndexedFrame frame{ui::screen_width, ui::screen_height, picture.pixels, {}};
    std::ranges::transform(picture.palette, frame.palette.begin(), [](const std::uint8_t level) {
        return static_cast<std::uint8_t>(level << 2U | level >> 4U);
    });
    return to_abgr(frame);
}

unsigned scaled(const unsigned percentage, const unsigned volume) {
    return percentage * std::min(volume, core::MenuConfig::maximum_volume) / core::MenuConfig::maximum_volume;
}

// The two small files that the original writes next to its programs.
class MenuFiles {
public:
    MenuFiles(fs::path directory, const core::DataDirectory& data, fs::path data_root)
        : directory_(std::move(directory)), data_(data), data_root_(std::move(data_root)) {}

    // Empty when neither the port's file nor the user's original one can be used.
    core::ByteBuffer read(const std::string& name, const std::size_t size) {
        const auto path = directory_ / name;
        if (std::error_code error; fs::is_regular_file(path, error)) {
            std::ifstream input(path, std::ios::binary);
            const std::string text{std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
            if (text.size() == size) {
                written_[name] = text;
                return bytes(text);
            }
            const auto kept = directory_ / (name + ".bad");
            fs::rename(path, kept, error);
            std::cerr << "Damaged file preserved as " << kept.string() << '\n';
        }
        if (data_.find(name) != nullptr) {
            if (auto original = data_.read(name); original.size() == size) {
                return original;
            }
        }
        return {};
    }

    void write(const std::string& name, const core::ByteBuffer& contents) {
        const std::string text(reinterpret_cast<const char*>(contents.data()), contents.size());
        if (const auto known = written_.find(name); known != written_.end() && known->second == text) {
            return;
        }
        try {
            core::atomic_write_text(directory_ / name, text, text.size(), data_root_);
            written_[name] = text;
        } catch (const std::exception& error) {
            std::cerr << name << " was not saved: " << error.what() << '\n'; // The game goes on.
        }
    }

private:
    static core::ByteBuffer bytes(const std::string_view text) {
        const auto view = std::as_bytes(std::span(text));
        return {view.begin(), view.end()};
    }

    fs::path directory_;
    const core::DataDirectory& data_;
    fs::path data_root_;
    std::map<std::string, std::string> written_;
};

class SdlMenuHost final : public ui::MenuHost {
public:
    SdlMenuHost(const ViewerOptions& options, const core::DataDirectory& data, MenuFiles& files,
                const TableRunner& run_table, Updates* const updates)
        : options_(options), data_(data), files_(files), run_table_(run_table), updates_(updates),
          display_("Epic Pinball RECOMP", static_cast<std::uint32_t>(ui::screen_width), shown_height, options.scale,
                   options.fullscreen, options.smoke_test, options.linear_interpolation),
          audible_(options.audio_enabled) {}

    std::uint32_t presented() const noexcept { return presented_; }
    bool closed() const noexcept { return closed_; }
    void log_times() const { times_.log("Menu"); }

    void enter(const ui::MenuPlace place) {
        place_ = place;
        quiet_ = 0;
    }

    bool refresh(const ui::Picture& picture) override {
        const auto due = next_ + retrace;
        const auto now = Clock::now();
        // A display slower than the original's loses pictures, not speed.
        if (options_.smoke_test || now < due || now - last_present_ > 3 * retrace) {
            auto frame = shown_frame(picture);
            if (updates_ != nullptr && place_ == ui::MenuPlace::main) {
                if (const auto notice = updates_->notice(); !notice.empty()) {
                    draw_update_notice(frame, notice);
                }
            }
            display_.present(frame, shown_height);
            last_present_ = Clock::now();
            times_.add(last_present_ - woken_);
            ++presented_;
        }
        if (options_.smoke_test) {
            closed_ = closed_ || presented_ >= options_.frames;
        } else if (now < due) {
            std::this_thread::sleep_until(due);
        }
        next_ = now - due > std::chrono::milliseconds(250) ? now : due;

        SDL_Event event{};
        while (SDL_PollEvent(&event) != 0) {
            if (event.type == SDL_QUIT) {
                closed_ = true;
            } else if (event.type == SDL_CONTROLLERDEVICEADDED) {
                display_.open_controller(event.cdevice.which);
            } else if (event.type == SDL_KEYDOWN && event.key.keysym.sym == SDLK_F11) {
                if (event.key.repeat == 0) {
                    display_.toggle_fullscreen();
                }
            } else if (asks_for_updates(event)) {
                updates_->show();
            } else {
                quiet_ = 0;
                keys_.handle(event);
            }
        }
        if (updates_ != nullptr && !closed_) {
            ++quiet_;
            updates_->update(place_ == ui::MenuPlace::main && quiet_ >= quiet_retraces);
            if (updates_->dialog()) {
                show_dialogs(picture);
            }
            closed_ = closed_ || updates_->restarts();
        }
        keys_.next_frame();
        woken_ = Clock::now();
        return !closed_;
    }

    std::uint8_t key() override { return keys_.key(); }
    std::optional<ui::KeyPress> next_press() override { return keys_.next_press(); }
    void clear_presses() override { keys_.clear_presses(); }
    void typing_initials(const bool typing) override { keys_.typing_initials(typing); }

    void start_sound(const int bank, const int song) override {
        audio_.reset();
        if (!audible_) {
            return;
        }
        try {
            const auto name = "SONG" + std::to_string(song) + ".PSM";
            audio_.emplace(data_, bank, 48000, audio::MixerOptions{},
                           options_.music_enabled && data_.find(name) != nullptr, audio::MusicMixOptions{}, song);
            static_cast<void>(audio_->submit(audio::make_music_stop_command())); // Until set_volumes.
            audio_->start();
        } catch (const std::exception& error) {
            std::cerr << "The game goes on without sound: " << error.what() << '\n';
            audio_.reset();
            audible_ = false;
        }
    }

    void stop_sound() override { audio_.reset(); }

    void set_volumes(const bool music, const unsigned music_volume, const unsigned sound_volume) override {
        if (!audio_) {
            return;
        }
        auto levels = options_;
        levels.music_volume = scaled(options_.music_volume, music_volume);
        levels.sfx_volume = options_.sfx_enabled ? scaled(options_.sfx_volume, sound_volume) : 0;
        const auto mixer = mixer_options_for(levels);
        const auto song = music_options_for(levels);
        static_cast<void>(audio_->submit(audio::make_volumes_command(mixer.master_volume, mixer.sfx_volume)));
        static_cast<void>(audio_->submit(audio::make_music_volumes_command(song.master_gain, song.music_gain)));
        static_cast<void>(audio_->submit(music ? audio::make_music_start_command()
                                               : audio::make_music_stop_command()));
    }

    void play_sound(const int sample) override {
        if (audio_) {
            audio::SfxCommand sound;
            sound.sample = sample;
            sound.rate_hz = sample_rate;
            static_cast<void>(audio_->submit(audio::make_start_command(sound)));
        }
    }

    std::array<std::uint32_t, 4> play_table(const ui::TableLaunch& launch) override {
        constexpr unsigned most_balls = 9;
        ViewerOptions child = options_;
        child.menu = false;
        child.game = true;
        child.return_to_menu = true;
        child.smoke_test = false;
        child.frames = 0;
        child.table = launch.table;
        child.table_explicit = true;
        child.players = launch.players;
        child.demo = launch.demo;
        if (launch.options.balls >= 1 && launch.options.balls <= most_balls) {
            child.balls = launch.options.balls;
        }
        child.gravity = std::min<int>(launch.options.angle, 2) - 1;
        child.audio_enabled = audible_;
        child.sfx_enabled = options_.sfx_enabled && launch.options.sound;
        child.music_enabled = options_.music_enabled && launch.options.music;
        child.sfx_volume = scaled(options_.sfx_volume, launch.sound_volume);
        child.music_volume = scaled(options_.music_volume, launch.music_volume);
        const auto result = run_table_(child, display_);
        closed_ = closed_ || result.closed;
        keys_.reset();
        next_ = woken_ = Clock::now();
        return result.scores;
    }

    void save(const core::MenuHighScores& scores, const core::MenuConfig& config) override {
        if (!options_.smoke_test) {
            files_.write(high_scores_name, scores.file());
            files_.write(config_name, config.file());
        }
    }

private:
    // U, or Y on a controller: neither means anything in the original's main menu.
    bool asks_for_updates(const SDL_Event& event) const {
        return updates_ != nullptr && place_ == ui::MenuPlace::main &&
               ((event.type == SDL_KEYDOWN && event.key.keysym.sym == SDLK_u && event.key.repeat == 0) ||
                (event.type == SDL_CONTROLLERBUTTONDOWN && event.cbutton.button == SDL_CONTROLLER_BUTTON_Y));
    }

    // Over the menu, which waits: its next retrace comes after the last answer.
    void show_dialogs(const ui::Picture& picture) {
        const auto menu = shown_frame(picture);
        std::string title;
        bool yes = false; // Nobody agrees by leaning on Enter.
        while (updates_->dialog() && !closed_) {
            if (title != updates_->dialog()->title) {
                title = updates_->dialog()->title;
                yes = false;
            }
            auto frame = menu;
            draw_update_dialog(frame, *updates_->dialog(), yes);
            display_.present(frame, shown_height);

            SDL_Event event{};
            while (updates_->dialog() && SDL_PollEvent(&event) != 0) {
                std::optional<LauncherAction> action;
                if (event.type == SDL_QUIT) {
                    closed_ = true;
                } else if (event.type == SDL_CONTROLLERDEVICEADDED) {
                    display_.open_controller(event.cdevice.which);
                } else if (event.type == SDL_KEYDOWN && event.key.repeat == 0) {
                    if (event.key.keysym.sym == SDLK_F11) {
                        display_.toggle_fullscreen();
                    }
                    action = launcher_action_for_key(event.key.keysym.sym);
                } else if (event.type == SDL_CONTROLLERBUTTONDOWN) {
                    action = launcher_action_for_button(event.cbutton.button);
                }
                if (!action) {
                    continue;
                }
                switch (*action) {
                case LauncherAction::accept:
                case LauncherAction::start: updates_->answer(yes); break;
                case LauncherAction::back: updates_->answer(false); break;
                default: yes = !yes; break;
                }
            }
            std::this_thread::sleep_for(retrace);
            updates_->update(true);
        }
        keys_.reset();
        next_ = Clock::now();
        quiet_ = 0;
    }

    const ViewerOptions& options_;
    const core::DataDirectory& data_;
    MenuFiles& files_;
    const TableRunner& run_table_;
    Updates* updates_; // Null when this program does not look for updates.
    SdlDisplay display_;
    std::optional<audio::SdlSfxAudio> audio_; // Closed before the display ends SDL.
    MenuKeys keys_;
    bool audible_;
    bool closed_ = false;
    std::uint32_t presented_ = 0;
    ui::MenuPlace place_ = ui::MenuPlace::registration;
    unsigned quiet_ = 0; // Retraces since the last key, or since the menu came here.
    FrameTimes times_;
    Clock::time_point woken_ = Clock::now();
    Clock::time_point next_ = Clock::now();
    Clock::time_point last_present_{};
};

// The original leaves its last screen on the DOS prompt.
void print_farewell(const core::DataDirectory& data) {
#ifdef _WIN32
    const auto console = GetStdHandle(STD_OUTPUT_HANDLE);
    DWORD mode = 0;
    if (_isatty(_fileno(stdout)) == 0 || GetConsoleMode(console, &mode) == 0 ||
        SetConsoleMode(console, mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING) == 0) {
        return;
    }
    const auto page = GetConsoleOutputCP();
    SetConsoleOutputCP(CP_UTF8);
#else
    if (isatty(STDOUT_FILENO) == 0) {
        return;
    }
#endif
    if (data.find("END.PIN") != nullptr) {
        std::cout << core::text_screen(data.read("END.PIN")) << std::flush;
    }
#ifdef _WIN32
    SetConsoleOutputCP(page);
    SetConsoleMode(console, mode);
#endif
}

void open_page(const std::string& url) {
#if SDL_VERSION_ATLEAST(2, 0, 14)
    if (SDL_OpenURL(url.c_str()) == 0) {
        return;
    }
#endif
    std::cout << "Page to open: " << url << std::endl;
}

// Removes what the last update left, then gets ready for the next one. Nothing is asked to the
// network here.
void prepare_updates(std::optional<Updates>& updates, const ViewerOptions& options, const fs::path& saves,
                     const std::string& version, const fs::path& executable) {
    const char* const suffix = update::platform_archive_suffix();
    if (suffix == nullptr || executable.empty() || options.smoke_test) {
        return;
    }
    if (update::clean_after_update(executable.parent_path()) != 0) {
        std::cerr << "Some files of the previous version are still in use.\n";
    }
    if (options.offline || !update::parse_version(version)) {
        return;
    }
    Updates::Setup setup;
    setup.hooks.fetch = [](const std::string& url) { return update::http_get(url); };
    setup.hooks.download = [](const std::string& url, const fs::path& file, const std::uint64_t size,
                              const std::function<bool(std::uint64_t)>& progress) {
        return update::http_download(url, file, size, progress);
    };
    setup.version = version;
    setup.executable = executable;
    setup.suffix = suffix;
    setup.settings = saves / updates_name;
    setup.open_page = open_page;
    updates.emplace(std::move(setup));
}

} // namespace

bool run_menu_windowed(const ViewerOptions& options, const fs::path& saves, const TableRunner& run_table,
                       const std::string& version, const fs::path& executable) {
    const core::DataDirectory data(options.data);
    MenuFiles files(saves, data, options.data);
    std::optional<Updates> updates;
    prepare_updates(updates, options, saves, version, executable);
    bool closed = false;
    {
        SdlMenuHost host(options, data, files, run_table, updates ? &*updates : nullptr);
        ui::MainMenu menu(host, data, files.read(high_scores_name, core::MenuHighScores::file_size),
                          files.read(config_name, core::MenuConfig::file_size));
        menu.on_place = [&host](const ui::MenuPlace place) { host.enter(place); };
        menu.run();
        closed = host.closed();
        host.log_times();
        if (options.smoke_test) {
            if (host.presented() != options.frames) {
                throw std::runtime_error("SDL menu smoke test was interrupted before the requested frame count");
            }
            std::cout << "MENU SDL smoke test passed: " << host.presented() << " frames, " << menu.table_count()
                      << " tables\n";
        }
    }
    if (!closed) {
        print_farewell(data);
    }
    return updates && updates->restarts();
}

} // namespace epic::platform
