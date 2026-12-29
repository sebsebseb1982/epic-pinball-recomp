#include "platform/launcher_sdl_input.h"

namespace epic::platform {

std::optional<LauncherAction> launcher_action_for_key(const SDL_Keycode key) noexcept {
    switch (key) {
    case SDLK_UP: return LauncherAction::up;
    case SDLK_DOWN: return LauncherAction::down;
    case SDLK_LEFT: return LauncherAction::left;
    case SDLK_RIGHT: return LauncherAction::right;
    case SDLK_RETURN:
    case SDLK_KP_ENTER: return LauncherAction::accept;
    case SDLK_ESCAPE: return LauncherAction::back;
    default: return std::nullopt;
    }
}

std::optional<LauncherAction> launcher_action_for_button(const Uint8 button) noexcept {
    switch (button) {
    case SDL_CONTROLLER_BUTTON_DPAD_UP: return LauncherAction::up;
    case SDL_CONTROLLER_BUTTON_DPAD_DOWN: return LauncherAction::down;
    case SDL_CONTROLLER_BUTTON_DPAD_LEFT: return LauncherAction::left;
    case SDL_CONTROLLER_BUTTON_DPAD_RIGHT: return LauncherAction::right;
    case SDL_CONTROLLER_BUTTON_A: return LauncherAction::accept;
    case SDL_CONTROLLER_BUTTON_B: return LauncherAction::back;
    case SDL_CONTROLLER_BUTTON_START: return LauncherAction::start;
    default: return std::nullopt;
    }
}

} // namespace epic::platform
