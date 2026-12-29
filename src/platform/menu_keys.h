#pragma once

#include "ui/menu_host.h"

#ifndef SDL_MAIN_HANDLED
#define SDL_MAIN_HANDLED
#endif
#include <SDL.h>

#include <cstdint>
#include <deque>
#include <optional>

namespace epic::platform {

// The PC keyboard code of a key, or 0. A letter gives the code of the key that carries it on
// the original's American keyboard, so that initials are typed as they are written; every
// other key is taken by its place.
std::uint8_t pc_key_code(const SDL_Keysym& key) noexcept;

// Turns SDL events into what the original menu reads: the last code sent by the keyboard, and
// the BIOS queue of presses. One code per frame reaches the menu, so a key pressed and
// released within a frame is still seen.
class MenuKeys {
public:
    void handle(const SDL_Event& event);
    void next_frame();
    void reset(); // Every key is up, as after a table.

    std::uint8_t key() const noexcept { return key_; }
    std::optional<ui::KeyPress> next_press();
    void clear_presses() { presses_.clear(); }
    // Port addition for controllers: up and down change a letter, right or A goes to the
    // next one, left or B rubs it out, Start or A ends.
    void typing_initials(bool typing);

private:
    void press(std::uint8_t code, std::uint8_t character = 0);
    void tap(std::uint8_t code); // Pressed and released.
    void initials_button(Uint8 button);

    std::uint8_t key_ = 0x80;
    std::deque<std::uint8_t> codes_;
    std::deque<ui::KeyPress> presses_;
    bool typing_ = false;
    unsigned typed_ = 0; // Letters chosen with the controller.
    char letter_ = 0;    // The one being chosen.
};

} // namespace epic::platform
