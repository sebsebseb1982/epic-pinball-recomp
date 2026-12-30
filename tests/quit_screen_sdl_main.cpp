// The real window loop, driven by SDL events from a second thread with the dummy
// drivers: EP1's pause and quit screens, the way out, the high-score prompt, and the
// original's menu around a game.
#include "platform/sdl_app.h"
#include "synthetic.h"

#ifndef SDL_MAIN_HANDLED
#define SDL_MAIN_HANDLED
#endif
#include <SDL.h>

#include <atomic>
#include <chrono>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

namespace {

namespace fs = std::filesystem;
using namespace std::chrono_literals;

void expect(const bool condition, const std::string& message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

void push_key(const SDL_Keycode key, const bool down) {
    SDL_Event event{};
    event.type = down ? SDL_KEYDOWN : SDL_KEYUP;
    event.key.keysym.sym = key;
    event.key.keysym.scancode = SDL_GetScancodeFromKey(key);
    SDL_PushEvent(&event);
}

void push_button(const Uint8 button, const bool down) {
    SDL_Event event{};
    event.type = down ? SDL_CONTROLLERBUTTONDOWN : SDL_CONTROLLERBUTTONUP;
    event.cbutton.button = button;
    SDL_PushEvent(&event);
}

// Runs one game to its end while `script` acts as the player.
class Run {
public:
    template <class Script>
    Run(const std::string& name, const std::vector<std::string>& options, Script script) : name_(name) {
        std::exception_ptr failure;
        std::thread player([&] {
            try {
                while (!done_ && SDL_WasInit(SDL_INIT_VIDEO) == 0) {
                    std::this_thread::sleep_for(5ms);
                }
                consumed(); // The tables are loaded and the loop runs.
                script(*this);
            } catch (...) {
                failure = std::current_exception();
            }
            // Never leave the main thread waiting after a failure.
            SDL_Event quit{};
            quit.type = SDL_QUIT;
            while (!done_) {
                SDL_PushEvent(&quit);
                std::this_thread::sleep_for(20ms);
            }
        });
        std::vector<std::string> storage{"epic-pinball"};
        storage.insert(storage.end(), options.begin(), options.end());
        std::vector<char*> argv;
        for (auto& argument : storage) {
            argv.push_back(argument.data());
        }
        int status = -1;
        try {
            status = epic::platform::run_viewer_app(static_cast<int>(argv.size()), argv.data());
        } catch (const std::exception& error) {
            std::cerr << error.what() << '\n';
        }
        done_ = true;
        player.join();
        if (failure) {
            std::rethrow_exception(failure);
        }
        expect(status == 0, name_ + ": the game failed");
    }

    void key(const SDL_Keycode value, const std::chrono::milliseconds held = 60ms) {
        push_key(value, true);
        hold(held);
        push_key(value, false);
        hold(60ms);
    }
    void hold_button(const Uint8 value) {
        push_button(value, true);
        hold(60ms);
    }
    void button(const Uint8 value) {
        push_button(value, true);
        hold(60ms);
        push_button(value, false);
        hold(60ms);
    }
    void still_running(const std::string& where) {
        std::this_thread::sleep_for(500ms); // Longer than the eighteen passes.
        expect(!done_, name_ + ": the game closed " + where);
    }
    void closes(const std::string& where) {
        for (unsigned attempt = 0; attempt < 500 && !done_; ++attempt) {
            std::this_thread::sleep_for(10ms);
        }
        expect(done_, name_ + ": the game did not close " + where);
    }

private:
    // Returns once the loop has read everything pushed so far.
    void consumed() {
        SDL_Event marker{};
        marker.type = SDL_USEREVENT;
        SDL_PushEvent(&marker);
        while (!done_ && SDL_HasEvent(SDL_USEREVENT) == SDL_TRUE) {
            std::this_thread::sleep_for(1ms);
        }
    }
    // Time counts from the moment the loop has seen the key, and ends on a live loop.
    void hold(const std::chrono::milliseconds time) {
        consumed();
        std::this_thread::sleep_for(time);
        consumed();
    }

    std::string name_;
    std::atomic<bool> done_{false};
};

} // namespace

int main(const int argc, char* argv[]) {
    if (argc != 5 || std::string(argv[1]) != "--data" || std::string(argv[3]) != "--case") {
        std::cerr << "Usage: quit-screen-tests --data DIR --case keyboard|controller|hotkey|simple|demo|intro|score|menu\n";
        return 2;
    }
    const fs::path data(argv[2]);
    const std::string selected(argv[4]);
    if (!fs::exists(data / "EP1.EXE")) {
        std::cout << "[SKIP] No legal EP1.EXE\n";
        return 77;
    }
    SDL_SetMainReady();
    SDL_SetHint("SDL_VIDEODRIVER", "dummy"); // SDL_HINT_VIDEODRIVER only exists since SDL 2.0.22.
    try {
        epic::test::synthetic::TempDirectory temporary;
        const auto options = [&](const std::vector<std::string>& extra = {}) {
            std::vector<std::string> result{"--data", data.string(), "--table", "1", "--game", "--no-audio",
                                            "--saves", (temporary.path() / "saves").string()};
            if (selected != "demo" && selected != "intro") {
                result.push_back("--no-intro");
            }
            result.insert(result.end(), extra.begin(), extra.end());
            return result;
        };
        if (selected == "keyboard") {
            Run(selected, options(), [](Run& run) {
                run.key(SDLK_ESCAPE);
                run.still_running("on Escape alone");
                run.key(SDLK_ESCAPE);
                run.key(SDLK_n);
                run.still_running("on N");
                run.key(SDLK_y);
                run.still_running("on Y without a question");
                run.key(SDLK_p);
                run.key(SDLK_ESCAPE); // Any key, this one included, only ends the pause.
                run.key(SDLK_y);
                run.still_running("on the key that ends the pause");
                run.key(SDLK_q);
                run.key(SDLK_y);
                run.closes("on Q then Y");
            });
        } else if (selected == "controller") {
            Run(selected, options(), [](Run& run) {
                run.button(SDL_CONTROLLER_BUTTON_START);
                run.button(SDL_CONTROLLER_BUTTON_B);
                run.button(SDL_CONTROLLER_BUTTON_A);
                run.still_running("on Start then B");
                run.button(SDL_CONTROLLER_BUTTON_BACK);
                run.button(SDL_CONTROLLER_BUTTON_X);
                run.button(SDL_CONTROLLER_BUTTON_START);
                run.button(SDL_CONTROLLER_BUTTON_A);
                run.closes("on Start then A");
            });
        } else if (selected == "hotkey") {
            Run(selected, options(), [](Run& run) {
                run.button(SDL_CONTROLLER_BUTTON_GUIDE);
                run.button(SDL_CONTROLLER_BUTTON_START); // One after the other: only the question.
                run.button(SDL_CONTROLLER_BUTTON_B);
                run.still_running("on Guide then Start");
                run.hold_button(SDL_CONTROLLER_BUTTON_GUIDE);
                run.hold_button(SDL_CONTROLLER_BUTTON_START);
                run.closes("on Guide + Start");
            });
            Run("hotkey in the menu", {"--menu", "--offline", "--data", data.string(), "--saves", (temporary.path() / "saves").string()}, [](Run& run) {
                std::this_thread::sleep_for(500ms);
                run.hold_button(SDL_CONTROLLER_BUTTON_GUIDE);
                run.hold_button(SDL_CONTROLLER_BUTTON_START);
                run.closes("on Guide + Start in the menu");
            });
        } else if (selected == "simple") {
            Run(selected, options({"--legacy-ball-cycle"}), [](Run& run) {
                run.key(SDLK_ESCAPE);
                run.closes("on Escape");
            });
        } else if (selected == "demo") {
            Run(selected, options({"--demo"}), [](Run& run) {
                run.key(SDLK_ESCAPE); // The fade-in still ignores it.
                std::this_thread::sleep_for(1s);
                run.key(SDLK_x);
                run.closes("on a key during the demo");
            });
        } else if (selected == "intro") {
            Run(selected, options(), [](Run& run) {
                run.key(SDLK_ESCAPE);
                run.key(SDLK_y);
                run.still_running("during the introduction");
                std::this_thread::sleep_for(3500ms);
                run.key(SDLK_ESCAPE);
                run.key(SDLK_y);
                run.closes("after the introduction");
            });
        } else if (selected == "score") {
            Run(selected, options(), [](Run& run) {
                run.key(SDLK_LCTRL, 1500ms); // Beyond the full charge: always the same launch.
                std::this_thread::sleep_for(3s);
                run.key(SDLK_ESCAPE);
                run.key(SDLK_y);
                run.still_running("before asking for the initials");
                run.key(SDLK_a);
                run.key(SDLK_b);
                run.key(SDLK_c);
                run.key(SDLK_RETURN);
                std::this_thread::sleep_for(100ms);
                run.key(SDLK_RETURN);
                run.closes("after the high score");
            });
            bool saved = false;
            for (const auto& entry : fs::recursive_directory_iterator(temporary.path() / "saves")) {
                if (entry.path().filename() == "highscores.json") {
                    std::ifstream input(entry.path(), std::ios::binary);
                    const std::string text{std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
                    saved = text.find("ABC") != std::string::npos;
                }
            }
            expect(saved, "The score of the abandoned game was not saved");
        } else if (selected == "menu") {
            const auto saves = temporary.path() / "saves";
            fs::create_directories(saves);
            {
                // Lists that any score enters, whatever the user's own HISCORE.PIN holds.
                std::ofstream empty(saves / "hiscore.pin", std::ios::binary);
                for (unsigned entry = 0; entry < 125; ++entry) {
                    empty.write("   \0\1\0\0\0", 8);
                }
            }
            Run(selected, {"--menu", "--offline", "--data", data.string(), "--saves", saves.string()}, [&](Run& run) {
                std::this_thread::sleep_for(500ms);
                run.key(SDLK_ESCAPE); // The registration picture.
                std::this_thread::sleep_for(1500ms);
                run.key(SDLK_ESCAPE); // The title.
                std::this_thread::sleep_for(1500ms);
                run.key(SDLK_RETURN); // BEGIN.
                std::this_thread::sleep_for(2s);
                run.key(SDLK_RETURN); // The first table.
                std::this_thread::sleep_for(4s);
                run.key(SDLK_RETURN); // PLAY GAME.
                std::this_thread::sleep_for(5500ms);
                run.key(SDLK_LCTRL, 1500ms);
                std::this_thread::sleep_for(3s);
                run.key(SDLK_ESCAPE);
                run.key(SDLK_y);
                std::this_thread::sleep_for(3s);
                run.still_running("instead of going back to the menu");
                run.button(SDL_CONTROLLER_BUTTON_DPAD_UP); // A
                run.button(SDL_CONTROLLER_BUTTON_A);
                run.button(SDL_CONTROLLER_BUTTON_DPAD_DOWN); // Z, then Y
                run.button(SDL_CONTROLLER_BUTTON_DPAD_DOWN);
                run.button(SDL_CONTROLLER_BUTTON_START);
                std::this_thread::sleep_for(1s);
                run.key(SDLK_ESCAPE); // To the list, the main menu, then out.
                std::this_thread::sleep_for(3s);
                run.key(SDLK_ESCAPE);
                std::this_thread::sleep_for(3s);
                run.key(SDLK_ESCAPE);
                run.closes("on Escape in the main menu");
            });
            std::ifstream input(saves / "hiscore.pin", std::ios::binary);
            const std::string scores{std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
            expect(scores.size() == 1000 && scores.substr(0, 40).find("AY ") != std::string::npos,
                   "The initials are not in the port's hiscore.pin: " + scores.substr(0, 40));
            expect(fs::file_size(saves / "config.pin") == 110, "config.pin was not saved");
        } else {
            throw std::invalid_argument("Unknown case " + selected);
        }
        std::cout << "[PASS] pause and quit screens in the window loop: " << selected << '\n';
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "[FAIL] " << error.what() << '\n';
        return 1;
    }
}
