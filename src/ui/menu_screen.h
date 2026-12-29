#pragma once

#include "ui/dot_text.h"
#include "ui/menu_host.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace epic::ui {

// The menu's display: two 320x200 pages, the palette and its fades.
class MenuScreen {
public:
    explicit MenuScreen(MenuHost& host) : host_(host) {}

    void reset();                                       // cs:5E5B: black palette, empty pages.
    void clear();                                       // Both pages.
    void draw_picture(std::span<const std::uint8_t> pixels); // On both pages.
    void sow_dots(); // cs:5337: a dot of DotText::ground on every second pixel.

    void set_colour(std::size_t index, std::uint8_t red, std::uint8_t green, std::uint8_t blue);
    void set_colours(std::size_t first, std::size_t last, std::uint8_t red, std::uint8_t green, std::uint8_t blue);

    // One retrace, then the other page: the next text goes to the page that was shown.
    void flip();
    void wait();
    void draw(const DotText& text) { text.draw(pages_[1U - shown_], drawn_[1U - shown_]); }
    std::span<std::uint8_t> shown_page() { return pages_[shown_]; }

    // Twenty steps from black towards a palette of eight bits per component (cs:433E), and
    // thirty to black from where that fade had ended, whatever was changed since (cs:43BB).
    void fade_in(const std::array<std::uint8_t, 768>& target);
    void fade_out();

private:
    MenuHost& host_;
    std::array<std::vector<std::uint8_t>, 2> pages_{std::vector<std::uint8_t>(screen_width * screen_height),
                                                    std::vector<std::uint8_t>(screen_width * screen_height)};
    std::array<std::vector<std::uint16_t>, 2> drawn_{};
    std::size_t shown_ = 0;
    std::array<std::uint8_t, 768> faded_{};
    Picture picture_{};
};

} // namespace epic::ui
