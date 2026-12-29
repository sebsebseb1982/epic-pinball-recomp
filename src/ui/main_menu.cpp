#include "ui/main_menu.h"

#include "core/format_error.h"
#include "core/help_file.h"
#include "core/pcx.h"
#include "ui/help_viewer.h"

#include <algorithm>
#include <cstdio>
#include <stdexcept>
#include <utility>

namespace epic::ui {
namespace {

// Keyboard codes.
constexpr std::uint8_t escape_key = 0x01;
constexpr std::uint8_t backspace_key = 0x0e;
constexpr std::uint8_t enter_key = 0x1c;
constexpr std::uint8_t space_key = 0x39;
constexpr std::uint8_t f1_key = 0x3b;
constexpr std::uint8_t up_key = 0x48;
constexpr std::uint8_t left_key = 0x4b;
constexpr std::uint8_t down_key = 0x50;

constexpr unsigned repeat_delay = 20;
constexpr unsigned demo_delay = 900;
constexpr std::int16_t leaving = 0xab; // The dots leave at once; the sound comes two lines later.
constexpr std::size_t shareware_tables = 4; // Fewer programs than this: the ordering text on exit.

constexpr DotText::Window title_window{9, 0x139, 9, 0xc1};
constexpr DotText::Window menu_window{0x0f, 0x12f, 0x55, 0xbd};
constexpr DotText::Window table_window{0xa9, 0x139, 0x0b, 0xbd};

constexpr auto small = DotText::Font::small;
constexpr auto large = DotText::Font::large;
constexpr auto still = DotEffect::still;
constexpr auto scatter = DotEffect::scatter;

// Each line of a menu has four colours in turn, for its pulse.
constexpr DotText::Colours line_colours(const std::uint8_t first, const std::size_t line) {
    const auto colour = static_cast<std::uint8_t>(first + 4 * line);
    return {colour, static_cast<std::uint8_t>(colour + 3)};
}

core::ByteBuffer or_default(const core::ByteBuffer& file, const std::span<const std::byte> original) {
    return file.empty() ? core::ByteBuffer(original.begin(), original.end()) : file;
}

std::string numbered(const char* const format, const int number) {
    std::array<char, 24> name{};
    std::snprintf(name.data(), name.size(), format, number);
    return name.data();
}

// The first 200 rows of REG.DAT or of a table's picture.
core::PcxImage read_picture(const core::DataDirectory& data, const std::string& name) {
    auto picture = core::decode_pcx(data.read(name));
    if (picture.width != screen_width || picture.height < screen_height || !picture.has_palette) {
        throw core::FormatError(name + " must be a picture of at least 320x200 pixels with its palette");
    }
    picture.pixels.resize(screen_width * screen_height);
    return picture;
}

// "SOUND FX ***": the volume of a sound, or OFF.
std::string volume_text(const std::string& label, const unsigned volume, const bool on) {
    return label.substr(0, label.find('@')) + (on && volume != 0 ? std::string(volume, '*') : "OFF");
}

} // namespace

MainMenu::MainMenu(MenuHost& host, const core::DataDirectory& data, const core::ByteBuffer& high_scores,
                   const core::ByteBuffer& config)
    : host_(host), data_(data), intro_(data.read("INTRO.PIN")), program_(data.read("PINBALL.EXE")),
      scores_(or_default(high_scores, program_.default_high_scores())),
      config_(or_default(config, program_.default_config())), screen_(host), text_(intro_, program_.scatter()),
      pulse_(program_.pulse()), water_(program_.water()) {
    list_tables();
}

void MainMenu::enter(const MenuPlace place) {
    place_ = place;
    if (on_place) {
        on_place(place);
    }
}

// cs:03A1..0449: a table needs its name and its picture; its program may be missing.
void MainMenu::list_tables() {
    constexpr std::size_t name_size = 18;
    for (int number = 1; number <= 20; ++number) {
        const auto name_file = numbered("ID%d.DAT", number);
        if (data_.find(name_file) == nullptr || data_.find(numbered("EP%d.DAT", number)) == nullptr) {
            continue;
        }
        Table table;
        table.number = number;
        for (const auto byte : data_.read(name_file)) {
            if (table.name.size() == name_size || byte == std::byte{0}) {
                break;
            }
            table.name.push_back(std::to_integer<char>(byte));
        }
        table.playable = data_.find(numbered("EP%d.EXE", number)) != nullptr;
        playable_ += table.playable ? 1U : 0U;
        listed_.push_back(std::move(table));
    }
    if (playable_ == 0) {
        throw std::runtime_error(program_.text(0x0279)); // "NO GAMES TO PLAY".
    }
}

void MainMenu::save() { host_.save(scores_, config_); }

void MainMenu::sound(const int sample) {
    if (config_.sound_volume != 0) {
        host_.play_sound(sample);
    }
}

void MainMenu::frame() {
    screen_.flip();
    text_.move([this](const int sample) { sound(sample); });
    screen_.draw(text_);
}

bool MainMenu::key_ready(const std::uint8_t pressed) {
    if (released(pressed)) {
        key_delay_ = 0;
        return false;
    }
    if (key_delay_ != 0) {
        --key_delay_;
        return false;
    }
    return true;
}

void MainMenu::pulse(const std::size_t line) { // cs:4F1D.
    for (std::size_t index = 0; index < pulse_.size(); ++index) {
        auto& level = pulse_[index];
        screen_.set_colour(first_line_colour_ + 4 * line + index, level, level, level);
        level = static_cast<std::uint8_t>(level + 0x0f);
        if (level > 0x3f) {
            level = 3;
        }
    }
}

// Up to 66 frames. A key pressed after the last one was released ends them.
void MainMenu::leave_texts() {
    unsigned count = 0;
    bool was_released = false;
    for (;;) {
        frame();
        if (++count > 0x41) {
            break;
        }
        const bool up_now = released(key());
        if (was_released && !up_now) {
            break;
        }
        was_released = was_released || up_now;
    }
    text_.clear();
    for (unsigned rest = 0; rest < 3; ++rest) {
        frame();
    }
}

void MainMenu::leave_all(const std::size_t lines, const std::int16_t clock) {
    text_.set_clock(clock);
    text_.set_effects(lines, scatter);
    leave_texts();
}

void MainMenu::menu_picture() {
    screen_.draw_picture(intro_.picture(core::IntroFile::menu_entry));
    screen_.fade_in(intro_.palette(core::IntroFile::menu_entry));
}

void MainMenu::run() {
    try {
        screen_.reset();
        host_.start_sound(0, 0);
        host_.set_volumes(config_.music, config_.music_volume, config_.sound_volume);
        do {
            registration();
            title();
        } while (main_menu());
        if (playable_ < shareware_tables) {
            farewell();
        }
        screen_.fade_out();
    } catch (const MenuClosed&) {
        // The window was closed: the original has no such exit, so nothing more is shown.
    }
    host_.stop_sound();
    save();
}

// cs:0523..06E0. The original stops here without REG.DAT; the port goes on.
void MainMenu::registration() {
    constexpr std::size_t registered_tables = 3;
    if (playable_ < registered_tables || data_.find("REG.DAT") == nullptr) {
        return;
    }
    enter(MenuPlace::registration);
    const auto picture = read_picture(data_, "REG.DAT");
    screen_.draw_picture(picture.pixels);
    screen_.fade_in(picture.palette);
    for (unsigned count = 1;; ++count) {
        screen_.wait();
        if (count == 480) {
            break;
        }
        if (!released(key())) {
            while (!released(key())) {
                screen_.wait();
            }
            break;
        }
    }
    screen_.fade_out();
}

// cs:06E4..070F and cs:5260.
void MainMenu::title() {
    enter(MenuPlace::title);
    screen_.set_colours(0, 255, 0, 0, 0);
    screen_.clear();
    text_.set_window(title_window);
    screen_.set_colours(1, 0xfd, 0x3f, 0, 0);
    screen_.set_colour(DotText::ground, 0x0f, 0, 0);
    screen_.set_colour(0x11, 0x32, 0x32, 0);
    constexpr DotText::Colours red{0x10, 0x10};
    text_.start(large, program_.text(0x00), 0x6430, red, scatter);
    text_.append(small, program_.text(0x17), 0x7d6c, red);
    text_.set_effects({DotEffect::down, DotEffect::up});
    text_.set_clock(-200);
    screen_.sow_dots();
    for (unsigned count = 1;; ++count) {
        frame();
        if (count == 300) {
            text_.start(small, program_.text(0x20), 0x6418, red, DotEffect::down);
            text_.append(small, program_.text(0x38), 0xd4ba, red);
            text_.append(small, program_.text(0x4b), 0xe656, red);
            text_.set_clock(-400);
            text_.set_effects({DotEffect::up, DotEffect::left, DotEffect::right});
        } else if (count == 600) {
            text_.start_logo(0x11);
        } else if (count == 800) {
            text_.set_effect(0, scatter);
            text_.set_clock(0xa0);
        }
        if (count == 900 || !released(key())) {
            break;
        }
    }
    text_.clear();
    for (unsigned rest = 0; rest < 3; ++rest) {
        frame();
    }
    key_delay_ = repeat_delay;
}

void MainMenu::write_main_menu() { // cs:0755..07FF.
    text_.start(small, program_.text(0x120), 0x70e6, line_colours(0x41, 0), still); // BEGIN
    text_.append(small, program_.text(players_ == 1 ? 0x12e : 0x126), 0x827e, {0x45, 0x48});
    text_.append(small, program_.text(0x14f), 0x93e6, {0x49, 0x4c}); // READ THIS!
    text_.append(small, program_.text(0x142), 0xa566, {0x4d, 0x50}); // CREDITS
    text_.append(small, program_.text(0x13a), 0xb6e6, {0x51, 0x54}); // OPTIONS
    text_.append(small, program_.text(0x135), 0xc866, {0x55, 0x58}); // DEMO
    text_.append(small, program_.text(0x14a), 0xd9e6, {0x59, 0x5c}); // EXIT
    text_.append(small, std::to_string(players_), 0x8266, {0x45, 0x48});
    text_.set_effects(8, still);
}

bool MainMenu::main_menu() { // cs:0718..09F4.
    constexpr int last_line = 6;
    screen_.set_colours(1, 0xfe, 0, 0, 0);
    menu_picture();
    for (;;) { // cs:0733.
        enter(MenuPlace::main);
        selection_ = 0;
        text_.set_window(menu_window);
        for (bool stays = true; stays;) { // cs:0755.
            write_main_menu();
            sound(0);
            screen_.set_colours(0x40, 0x5c, 0x2b, 0x11, 0x0a);
            screen_.set_colours(0x49, 0x4c, 0x3f, 0x1b, 0x0f);
            for (bool rewrites = false; !rewrites;) { // cs:0838.
                frame();
                if (++idle_ == demo_delay) {
                    demo();
                    idle_ = 0;
                    return true;
                }
                pulse(static_cast<std::size_t>(selection_));
                const auto pressed = key();
                if (!key_ready(pressed)) {
                    continue;
                }
                idle_ = 0;
                if (pressed == escape_key) {
                    return false;
                }
                if (pressed == up_key || pressed == down_key) {
                    selection_ = (selection_ + (pressed == up_key ? last_line : 1)) % (last_line + 1);
                    key_delay_ = repeat_delay;
                    rewrites = true;
                    continue;
                }
                if (pressed != enter_key && pressed != space_key) {
                    continue;
                }
                text_.set_clock(leaving);
                text_.set_effects({DotEffect::up, scatter, scatter, scatter, scatter, scatter, DotEffect::down,
                                   DotEffect::left});
                leave_texts();
                rewrites = true;
                switch (selection_) {
                case 0:
                    table_list();
                    stays = false;
                    break;
                case 1: players_ = players_ % 4 + 1; break;
                case 2:
                    read_help("ORDER.TFP");
                    screen_.set_colours(1, 0xfe, 0, 0, 0);
                    menu_picture();
                    stays = false;
                    break;
                case 3:
                    credits();
                    stays = false;
                    break;
                case 4:
                    options();
                    stays = false;
                    break;
                case 5: demo(); return true;
                default: return false;
                }
            }
        }
    }
}

void MainMenu::demo() { // cs:4EB2.
    screen_.fade_out();
    play(listed_.front(), true);
}

void MainMenu::table_list() { // cs:1A40.
    constexpr std::size_t shown_tables = 4;
    selection_ = 0;
    std::size_t first = 0;
    key_delay_ = 30;
    for (;;) { // cs:1A9E.
        enter(MenuPlace::tables);
        text_.start(small, program_.text(0x28d), 0x70d0, {0x5f, 0x5f}, still); // SELECT A TABLE
        text_.set_effects(9, still);
        const std::size_t count = std::min(shown_tables, listed_.size() - first);
        for (std::size_t line = 0; line < count; ++line) {
            text_.append(small, listed_[first + line].name, static_cast<std::uint16_t>(0x89b0 + line * 0x1180),
                         line_colours(0x41, line));
        }
        if (first != 0) {
            text_.append(large, program_.text(0x29c), 0x8994, {0x40, 0x40});
        }
        if (first + shown_tables < listed_.size()) {
            text_.append(large, program_.text(0x29e), 0xb914, {0x40, 0x40});
        }
        text_.append(small, program_.text(0x2c3), 0xdc3a, {0x40, 0x40}); // PRESS ESC TO EXIT
        for (bool rewrites = false; !rewrites;) { // cs:1B90.
            sound(0);
            screen_.set_colours(0x40, 0x58, 0x08, 0x1c, 0x2c);
            for (std::size_t line = 0; line < count; ++line) {
                if (!listed_[first + line].playable) {
                    screen_.set_colours(0x41 + 4 * line, 0x44 + 4 * line, 0x03, 0x0d, 0x14);
                }
            }
            screen_.set_colour(0x5f, 0x2a, 0x2a, 0x34);
            screen_.set_colour(0x40, 0x1e, 0x1e, 0x24);
            for (bool repaints = false; !repaints && !rewrites;) { // cs:1BFC.
                frame();
                pulse(static_cast<std::size_t>(selection_));
                const auto pressed = key();
                if (!key_ready(pressed)) {
                    continue;
                }
                if (pressed == up_key) {
                    key_delay_ = repeat_delay;
                    if (selection_ == 0 && first != 0) {
                        --first;
                        rewrites = true;
                    } else {
                        selection_ = std::max(selection_ - 1, 0);
                        repaints = true;
                    }
                } else if (pressed == down_key) {
                    const auto line = static_cast<std::size_t>(selection_);
                    if (line + 1 < shown_tables) {
                        selection_ += line + 1 < listed_.size() ? 1 : 0;
                        key_delay_ = repeat_delay;
                        repaints = true;
                    } else if (first + shown_tables < listed_.size()) {
                        ++first;
                        key_delay_ = repeat_delay;
                        rewrites = true;
                    }
                } else if (pressed == enter_key || pressed == space_key) {
                    page_selection_ = 0;
                    text_.set_clock(leaving);
                    text_.set_effects({DotEffect::up, DotEffect::left, DotEffect::left, DotEffect::left,
                                       DotEffect::left, DotEffect::left, DotEffect::down, DotEffect::down,
                                       DotEffect::down});
                    leave_texts();
                    const auto kept = selection_;
                    table_page(first + static_cast<std::size_t>(selection_));
                    selection_ = kept;
                    first_line_colour_ = 0x41;
                    text_.set_window(menu_window);
                    key_delay_ = 30;
                    rewrites = true;
                } else if (pressed == escape_key) {
                    leave_all(9, leaving);
                    return;
                }
            }
        }
    }
}

void MainMenu::open_table(const Table& table) { // cs:1D47..1ECC.
    const auto picture = read_picture(data_, numbered("EP%d.DAT", table.number));
    text_.set_window(table_window);
    screen_.fade_out();
    screen_.draw_picture(picture.pixels);
    screen_.fade_in(picture.palette);
}

bool MainMenu::find_unnamed_score() { // cs:1F0F.
    const auto& scores = scores_.table(table_index_);
    for (std::size_t entry = 0; entry < 3; ++entry) {
        if (scores[entry].unnamed()) {
            unnamed_ = entry;
            return true;
        }
    }
    return false;
}

void MainMenu::write_high_scores() { // cs:4F6B.
    constexpr std::uint16_t first_position = 0x32b0 + 0x28;
    constexpr std::uint16_t entry_height = 0x28 + 0x13d8 + 0x1400;
    const auto& scores = scores_.table(table_index_);
    for (std::size_t entry = 0; entry < 3; ++entry) {
        const auto position = static_cast<std::uint16_t>(first_position + entry * entry_height);
        const bool typed = initial_ != 0 && entry == unnamed_;
        const std::string initials(scores[entry].initials.begin(), scores[entry].initials.begin() + 3);
        text_.append(large, initials, position, typed ? DotText::Colours{1, 1} : DotText::Colours{2, 2});
        const auto digits = std::to_string(scores[entry].score);
        const auto number = static_cast<std::uint16_t>(position + 0x13d8 + 6 * (11 - digits.size()));
        text_.append(small, digits, number, typed ? DotText::Colours{1, 1} : DotText::Colours{2, 2});
        if (typed) {
            const auto cursor = static_cast<std::uint16_t>(position + 0x13d8 + 0x10 * (std::min(initial_, 3U) - 1U) - 0x1158);
            text_.append(large, program_.text(0x303), cursor, {1, 1});
        }
    }
}

void MainMenu::write_table_page(const Table& table) { // cs:1F56..207B.
    if (initial_ != 0) {
        text_.start(small, program_.text(0x15c), 0xcdb4, {8, 8}, still);
        text_.append(small, program_.text(0x167), 0xdf38, {8, 8});
    } else {
        text_.start(small, program_.text(0x2d5), 0xb234, line_colours(0xd3, 0), still); // PLAY GAME
        text_.append(small, program_.text(0xc3), 0xc134, line_colours(0xd3, 1));        // RULES
        text_.append(small, program_.text(0x13a), 0xd034, line_colours(0xd3, 2));       // OPTIONS
        text_.append(small, program_.text(0x2df), 0xdf34, line_colours(0xd3, 3));       // EXIT
    }
    first_line_colour_ = 0xd3;
    // Only the first word of the name.
    const auto begin = std::min(table.name.find_first_not_of(' '), table.name.size());
    const auto word = table.name.substr(begin, table.name.find(' ', begin) - begin);
    text_.append(large, word, static_cast<std::uint16_t>(0x1272 - 8 * word.size()), {8, 8});
    write_high_scores();
    text_.set_effects(13, still);
}

void MainMenu::type_initial(const std::uint8_t pressed) { // cs:2104..21D8.
    auto& initials = scores_.table(table_index_)[unnamed_].initials;
    if (pressed == escape_key || pressed == enter_key) {
        // With three question marks left, the page asks again at once.
        initial_ = 0;
        key_delay_ = 25;
        save(); // Port addition, as after a game.
    } else if (pressed == left_key || pressed == backspace_key) {
        --initial_;
        initials[initial_ - 1] = program_.key_character(escape_key); // A space.
        key_delay_ = repeat_delay;
    } else {
        initials[initial_ - 1] = program_.key_character(pressed);
        ++initial_;
        key_delay_ = repeat_delay;
        if (initial_ == 2) {
            for (std::size_t rest = 1; rest < 3; ++rest) {
                if (initials[rest] == '?') {
                    initials[rest] = ' ';
                }
            }
        }
    }
}

void MainMenu::table_page(const std::size_t index) { // cs:1D0A..24D1.
    constexpr int last_line = 3;
    const Table& table = listed_[index];
    table_index_ = static_cast<std::size_t>(table.number - 1);
    open_table(table);
    for (;;) { // cs:1ECF.
        bool leaves = false;
        if (!table.playable) {
            enter(MenuPlace::ordering);
            ordering(5, true);
            page_selection_ = last_line;
            leaves = true;
        } else {
            if (initial_ == 0 && find_unnamed_score()) {
                initial_ = 1;
                sound(4);
            }
            host_.typing_initials(initial_ != 0);
            enter(initial_ != 0 ? MenuPlace::initials : MenuPlace::table_page);
            write_table_page(table);
        }
        for (bool rewrites = false; !leaves && !rewrites;) { // cs:2081.
            if (initial_ == 0) {
                sound(0);
            }
            screen_.set_colours(0xd3, 0xe4, 0x32, 0x0f, 0x0f);
            screen_.set_colour(DotText::ground, 0x10, 0, 0);
            for (bool repaints = false; !leaves && !rewrites && !repaints;) { // cs:20B3.
                if (table.number == 8) {
                    ripple();
                }
                frame();
                pulse(static_cast<std::size_t>(page_selection_));
                const auto pressed = key();
                if (!key_ready(pressed)) {
                    continue;
                }
                if (initial_ != 0) {
                    const bool erases = pressed == left_key || pressed == backspace_key;
                    const bool ends = pressed == escape_key || pressed == enter_key;
                    if (ends || (erases && initial_ > 1) || (!erases && pressed <= space_key && initial_ < 4)) {
                        type_initial(pressed);
                        rewrites = true;
                    }
                } else if (pressed == up_key || pressed == down_key) {
                    page_selection_ = (page_selection_ + (pressed == up_key ? last_line : 1)) % (last_line + 1);
                    key_delay_ = repeat_delay;
                    repaints = true;
                } else if (pressed == escape_key) {
                    page_selection_ = last_line;
                    leaves = true;
                } else if (pressed == enter_key || pressed == space_key) {
                    leaves = true;
                }
            }
        }
        if (!leaves) {
            continue;
        }
        leave_all(13, leaving); // cs:2233.
        key_delay_ = repeat_delay;
        switch (page_selection_) {
        case 0:
            play(table, false);
            open_table(table);
            break;
        case 1: {
            const auto rules = numbered("PIN%02d.TFP", table.number);
            if (data_.find(rules) != nullptr) {
                read_help(rules);
                open_table(table);
            } else { // cs:23E5.
                enter(MenuPlace::ordering);
                ordering(1, false);
                text_.set_effects(9, scatter);
                leave_texts();
            }
            break;
        }
        case 2: table_options(table_index_); break;
        default:
            screen_.fade_out();
            menu_picture();
            return;
        }
    }
}

// cs:251B: ENIGMA's page moves 64 colours by one every fourth frame.
void MainMenu::ripple() {
    if (++water_clock_ != 4) {
        return;
    }
    water_clock_ = 0;
    for (std::size_t colour = 0; colour < water_.size() / 3; ++colour) {
        screen_.set_colour(0x70 + colour, static_cast<std::uint8_t>(water_[3 * colour] >> 2U),
                           static_cast<std::uint8_t>(water_[3 * colour + 1] >> 2U),
                           static_cast<std::uint8_t>(water_[3 * colour + 2] >> 2U));
    }
    std::rotate(water_.begin(), water_.end() - 3, water_.end());
}

// cs:3BA6 waits for a release, then for a key; cs:23E5 for a key only.
void MainMenu::ordering(const std::uint8_t colour, const bool after_release) {
    struct Line {
        std::uint16_t text;
        std::uint16_t position;
    };
    constexpr std::array<Line, 9> lines{{{0x67, 0x1eb6}, {0x72, 0x352a}, {0x7f, 0x4bb2}, {0x8b, 0x6230}, {0x97, 0x78aa},
                                         {0xa4, 0x8f36}, {0xaf, 0xa5da}, {0xb4, 0xbc5a}, {0xb9, 0xd2bc}}};
    text_.start(small, program_.text(lines[0].text), lines[0].position, {colour, colour}, still);
    for (std::size_t line = 1; line < lines.size(); ++line) {
        text_.append(small, program_.text(lines[line].text), lines[line].position, {colour, colour});
    }
    text_.set_effects(9, still);
    for (bool was_released = !after_release;;) {
        if (after_release && table_index_ == 7) {
            ripple();
        }
        frame();
        const bool up_now = released(key());
        if (was_released && !up_now) {
            return;
        }
        was_released = was_released || up_now;
    }
}

void MainMenu::table_options(const std::size_t index) { // cs:44EE.
    constexpr int last_line = 4;
    enter(MenuPlace::table_options);
    auto table = config_.table(index);
    const auto kept = page_selection_;
    page_selection_ = 0;
    bool stays = true;
    while (stays) { // cs:45D2.
        const auto balls = std::string(1, static_cast<char>('0' + table.balls)) + program_.text(0x10d).substr(1);
        const auto angle = (table.angle == 0 ? "LOW " : table.angle == 1 ? "NORM" : "HIGH") + program_.text(0x115).substr(4);
        const auto switched = [&](const std::uint16_t offset, const bool on) { // "MUSIC OFF".
            const auto label = program_.text(offset);
            return label.substr(0, label.find(" O") + 2) + (on ? "N " : "FF");
        };
        text_.start(large, program_.text(0xc9), 0x2b3e, {1, 1}, still); // OPTIONS
        text_.append(small, balls, 0x582c, line_colours(0xd3, 0));
        text_.append(small, angle, 0x712c, line_colours(0xd3, 1));
        text_.append(small, switched(0xdb, table.sound), 0x8a2c, line_colours(0xd3, 2));
        text_.append(small, switched(0xd1, table.music), 0xa32c, line_colours(0xd3, 3));
        text_.append(small, program_.text(0x2df), 0xbc2c, line_colours(0xd3, 4)); // EXIT
        text_.set_effects(9, still);
        for (bool rewrites = false; stays && !rewrites;) { // cs:46A9.
            sound(0);
            screen_.set_colours(0xd3, 0xe6, 0x32, 0x0f, 0x0f);
            for (bool repaints = false; stays && !rewrites && !repaints;) { // cs:46C5.
                frame();
                pulse(static_cast<std::size_t>(page_selection_));
                const auto pressed = key();
                if (!key_ready(pressed)) {
                    continue;
                }
                if (pressed == up_key || pressed == down_key) {
                    page_selection_ = (page_selection_ + (pressed == up_key ? last_line : 1)) % (last_line + 1);
                    key_delay_ = repeat_delay;
                    repaints = true;
                } else if (pressed == f1_key) {
                    table.balls = 6;
                    rewrites = true;
                } else if (pressed == escape_key) {
                    stays = false;
                } else if (pressed == enter_key || pressed == space_key) {
                    switch (page_selection_) {
                    case 0: table.balls = table.balls == 3 ? 5 : 3; break;
                    case 1: table.angle = table.angle > 1 ? std::uint8_t{0} : static_cast<std::uint8_t>(table.angle + 1); break;
                    case 2: table.sound = !table.sound; break;
                    case 3: table.music = !table.music; break;
                    default: stays = false; break;
                    }
                    if (stays) {
                        key_delay_ = repeat_delay;
                        rewrites = true;
                    }
                }
            }
        }
    }
    leave_all(8, 0xaa); // cs:4880.
    if (page_selection_ == last_line) { // Escape on another line forgets the changes.
        config_.set_table(index, table);
    }
    page_selection_ = kept;
}

void MainMenu::options() { // cs:490E.
    constexpr int last_line = 3;
    enter(MenuPlace::options);
    const auto kept = page_selection_;
    page_selection_ = 0;
    bool stays = true;
    while (stays) { // cs:4924.
        text_.start(large, program_.text(0xc9), 0x70ec, {1, 1}, still); // OPTIONS
        text_.append(small, program_.text(config_.slow_pc ? 0x25f : 0x267), 0x9660, line_colours(0x41, 0));
        text_.append(small, volume_text(program_.text(0xf9), config_.sound_volume, true), 0xa7e0, line_colours(0x41, 1));
        text_.append(small, volume_text(program_.text(0xe8), config_.music_volume, config_.music), 0xb960,
                     line_colours(0x41, 2));
        text_.append(small, program_.text(0x2df), 0xcd60, line_colours(0x41, 3)); // EXIT
        text_.set_effects(7, still);
        for (bool rewrites = false; stays && !rewrites;) { // cs:4A57.
            sound(0);
            screen_.set_colours(0x40, 0x54, 0x32, 0x0f, 0x0f);
            for (bool repaints = false; stays && !rewrites && !repaints;) { // cs:4A73.
                frame();
                pulse(static_cast<std::size_t>(page_selection_));
                const auto pressed = key();
                if (!key_ready(pressed)) {
                    continue;
                }
                if (pressed == up_key || pressed == down_key) {
                    page_selection_ = (page_selection_ + (pressed == up_key ? last_line : 1)) % (last_line + 1);
                    key_delay_ = repeat_delay;
                    repaints = true;
                } else if (pressed == escape_key) {
                    stays = false;
                } else if (pressed == enter_key || pressed == space_key) {
                    constexpr unsigned steps = core::MenuConfig::maximum_volume + 1;
                    switch (page_selection_) {
                    case 0: config_.slow_pc = !config_.slow_pc; break;
                    case 1: config_.sound_volume = (config_.sound_volume + 1) % steps; break;
                    case 2:
                        config_.music_volume = config_.music ? (config_.music_volume + 1) % steps : 1;
                        config_.music = config_.music_volume != 0;
                        break;
                    default: stays = false; break;
                    }
                    if (stays) {
                        host_.set_volumes(config_.music, config_.music_volume, config_.sound_volume);
                        key_delay_ = repeat_delay;
                        rewrites = true;
                    }
                }
            }
        }
    }
    leave_all(8, 0xaa); // cs:4BE9.
    page_selection_ = kept;
}

void MainMenu::credits() { // cs:4C37.
    enter(MenuPlace::credits);
    constexpr DotText::Colours colours{0x10, 0x14};
    const auto write = [&](const DotEffect effect, const std::uint16_t first, const std::uint16_t position) {
        text_.start(small, program_.text(first), position, colours, effect);
    };
    const auto add = [&](const std::uint16_t offset, const std::uint16_t position) {
        text_.append(small, program_.text(offset), position, colours);
    };
    for (unsigned count = 1;; ++count) {
        frame();
        switch (count) {
        case 0x00a: // DESIGN
            write(DotEffect::up, 0x170, 0x89f0);
            add(0x177, 0xa2d2);
            add(0x185, 0xbbd8);
            text_.set_effect(1, DotEffect::down);
            break;
        case 0x0c8: // PRODUCER
            write(scatter, 0x192, 0x9660);
            add(0x19b, 0xaf6a);
            text_.set_effect(1, scatter);
            break;
        case 0x190: // MUSIC
            write(DotEffect::up, 0x1c9, 0x9678);
            add(0x1cf, 0xaf58);
            text_.set_effect(1, DotEffect::down);
            break;
        case 0x258: // CODE
            write(DotEffect::up, 0x1dc, 0x8a00);
            add(0x1e1, 0xa2d2);
            add(0x1ef, 0xbbd2);
            text_.set_effect(1, DotEffect::left);
            text_.set_effect(2, DotEffect::right);
            break;
        case 0x320: // ARTWORK
            write(scatter, 0x1fd, 0x70e8);
            add(0x205, 0x89d2);
            add(0x213, 0xa2d8);
            add(0x220, 0xbbba);
            add(0x232, 0xd4d2);
            for (std::size_t line = 1; line < 5; ++line) {
                text_.set_effect(line, scatter);
            }
            break;
        case 0x3e8: // CONSULTANT/DESIGN
            write(scatter, 0x23f, 0x9618);
            add(0x251, 0xaf52);
            text_.set_effect(1, DotEffect::right);
            break;
        // The clock starts again, which keeps the text on the screen.
        case 0x032:
        case 0x0fa:
        case 0x28a:
        case 0x339:
        case 0x352:
        case 0x36b:
        case 0x384:
        case 0x39d:
        case 0x41a: text_.set_clock(1); break;
        case 0x4b0: count = 0; break;
        default: break;
        }
        if (!released(key())) {
            break;
        }
    }
    text_.set_effects(3, scatter);
    text_.set_clock(0xb4);
    for (unsigned rest = 0; rest < 0x28; ++rest) {
        frame();
    }
}

void MainMenu::read_help(const std::string& name) { // cs:4411.
    screen_.fade_out();
    screen_.clear();
    if (data_.find("ORDER.EXE") != nullptr && data_.find(name) != nullptr) {
        enter(MenuPlace::help);
        const core::HelpFile file(data_.read(name));
        HelpViewer viewer(host_, data_, file, read_dissolve_order(data_.read("ORDER.EXE")));
        viewer.run();
    }
    screen_.reset();
    host_.stop_sound();
    host_.start_sound(0, 0);
    host_.set_volumes(config_.music, config_.music_volume, config_.sound_volume);
}

void MainMenu::play(const Table& table, const bool demo) { // cs:3C7F.
    table_index_ = static_cast<std::size_t>(table.number - 1);
    if (!table.playable) { // The demo only.
        ordering(5, true);
        return;
    }
    screen_.fade_out();
    TableLaunch launch;
    launch.table = table.number;
    launch.players = demo ? 1 : players_;
    launch.demo = demo;
    launch.options = config_.table(table_index_);
    launch.music_volume = config_.music_volume;
    launch.sound_volume = config_.sound_volume;
    host_.stop_sound();
    const auto scores = host_.play_table(launch);
    if (!demo) {
        for (const auto score : scores) {
            scores_.insert(table_index_, score);
        }
        save(); // Port addition: the original only writes its files on exit.
    }
    host_.start_sound(0, 0);
    host_.set_volumes(config_.music, config_.music_volume, config_.sound_volume);
    screen_.reset();
}

// cs:25CB: the shareware text, whose coloured letters climb from the bottom of the screen.
void MainMenu::farewell() {
    constexpr std::size_t rows = 65536 / 80; // The whole video memory.
    constexpr std::size_t first_row = 0x20;
    constexpr std::size_t loop_row = 0x1e0;
    constexpr std::size_t copy_distance = loop_row - first_row;
    constexpr std::size_t line_letters = 16;
    constexpr std::size_t line_frames = 0x20;
    constexpr std::size_t letter_width = core::IntroFile::big_letter_width;
    constexpr std::size_t letter_height = core::IntroFile::big_letter_height;

    enter(MenuPlace::farewell);
    screen_.fade_out();
    screen_.clear();
    screen_.fade_in(intro_.palette(core::IntroFile::big_letters_entry));
    host_.stop_sound();
    host_.start_sound(5, 30); // The shareware disk's own song.
    host_.set_volumes(config_.music, config_.music_volume, config_.sound_volume);

    std::vector<std::uint8_t> memory(rows * screen_width);
    const auto erase = [&](const std::size_t row, const std::size_t count) {
        const auto begin = memory.begin() + static_cast<std::ptrdiff_t>(std::min(row, rows) * screen_width);
        const auto end = memory.begin() + static_cast<std::ptrdiff_t>(std::min(row + count, rows) * screen_width);
        std::fill(begin, end, std::uint8_t{0});
    };
    const auto draw = [&](const std::size_t letter, const std::uint8_t colours, const std::size_t x, const std::size_t y) {
        for (std::size_t row = 0; row < letter_height; ++row) {
            for (std::size_t column = 0; column < letter_width; ++column) {
                memory.at((y + row) * screen_width + x + column) = letter < core::IntroFile::big_letter_count
                    ? static_cast<std::uint8_t>(intro_.big_letter(letter)[row * letter_width + column] + colours)
                    : std::uint8_t{0};
            }
        }
    };
    const auto show = [&](const std::size_t row) {
        std::copy_n(memory.begin() + static_cast<std::ptrdiff_t>(row * screen_width), screen_width * screen_height,
                    screen_.shown_page().begin());
        screen_.wait();
    };

    const auto& text = program_.farewell();
    std::size_t at = 0;
    std::size_t margin = 0;
    std::uint8_t colours = 0;
    std::size_t row = first_row;
    std::size_t step = 0;
    for (unsigned count = 1; count < 0x32 || released(key()); ++count) {
        show(row);
        if (step < line_letters) {
            for (; text[at] <= 4; ++at) {
                if (text[at] < 4) {
                    colours = static_cast<std::uint8_t>(text[at] << 6U);
                } else {
                    const auto end = std::find(text.begin() + static_cast<std::ptrdiff_t>(at) + 1, text.end(), '^');
                    const auto letters = static_cast<std::size_t>(end - text.begin()) - at - 1;
                    margin = screen_width / 2 - std::min(letters * letter_width / 2, screen_width / 2);
                }
            }
            unsigned letter = text[at];
            if (letter == 0xff) {
                for (unsigned rest = 0; rest < 180; ++rest) {
                    screen_.wait();
                }
                return;
            }
            ++at;
            switch (letter) { // cs:26E6.
            case '.': letter = 0x5b; break;
            case '\'': letter = 0x5c; break;
            case ',': letter = 0x3b + 4; break;
            case '+': letter = 0x3a + 4; break;
            case '$': letter = 0x3c + 4; break;
            case '^': letter = ' '; break;
            default: letter += letter < 'A' ? 4 : 0; break;
            }
            const std::size_t index = letter >= 0x34 ? letter - 0x34 : core::IntroFile::big_letter_count;
            const std::size_t x = step * letter_width + margin;
            if (x < screen_width) {
                const std::size_t y = row + 0xe0 - step;
                draw(index, colours, x, y);
                if (row >= 0x100) {
                    draw(index, colours, x, y - copy_distance);
                }
            }
        }
        row = row + 1 >= loop_row ? first_row : row + 1;
        ++step;
        if (step == 0x1e) {
            erase(row - first_row, 34);
        } else if (step == 0x1f) {
            erase(row + 0x100, 33);
        } else if (step == line_frames) {
            step = 0;
            margin = 0;
        }
    }
}

} // namespace epic::ui
