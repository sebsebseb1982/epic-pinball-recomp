#pragma once

#include "core/data_locator.h"
#include "core/intro_file.h"
#include "core/menu_program.h"
#include "core/menu_state.h"
#include "ui/dot_text.h"
#include "ui/menu_host.h"
#include "ui/menu_screen.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace epic::ui {

// Where the menu is, for the tests and for the host's window title.
enum class MenuPlace {
    registration,
    title,
    main,
    tables,
    table_page,
    initials,
    table_options,
    options,
    credits,
    ordering,
    help,
    farewell,
};

// The original's menu, PINBALL.EXE: title, main menu, list and page of the tables, options,
// credits and high scores. Its texts and pictures come from the user's files. The program is
// written as the original is, as a sequence that waits for each retrace through the host.
class MainMenu {
public:
    // The two files are HISCORE.PIN and CONFIG.PIN; empty ones mean the program's own values.
    MainMenu(MenuHost& host, const core::DataDirectory& data, const core::ByteBuffer& high_scores,
             const core::ByteBuffer& config);

    // From the registration picture to the exit. Saves whatever the way out.
    void run();

    const core::MenuHighScores& high_scores() const noexcept { return scores_; }
    const core::MenuConfig& config() const noexcept { return config_; }
    std::size_t table_count() const noexcept { return listed_.size(); }
    MenuPlace place() const noexcept { return place_; }
    std::function<void(MenuPlace)> on_place;

private:
    struct Table {
        int number = 0;
        std::string name;      // As in IDn.DAT, with its final spaces.
        bool playable = false; // EPn.EXE is there.
    };

    void enter(MenuPlace place);
    void list_tables();

    void registration();
    void title();
    bool main_menu(); // False: the player leaves. True: start again from the title.
    void write_main_menu();
    void table_list();
    void table_page(std::size_t index);
    void open_table(const Table& table);
    void write_table_page(const Table& table);
    void write_high_scores();
    bool find_unnamed_score();
    void type_initial(std::uint8_t key);
    void table_options(std::size_t index);
    void options();
    void credits();
    void ordering(std::uint8_t colour, bool after_release);
    void read_help(const std::string& name);
    void demo();
    void ripple(); // ENIGMA's page.
    void farewell();

    void play(const Table& table, bool demo);
    void menu_picture();
    void leave_texts(); // cs:2591.
    void leave_all(std::size_t lines, std::int16_t clock);
    void frame();       // Flip, move the dots, draw them.
    void pulse(std::size_t line);
    void sound(int sample);
    void save();

    std::uint8_t key() { return host_.key(); }
    static bool released(const std::uint8_t key) noexcept { return key >= 0x80; }
    // A held key repeats after a delay, and at once after a release.
    bool key_ready(std::uint8_t key);

    MenuHost& host_;
    const core::DataDirectory& data_;
    core::IntroFile intro_;
    core::MenuProgram program_;
    core::MenuHighScores scores_;
    core::MenuConfig config_;
    MenuScreen screen_;
    DotText text_;

    std::vector<Table> listed_;
    std::size_t playable_ = 0;
    MenuPlace place_ = MenuPlace::registration;

    unsigned players_ = 1;
    int selection_ = 0;      // cs:6C5E.
    int page_selection_ = 0; // cs:6C61.
    unsigned key_delay_ = 0;
    unsigned idle_ = 0;
    std::array<std::uint8_t, 4> pulse_{};
    std::uint8_t first_line_colour_ = 0x41;
    std::size_t table_index_ = 0; // cs:6C5C: from 0.
    unsigned initial_ = 0;        // 1..4 while the initials are typed.
    std::size_t unnamed_ = 0;     // Which of the three scores shown.
    std::array<std::uint8_t, 192> water_{};
    unsigned water_clock_ = 0;
};

} // namespace epic::ui
