#include "platform/play_input.h"

namespace epic::platform {

bool play_control_is_held(const PlayControl control) noexcept {
    switch (control) {
    case PlayControl::left:
    case PlayControl::right:
    case PlayControl::plunger:
    case PlayControl::nudge_a:
    case PlayControl::nudge_b:
    case PlayControl::space:
    case PlayControl::accept:
    case PlayControl::camera_up:
    case PlayControl::camera_down:
        return true;
    default:
        return false;
    }
}

void PlayInputState::set(const PlaySource source, const PlayControl control, const bool pressed) {
    // A release always applies to this physical source, even if its control is
    // momentary. A repeated key-down simply replaces the same map entry.
    held_.erase(source);
    if (pressed && play_control_is_held(control)) {
        held_.emplace(source, control);
    }
}

void PlayInputState::clear(const PlayDevice device) {
    key_ = game::InputKey::none;
    for (auto iterator = held_.begin(); iterator != held_.end();) {
        if (iterator->first.device == device) {
            iterator = held_.erase(iterator);
        } else {
            ++iterator;
        }
    }
}

game::FrameInput PlayInputState::frame_input() const noexcept {
    std::uint8_t bits = 0;
    game::FrameInput result;
    for (const auto& [source, control] : held_) {
        static_cast<void>(source);
        switch (control) {
        case PlayControl::left:
            bits |= static_cast<std::uint8_t>(game::InputBit::left);
            break;
        case PlayControl::right:
            bits |= static_cast<std::uint8_t>(game::InputBit::right);
            break;
        case PlayControl::plunger:
            bits |= static_cast<std::uint8_t>(game::InputBit::plunger);
            break;
        case PlayControl::nudge_a:
            bits |= static_cast<std::uint8_t>(game::InputBit::nudge_a);
            break;
        case PlayControl::nudge_b:
            bits |= static_cast<std::uint8_t>(game::InputBit::nudge_b);
            break;
        case PlayControl::space:
            bits |= static_cast<std::uint8_t>(game::InputBit::space);
            break;
        case PlayControl::accept:
            bits |= static_cast<std::uint8_t>(game::InputBit::enter);
            break;
        case PlayControl::camera_up:
            result.view_up = true;
            break;
        case PlayControl::camera_down:
            result.view_down = true;
            break;
        default:
            break;
        }
    }
    result.bits = bits;
    result.key = key_;
    return result;
}

bool PlayInputState::contains(const PlayControl control) const noexcept {
    for (const auto& [source, held] : held_) {
        static_cast<void>(source);
        if (held == control) {
            return true;
        }
    }
    return false;
}

} // namespace epic::platform
