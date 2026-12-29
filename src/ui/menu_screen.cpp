#include "ui/menu_screen.h"

#include <algorithm>
#include <stdexcept>

namespace epic::ui {

void MenuScreen::reset() {
    picture_.palette.fill(0);
    clear();
    shown_ = 0;
}

void MenuScreen::clear() {
    for (auto& page : pages_) {
        std::fill(page.begin(), page.end(), std::uint8_t{0});
    }
}

void MenuScreen::draw_picture(const std::span<const std::uint8_t> pixels) {
    if (pixels.size() != screen_width * screen_height) {
        throw std::invalid_argument("A menu picture has 320x200 pixels");
    }
    for (auto& page : pages_) {
        std::copy(pixels.begin(), pixels.end(), page.begin());
    }
}

void MenuScreen::sow_dots() {
    for (auto& page : pages_) {
        for (std::size_t y = 0; y < screen_height; y += 2) {
            for (std::size_t x = 0; x < screen_width; x += 2) {
                page[y * screen_width + x] = DotText::ground;
            }
        }
    }
}

void MenuScreen::set_colour(const std::size_t index, const std::uint8_t red, const std::uint8_t green,
                            const std::uint8_t blue) {
    picture_.palette.at(3 * index + 2) = blue;
    picture_.palette[3 * index + 1] = green;
    picture_.palette[3 * index] = red;
}

void MenuScreen::set_colours(const std::size_t first, const std::size_t last, const std::uint8_t red,
                             const std::uint8_t green, const std::uint8_t blue) {
    for (std::size_t index = first; index <= last; ++index) {
        set_colour(index, red, green, blue);
    }
}

void MenuScreen::wait() {
    picture_.pixels = pages_[shown_];
    if (!host_.refresh(picture_)) {
        throw MenuClosed{};
    }
}

void MenuScreen::flip() {
    wait();
    shown_ = 1U - shown_;
}

void MenuScreen::fade_in(const std::array<std::uint8_t, 768>& target) {
    faded_.fill(0);
    for (unsigned step = 0; step < 20; ++step) {
        for (std::size_t index = 0; index < faded_.size(); ++index) {
            const auto wanted = static_cast<std::uint8_t>(target[index] >> 2U);
            if (faded_[index] < wanted) {
                faded_[index] = static_cast<std::uint8_t>(faded_[index] + ((wanted - faded_[index]) >> 3) + 1);
            }
        }
        picture_.palette = faded_;
        wait();
    }
}

void MenuScreen::fade_out() {
    wait();
    for (unsigned step = 0; step < 30; ++step) {
        for (auto& component : faded_) {
            if (component != 0) {
                component = static_cast<std::uint8_t>(component - (component >> 4U) - 1U);
            }
        }
        picture_.palette = faded_;
        wait();
    }
}

} // namespace epic::ui
