#pragma once

#include "game/classic_physics.h"

#include <cstddef>
#include <map>

namespace epic::platform {

// Platform-independent controls. SDL translation lives in play_sdl_input.cpp so
// the headless runner and its tests never need to initialize an SDL device.
enum class PlayControl {
    none,
    left,
    right,
    plunger,
    nudge_a,
    nudge_b,
    space,
    camera_up,
    camera_down,
    reset,
    back,
    full,
    fullscreen,
    accept,
};

enum class PlayDevice { keyboard, controller };

struct PlaySource {
    PlayDevice device = PlayDevice::keyboard;
    int id = 0;

    bool operator==(const PlaySource&) const = default;
    bool operator<(const PlaySource& other) const noexcept {
        return device != other.device ? device < other.device : id < other.id;
    }
};

bool play_control_is_held(PlayControl control) noexcept;

// Tracks physical sources rather than one boolean per action. Thus releasing
// Left Shift does not release Left Arrow when both hold the left flipper.
class PlayInputState {
public:
    void set(PlaySource source, PlayControl control, bool pressed);
    // The last key event: the key when it went down, none when any key went up.
    void set_key(const game::InputKey key) noexcept { key_ = key; }
    void clear() noexcept {
        held_.clear();
        key_ = game::InputKey::none;
    }
    void clear(PlayDevice device);

    game::FrameInput frame_input() const noexcept;
    bool contains(PlayControl control) const noexcept;
    std::size_t held_count() const noexcept { return held_.size(); }

private:
    std::map<PlaySource, PlayControl> held_;
    game::InputKey key_ = game::InputKey::none;
};

} // namespace epic::platform
