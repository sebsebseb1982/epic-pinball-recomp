#pragma once

#include "platform/play_input.h"

#ifndef SDL_MAIN_HANDLED
#define SDL_MAIN_HANDLED
#endif
#include <SDL.h>

namespace epic::platform {

PlayControl play_control_for_key(SDL_Keycode key) noexcept;
PlayControl play_control_for_button(Uint8 button) noexcept;
// Every key and button is something here: any of them ends the pause.
game::InputKey input_key_for_key(SDL_Keycode key) noexcept;
game::InputKey input_key_for_button(Uint8 button) noexcept;

} // namespace epic::platform
