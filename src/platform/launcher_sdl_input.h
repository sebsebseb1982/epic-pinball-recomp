#pragma once

#include "platform/launcher.h"

#ifndef SDL_MAIN_HANDLED
#define SDL_MAIN_HANDLED
#endif
#include <SDL.h>

#include <optional>

namespace epic::platform {

std::optional<LauncherAction> launcher_action_for_key(SDL_Keycode key) noexcept;
std::optional<LauncherAction> launcher_action_for_button(Uint8 button) noexcept;

} // namespace epic::platform
