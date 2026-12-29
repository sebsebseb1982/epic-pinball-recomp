#pragma once

#include "core/menu_state.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace epic::ui {

inline constexpr std::size_t screen_width = 320;
inline constexpr std::size_t screen_height = 200;

// What the monitor shows: palette indices, and the palette with six bits per component.
struct Picture {
    std::vector<std::uint8_t> pixels = std::vector<std::uint8_t>(screen_width * screen_height);
    std::array<std::uint8_t, 768> palette{};
};

struct TableLaunch {
    int table = 1;
    unsigned players = 1;
    bool demo = false;
    core::MenuConfig::Table options{};
    unsigned music_volume = 0; // 0..6, as in the menu.
    unsigned sound_volume = 0;
};

// A key press as the BIOS gives it: ASCII, or 0 and the key's code for the arrows.
struct KeyPress {
    std::uint8_t character = 0;
    std::uint8_t scan_code = 0;
};

// Everything the original menu asks of the machine.
class MenuHost {
public:
    virtual ~MenuHost() = default;

    // One vertical retrace of the 320x200 screen, 70 times a second, with the picture that was
    // on the monitor until then. False when the program must stop.
    virtual bool refresh(const Picture& picture) = 0;

    // The last code sent by the keyboard, 0x80 or more for a release. Read once per refresh.
    virtual std::uint8_t key() = 0;
    // The help pages use the BIOS queue of presses, repeats included.
    virtual std::optional<KeyPress> next_press() = 0;
    virtual void clear_presses() = 0;
    // True while the menu waits for the initials of a new high score.
    virtual void typing_initials(bool) {}

    // Loads a sound bank and a song, and starts the song if music is on.
    virtual void start_sound(int bank, int song) = 0;
    virtual void stop_sound() = 0;
    virtual void set_volumes(bool music, unsigned music_volume, unsigned sound_volume) = 0;
    virtual void play_sound(int sample) = 0;

    // Plays a table until the player leaves it. A score of zero for a player who is not there.
    virtual std::array<std::uint32_t, 4> play_table(const TableLaunch& launch) = 0;
    virtual void save(const core::MenuHighScores& scores, const core::MenuConfig& config) = 0;
};

// Thrown through the menu when refresh() asks to stop.
struct MenuClosed {};

} // namespace epic::ui
