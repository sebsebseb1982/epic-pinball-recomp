#pragma once

#include "core/data_locator.h"
#include "core/help_file.h"
#include "ui/menu_host.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <span>
#include <vector>

namespace epic::ui {

// The pages behind READ THIS! and RULES: the original's separate viewer, ORDER.EXE, on a .TFP
// file. Its operations are read one by one, as cs:0B44 does. Those that no file of the game
// uses are refused.
class HelpViewer {
public:
    // dissolve is the order of the 4000 cells of that transition, read from ORDER.EXE.
    HelpViewer(MenuHost& host, const core::DataDirectory& data, const core::HelpFile& file,
               std::vector<std::uint16_t> dissolve);

    void run(); // Until the reader leaves.
    std::size_t page() const noexcept { return page_; }
    std::function<void(std::size_t)> on_page; // For tests: a page is on the screen.

private:
    enum class Transition : std::uint8_t { none = 0, scroll = 1, fade = 2, wipe = 3, dissolve = 4 };
    struct MenuItem {
        char key = 0;
        std::uint8_t first_colour = 0;
        std::uint8_t last_colour = 0;
        std::size_t page = 0;
    };

    static constexpr std::size_t view_rows = screen_height;
    static constexpr std::size_t row_count = 3 * view_rows; // Two pages and a working area.

    void render();
    void show();
    void press(const KeyPress& key, bool& leaves);
    void press_in_menu(const KeyPress& key);
    void press_in_text(const KeyPress& key);
    void go_to(std::size_t page, Transition transition);
    void select(std::size_t item);
    void pulse();

    void draw_image(const core::HelpImage& image, std::size_t x, std::size_t y);
    void draw_picture_file(std::size_t number);
    void draw_character(std::uint8_t character);
    void draw_number(std::size_t number);
    void load_palette(std::size_t first, std::size_t end);

    std::span<std::uint8_t> view(std::size_t row);
    void copy_view(std::size_t from, std::size_t to);
    void refresh(std::size_t first_row);
    void scroll();
    void fade();
    void dissolve();

    MenuHost& host_;
    const core::DataDirectory& data_;
    const core::HelpFile& file_;
    std::vector<std::uint16_t> dissolve_order_;

    std::vector<std::uint8_t> rows_ = std::vector<std::uint8_t>(row_count * screen_width);
    std::size_t drawn_row_ = view_rows; // Where the next page is drawn.
    std::size_t shown_row_ = 0;
    std::array<std::uint8_t, 768> page_palette_{};
    Picture picture_{};

    std::size_t page_ = 1;
    bool changed_ = true;
    bool leave_after_page_ = false;
    Transition transition_ = Transition::scroll;
    bool forward_ = false;

    // Text.
    std::size_t font_ = 1;
    std::uint8_t text_colour_ = 0xff;
    std::size_t text_x_ = 0;
    std::size_t line_x_ = 0;
    std::uint8_t text_y_ = 0;
    std::uint8_t character_gap_ = 0;
    std::uint8_t line_gap_ = 0;

    // Where the page leads.
    std::size_t previous_page_ = 0;
    std::size_t next_page_ = 0;
    Transition previous_transition_ = Transition::fade;
    Transition next_transition_ = Transition::fade;
    bool has_escape_page_ = false; // Never cleared by the original.
    std::size_t escape_page_ = 1;
    Transition escape_transition_ = Transition::none;
    std::size_t last_menu_page_ = 1;

    std::vector<MenuItem> items_;
    std::size_t item_ = 1; // From 1; kept from one menu page to the next.
    std::size_t kept_item_ = 1;
    bool pulse_falls_ = false;
    std::uint8_t pulse_ = 8;
    std::uint8_t pulse_first_ = 0;
    std::uint8_t pulse_last_ = 0;
};

// The table at ds:0717 of ORDER.EXE.
std::vector<std::uint16_t> read_dissolve_order(std::span<const std::byte> order_exe);

} // namespace epic::ui
