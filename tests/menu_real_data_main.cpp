// Walks through the original's menu on the user's files, with scripted keys and without SDL.
// The final hash is a regression baseline of the port: it was never compared with a run of the
// original. With --dump DIR, pictures of each step are written there.
#include "core/data_locator.h"
#include "core/sha256.h"
#include "core/text_screen.h"
#include "platform/framebuffer.h"
#include "ui/main_menu.h"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <exception>
#include <filesystem>
#include <iostream>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace {

using epic::ui::MenuPlace;

constexpr int skipped = 77;
constexpr unsigned frame_limit = 60000;
constexpr const char* expected_hash = "df6d037b08f329fadef73f4be10ad53f60d7a9641678cf2d07fd6bd9f04a90ec";

constexpr std::uint8_t escape = 0x01;
constexpr std::uint8_t enter = 0x1c;
constexpr std::uint8_t up = 0x48;
constexpr std::uint8_t down = 0x50;

struct Step {
    MenuPlace place;
    unsigned delay; // Frames after the previous step, once at this place.
    std::uint8_t key;
    const char* picture = nullptr; // Written just before the key.
};

const std::vector<Step> script = {
    {MenuPlace::registration, 60, escape, "registration"},
    {MenuPlace::title, 180, 0, "title-1"},
    {MenuPlace::title, 250, 0, "title-2"},
    {MenuPlace::title, 250, escape, "title-3"},
    {MenuPlace::main, 60, down, "main"},
    {MenuPlace::main, 40, enter}, // Two players.
    {MenuPlace::main, 100, enter, "main-2-players"},
    {MenuPlace::main, 100, enter},
    {MenuPlace::main, 100, enter}, // Back to one, then two again.
    {MenuPlace::main, 100, enter},
    {MenuPlace::main, 100, down},
    {MenuPlace::main, 30, down},
    {MenuPlace::main, 30, enter},
    {MenuPlace::credits, 70, 0, "credits-1"},
    {MenuPlace::credits, 800, enter, "credits-2"},
    {MenuPlace::main, 100, up},
    {MenuPlace::main, 30, up},
    {MenuPlace::main, 30, up},
    {MenuPlace::main, 30, enter}, // From BEGIN up to OPTIONS.
    {MenuPlace::options, 40, enter, "options"}, // SLOW PC.
    {MenuPlace::options, 40, down},
    {MenuPlace::options, 40, enter}, // Sound 5.
    {MenuPlace::options, 40, down},
    {MenuPlace::options, 40, enter}, // Music 5, 6, off.
    {MenuPlace::options, 40, enter},
    {MenuPlace::options, 40, enter},
    {MenuPlace::options, 40, escape, "options-changed"},
    {MenuPlace::main, 100, enter},
    {MenuPlace::tables, 60, up, "tables"},
    {MenuPlace::tables, 30, down},
    {MenuPlace::tables, 30, down},
    {MenuPlace::tables, 30, down},
    {MenuPlace::tables, 30, down}, // The list scrolls.
    {MenuPlace::tables, 30, enter, "tables-scrolled"}, // MAGIC.
    {MenuPlace::table_page, 80, down, "page"},
    {MenuPlace::table_page, 30, down},
    {MenuPlace::table_page, 30, enter},
    {MenuPlace::table_options, 40, enter, "table-options"}, // 3 balls.
    {MenuPlace::table_options, 40, down},
    {MenuPlace::table_options, 40, enter}, // High angle.
    {MenuPlace::table_options, 40, up},
    {MenuPlace::table_options, 40, up},
    {MenuPlace::table_options, 40, enter, "table-options-changed"},
    {MenuPlace::table_page, 100, up},
    {MenuPlace::table_page, 30, enter},
    {MenuPlace::help, 60, down, "rules-1"},
    {MenuPlace::help, 60, escape, "rules-2"},
    {MenuPlace::table_page, 100, up},
    {MenuPlace::table_page, 40, enter}, // Two scores enter the list.
    {MenuPlace::initials, 80, 0x1e, "initials"}, // A
    {MenuPlace::initials, 30, 0x30},             // B
    {MenuPlace::initials, 30, 0x0e},             // Rubbed out
    {MenuPlace::initials, 30, 0x2e},             // C
    {MenuPlace::initials, 30, enter, "initials-typed"},
    {MenuPlace::initials, 30, enter}, // Nothing typed: it asks again.
    {MenuPlace::initials, 60, 0x2c},  // Z
    {MenuPlace::initials, 30, enter},
    {MenuPlace::table_page, 60, escape, "page-scores"},
    {MenuPlace::tables, 60, down},
    {MenuPlace::tables, 30, down},
    {MenuPlace::tables, 30, down},
    {MenuPlace::tables, 30, enter},
    {MenuPlace::table_page, 60, escape, "page-enigma"},
    {MenuPlace::tables, 60, escape},
    {MenuPlace::main, 60, down},
    {MenuPlace::main, 30, down},
    {MenuPlace::main, 30, enter},
    {MenuPlace::help, 60, down, "help-menu"},
    {MenuPlace::help, 60, enter, "help-menu-2"},
    {MenuPlace::help, 120, 0, "help-page"},
    {MenuPlace::help, 10, escape}, // This page leaves the help at once.
    {MenuPlace::main, 60, up},
    // Nobody plays: the demo after 900 frames, then the title again.
    {MenuPlace::registration, 60, escape},
    {MenuPlace::title, 60, escape},
    {MenuPlace::main, 60, escape},
};

epic::platform::IndexedFrame frame_of(const epic::ui::Picture& picture) {
    epic::platform::IndexedFrame frame{epic::ui::screen_width, epic::ui::screen_height, picture.pixels, {}};
    std::transform(picture.palette.begin(), picture.palette.end(), frame.palette.begin(),
                   [](const std::uint8_t level) { return static_cast<std::uint8_t>(level << 2U | level >> 4U); });
    return frame;
}

class ScriptedHost final : public epic::ui::MenuHost {
public:
    explicit ScriptedHost(std::filesystem::path dump) : dump_(std::move(dump)) {}

    MenuPlace place = MenuPlace::registration;
    std::vector<epic::ui::TableLaunch> launches;
    std::vector<int> sounds;
    unsigned saves = 0;
    unsigned frames = 0;
    std::size_t step = 0;
    epic::core::Sha256 hash;

    bool refresh(const epic::ui::Picture& picture) override {
        hash.update(std::as_bytes(std::span(picture.pixels)));
        hash.update(std::as_bytes(std::span(picture.palette)));
        if (++frames > frame_limit) {
            throw std::runtime_error("The menu did not reach step " + std::to_string(step));
        }
        if (held_ != 0 && --held_ == 0) {
            key_ |= 0x80U;
        }
        if (step == script.size() || place != script[step].place || held_ != 0) {
            waited_ = 0;
            return true;
        }
        const auto& current = script[step];
        if (++waited_ < current.delay) {
            return true;
        }
        if (current.picture != nullptr && !dump_.empty()) {
            epic::platform::write_bmp(dump_ / (std::string(current.picture) + ".bmp"),
                                      epic::platform::to_abgr(frame_of(picture)));
        }
        if (current.key != 0) {
            key_ = current.key;
            held_ = 3;
            press_ = {current.key == enter ? std::uint8_t{13} : current.key == escape ? std::uint8_t{27} : std::uint8_t{0},
                      current.key};
        }
        waited_ = 0;
        ++step;
        return true;
    }
    std::uint8_t key() override { return key_; }
    std::optional<epic::ui::KeyPress> next_press() override { return std::exchange(press_, std::nullopt); }
    void clear_presses() override { press_.reset(); }
    void start_sound(int, int) override {}
    void stop_sound() override {}
    void set_volumes(bool, unsigned, unsigned) override {}
    void play_sound(const int sample) override { sounds.push_back(sample); }
    std::array<std::uint32_t, 4> play_table(const epic::ui::TableLaunch& launch) override {
        launches.push_back(launch);
        return {4321, 987654, 0, 0};
    }
    void save(const epic::core::MenuHighScores&, const epic::core::MenuConfig&) override { ++saves; }

private:
    std::filesystem::path dump_;
    std::uint8_t key_ = 0x80;
    std::optional<epic::ui::KeyPress> press_;
    unsigned held_ = 0;
    unsigned waited_ = 0;
};

void require(const bool condition, const char* what) {
    if (!condition) {
        throw std::runtime_error(what);
    }
}

void run(const std::filesystem::path& root, const std::filesystem::path& dump) {
    const epic::core::DataDirectory data(root);
    ScriptedHost host(dump);
    epic::ui::MainMenu menu(host, data, {}, {});
    require(menu.table_count() == 13, "All thirteen tables must be listed");
    const auto last = epic::core::text_screen(data.read("END.PIN"));
    require(std::count(last.begin(), last.end(), '\n') == 25, "END.PIN fills a text screen");
    menu.on_place = [&](const MenuPlace place) { host.place = place; };
    menu.run();
    require(host.step == script.size(), "The menu ended before the script");

    require(host.launches.size() == 2, "One game and one demo");
    const auto& game = host.launches[0];
    require(game.table == 5 && game.players == 2 && !game.demo, "MAGIC with two players");
    require(game.options.balls == 3 && game.options.angle == 2 && game.options.sound && game.options.music,
            "The table options reach the table");
    require(game.sound_volume == 5 && game.music_volume == 0, "The volumes reach the table");
    require(host.launches[1].table == 1 && host.launches[1].demo, "The demo is the first table's");

    const auto& scores = menu.high_scores().table(4);
    const auto named = [](const epic::core::MenuHighScore& entry, const char* initials, const std::uint32_t score) {
        return std::memcmp(entry.initials.data(), initials, 3) == 0 && entry.score == score;
    };
    require(named(scores[0], "AC ", 987654) && named(scores[1], "Z  ", 4321), "The new scores have their initials");
    require(menu.config().slow_pc && !menu.config().music, "The options are kept");
    require(host.saves == 5, "Saved after the game, the initials and at the end");
    require(std::count(host.sounds.begin(), host.sounds.end(), 4) == 3, "A sound asks for each name");

    const auto digest = epic::core::hex_encode(host.hash.finish());
    std::cout << "menu: " << host.frames << " frames, " << host.sounds.size() << " sounds, " << digest << '\n';
    require(*expected_hash == '\0' || digest == expected_hash, "The pictures changed");
}

} // namespace

int main(const int argc, char* argv[]) {
    try {
        const std::filesystem::path root = argc > 1 ? argv[1] : EPIC_TEST_DATA_DIR;
        if (!std::filesystem::exists(root / "PINBALL.EXE")) {
            std::cout << "SKIP: no PINBALL.EXE\n";
            return skipped;
        }
        run(root, argc > 3 && std::string(argv[2]) == "--dump" ? argv[3] : "");
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "FAILED: " << error.what() << '\n';
        return 1;
    }
}
