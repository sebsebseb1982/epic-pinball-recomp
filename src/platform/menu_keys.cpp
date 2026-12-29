#include "platform/menu_keys.h"

#include <string_view>

namespace epic::platform {
namespace {

constexpr std::uint8_t released = 0x80;
constexpr std::uint8_t escape = 0x01;
constexpr std::uint8_t backspace = 0x0e;
constexpr std::uint8_t enter = 0x1c;
constexpr std::uint8_t up = 0x48;
constexpr std::uint8_t page_up = 0x49;
constexpr std::uint8_t left = 0x4b;
constexpr std::uint8_t right = 0x4d;
constexpr std::uint8_t down = 0x50;
constexpr std::uint8_t page_down = 0x51;
constexpr unsigned initial_count = 3;

std::uint8_t letter_code(const char letter) noexcept {
    struct Row {
        std::string_view letters;
        std::uint8_t first;
    };
    for (const auto& [letters, first] : {Row{"qwertyuiop", 0x10}, Row{"asdfghjkl", 0x1e}, Row{"zxcvbnm", 0x2c}}) {
        if (const auto place = letters.find(letter); place != std::string_view::npos) {
            return static_cast<std::uint8_t>(first + place);
        }
    }
    return 0;
}

std::uint8_t button_code(const Uint8 button) noexcept {
    switch (button) {
    case SDL_CONTROLLER_BUTTON_DPAD_UP: return up;
    case SDL_CONTROLLER_BUTTON_DPAD_DOWN: return down;
    case SDL_CONTROLLER_BUTTON_DPAD_LEFT: return left;
    case SDL_CONTROLLER_BUTTON_DPAD_RIGHT: return right;
    case SDL_CONTROLLER_BUTTON_A:
    case SDL_CONTROLLER_BUTTON_START: return enter;
    case SDL_CONTROLLER_BUTTON_B:
    case SDL_CONTROLLER_BUTTON_BACK: return escape;
    case SDL_CONTROLLER_BUTTON_LEFTSHOULDER: return page_up;
    case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER: return page_down;
    default: return 0;
    }
}

} // namespace

std::uint8_t pc_key_code(const SDL_Keysym& key) noexcept {
    if (key.sym >= SDLK_a && key.sym <= SDLK_z) {
        return letter_code(static_cast<char>(key.sym));
    }
    const auto place = static_cast<int>(key.scancode);
    if (place >= SDL_SCANCODE_1 && place <= SDL_SCANCODE_0) {
        return static_cast<std::uint8_t>(0x02 + place - SDL_SCANCODE_1);
    }
    if (place >= SDL_SCANCODE_F1 && place <= SDL_SCANCODE_F10) {
        return static_cast<std::uint8_t>(0x3b + place - SDL_SCANCODE_F1);
    }
    switch (key.scancode) {
    case SDL_SCANCODE_ESCAPE: return escape;
    case SDL_SCANCODE_MINUS: return 0x0c;
    case SDL_SCANCODE_EQUALS: return 0x0d;
    case SDL_SCANCODE_BACKSPACE: return backspace;
    case SDL_SCANCODE_TAB: return 0x0f;
    case SDL_SCANCODE_LEFTBRACKET: return 0x1a;
    case SDL_SCANCODE_RIGHTBRACKET: return 0x1b;
    case SDL_SCANCODE_RETURN:
    case SDL_SCANCODE_KP_ENTER: return enter;
    case SDL_SCANCODE_LCTRL:
    case SDL_SCANCODE_RCTRL: return 0x1d;
    case SDL_SCANCODE_SEMICOLON: return 0x27;
    case SDL_SCANCODE_APOSTROPHE: return 0x28;
    case SDL_SCANCODE_GRAVE: return 0x29;
    case SDL_SCANCODE_LSHIFT: return 0x2a;
    case SDL_SCANCODE_BACKSLASH: return 0x2b;
    case SDL_SCANCODE_COMMA: return 0x33;
    case SDL_SCANCODE_PERIOD: return 0x34;
    case SDL_SCANCODE_SLASH:
    case SDL_SCANCODE_KP_DIVIDE: return 0x35;
    case SDL_SCANCODE_RSHIFT: return 0x36;
    case SDL_SCANCODE_KP_MULTIPLY: return 0x37;
    case SDL_SCANCODE_SPACE: return 0x39;
    case SDL_SCANCODE_HOME:
    case SDL_SCANCODE_KP_7: return 0x47;
    case SDL_SCANCODE_UP:
    case SDL_SCANCODE_KP_8: return up;
    case SDL_SCANCODE_PAGEUP:
    case SDL_SCANCODE_KP_9: return page_up;
    case SDL_SCANCODE_LEFT:
    case SDL_SCANCODE_KP_4: return left;
    case SDL_SCANCODE_RIGHT:
    case SDL_SCANCODE_KP_6: return right;
    case SDL_SCANCODE_END:
    case SDL_SCANCODE_KP_1: return 0x4f;
    case SDL_SCANCODE_DOWN:
    case SDL_SCANCODE_KP_2: return down;
    case SDL_SCANCODE_PAGEDOWN:
    case SDL_SCANCODE_KP_3: return page_down;
    default: return 0; // Alt and the system keys belong to the window manager.
    }
}

void MenuKeys::handle(const SDL_Event& event) {
    if (event.type == SDL_KEYDOWN || event.type == SDL_KEYUP) {
        const auto code = pc_key_code(event.key.keysym);
        if (code == 0) {
            return;
        }
        if (event.type == SDL_KEYUP) {
            codes_.push_back(static_cast<std::uint8_t>(code | released));
            return;
        }
        const auto character = event.key.keysym.sym;
        const auto typed = code == enter ? std::uint8_t{'\r'}
                           : character > 0 && character < 0x7f ? static_cast<std::uint8_t>(character)
                                                               : std::uint8_t{0};
        if (event.key.repeat == 0) {
            press(code, typed);
        } else {
            presses_.push_back({typed, code});
        }
    } else if (event.type == SDL_CONTROLLERBUTTONDOWN && typing_) {
        initials_button(event.cbutton.button);
    } else if (event.type == SDL_CONTROLLERBUTTONDOWN || event.type == SDL_CONTROLLERBUTTONUP) {
        const auto code = button_code(event.cbutton.button);
        if (code == 0) {
            return;
        }
        if (event.type == SDL_CONTROLLERBUTTONUP) {
            codes_.push_back(static_cast<std::uint8_t>(code | released));
        } else {
            press(code, code == enter ? std::uint8_t{'\r'} : code == escape ? std::uint8_t{0x1b} : std::uint8_t{0});
        }
    }
}

void MenuKeys::next_frame() {
    if (!codes_.empty()) {
        key_ = codes_.front();
        codes_.pop_front();
    }
}

void MenuKeys::reset() {
    key_ = released;
    codes_.clear();
    presses_.clear();
}

std::optional<ui::KeyPress> MenuKeys::next_press() {
    if (presses_.empty()) {
        return std::nullopt;
    }
    const auto result = presses_.front();
    presses_.pop_front();
    return result;
}

void MenuKeys::typing_initials(const bool typing) {
    if (typing != typing_) {
        typing_ = typing;
        typed_ = 0;
        letter_ = 0;
    }
}

void MenuKeys::press(const std::uint8_t code, const std::uint8_t character) {
    codes_.push_back(code);
    presses_.push_back({character, code});
}

void MenuKeys::tap(const std::uint8_t code) {
    codes_.push_back(code);
    codes_.push_back(static_cast<std::uint8_t>(code | released));
}

void MenuKeys::initials_button(const Uint8 button) {
    const auto finish = [this]() {
        tap(enter);
        typed_ = 0; // Another name may follow at once.
        letter_ = 0;
    };
    switch (button) {
    case SDL_CONTROLLER_BUTTON_DPAD_UP:
    case SDL_CONTROLLER_BUTTON_DPAD_DOWN: {
        const bool next = button == SDL_CONTROLLER_BUTTON_DPAD_UP;
        if (letter_ != 0) {
            tap(backspace);
            letter_ = next ? (letter_ == 'z' ? 'a' : static_cast<char>(letter_ + 1))
                           : (letter_ == 'a' ? 'z' : static_cast<char>(letter_ - 1));
        } else if (typed_ < initial_count) {
            ++typed_;
            letter_ = next ? 'a' : 'z';
        } else {
            return;
        }
        tap(letter_code(letter_));
        break;
    }
    case SDL_CONTROLLER_BUTTON_DPAD_RIGHT:
        if (typed_ < initial_count) {
            letter_ = 0;
        }
        break;
    case SDL_CONTROLLER_BUTTON_DPAD_LEFT:
    case SDL_CONTROLLER_BUTTON_B:
        if (typed_ != 0) {
            --typed_;
            letter_ = 0;
            tap(backspace);
        }
        break;
    case SDL_CONTROLLER_BUTTON_A:
        if (letter_ != 0 && typed_ < initial_count) {
            letter_ = 0;
        } else {
            finish();
        }
        break;
    case SDL_CONTROLLER_BUTTON_START: finish(); break;
    default: break;
    }
}

} // namespace epic::platform
