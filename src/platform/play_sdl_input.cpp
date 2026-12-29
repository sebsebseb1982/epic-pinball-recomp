#include "platform/play_sdl_input.h"

namespace epic::platform {

PlayControl play_control_for_key(const SDL_Keycode key) noexcept {
    switch (key) {
    case SDLK_LSHIFT:
    case SDLK_LEFT:
        return PlayControl::left;
    case SDLK_RSHIFT:
    case SDLK_RIGHT:
        return PlayControl::right;
    case SDLK_LCTRL:
    case SDLK_RCTRL:
        return PlayControl::plunger;
    case SDLK_SPACE:
        return PlayControl::space;
    case SDLK_z:
    case SDLK_COMMA:
        return PlayControl::nudge_a;
    case SDLK_SLASH:
    case SDLK_KP_DIVIDE:
        return PlayControl::nudge_b;
    case SDLK_UP:
        return PlayControl::camera_up;
    case SDLK_DOWN:
        return PlayControl::camera_down;
    case SDLK_r:
        return PlayControl::reset;
    case SDLK_ESCAPE:
        return PlayControl::back;
    case SDLK_TAB:
    case SDLK_F7:
        return PlayControl::full;
    case SDLK_F11:
        return PlayControl::fullscreen;
    case SDLK_RETURN:
    case SDLK_KP_ENTER:
        return PlayControl::accept;
    default:
        return PlayControl::none;
    }
}

PlayControl play_control_for_button(const Uint8 button) noexcept {
    switch (button) {
    case SDL_CONTROLLER_BUTTON_LEFTSHOULDER:
        return PlayControl::left;
    case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER:
        return PlayControl::right;
    case SDL_CONTROLLER_BUTTON_A:
        return PlayControl::plunger;
    case SDL_CONTROLLER_BUTTON_X:
        return PlayControl::nudge_a;
    case SDL_CONTROLLER_BUTTON_Y:
        return PlayControl::nudge_b;
    case SDL_CONTROLLER_BUTTON_START:
        return PlayControl::back;
    case SDL_CONTROLLER_BUTTON_DPAD_UP:
        return PlayControl::camera_up;
    case SDL_CONTROLLER_BUTTON_DPAD_DOWN:
        return PlayControl::camera_down;
    default:
        return PlayControl::none;
    }
}

game::InputKey input_key_for_key(const SDL_Keycode key) noexcept {
    switch (key) {
    case SDLK_p:
        return game::InputKey::pause;
    case SDLK_ESCAPE:
    case SDLK_q:
        return game::InputKey::quit;
    case SDLK_y:
    case SDLK_z:
        return game::InputKey::yes;
    case SDLK_n:
    case SDLK_j:
        return game::InputKey::no;
    case SDLK_b:
        return game::InputKey::add_ball;
    case SDLK_t:
        return game::InputKey::tracking;
    case SDLK_m:
        return game::InputKey::music;
    case SDLK_s:
        return game::InputKey::sound;
    case SDLK_f:
        return game::InputKey::fast;
    case SDLK_i:
        return game::InputKey::instant;
    case SDLK_RETURN:
    case SDLK_KP_ENTER:
        return game::InputKey::panel;
    default:
        return game::InputKey::other;
    }
}

game::InputKey input_key_for_button(const Uint8 button) noexcept {
    switch (button) {
    case SDL_CONTROLLER_BUTTON_BACK:
        return game::InputKey::pause;
    case SDL_CONTROLLER_BUTTON_START:
        return game::InputKey::quit;
    case SDL_CONTROLLER_BUTTON_A:
        return game::InputKey::yes;
    case SDL_CONTROLLER_BUTTON_B:
        return game::InputKey::no;
    case SDL_CONTROLLER_BUTTON_LEFTSTICK:
        return game::InputKey::panel;
    default:
        return game::InputKey::other;
    }
}

} // namespace epic::platform
