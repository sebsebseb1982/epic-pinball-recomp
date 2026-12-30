#pragma once

#include "platform/framebuffer.h"

#ifndef SDL_MAIN_HANDLED
#define SDL_MAIN_HANDLED
#endif
#include <SDL.h>

#include <cstdint>
#include <memory>
#include <string>
#include <utility>

namespace epic::platform {

// Owns one SDL window/renderer/texture and at most one game controller. The
// session is declared first so SDL_Quit runs after all SDL objects are gone.
class SdlDisplay {
public:
    SdlDisplay(const std::string& title, std::uint32_t width, std::uint32_t height,
               unsigned scale, bool fullscreen, bool hidden,
               bool linear_interpolation = false);

    SdlDisplay(const SdlDisplay&) = delete;
    SdlDisplay& operator=(const SdlDisplay&) = delete;

    // A shown_height other than the frame's stretches the picture, as a PC monitor did.
    void present(const AbgrFrame& frame, std::uint32_t shown_height = 0);
    void set_title(const std::string& title) const;
    void toggle_fullscreen() const;
    void open_controller(int index);

    // Change the actual window geometry without changing the logical frame.
    // present() still updates the logical size/texture when the frame changes.
    void resize_window(std::uint32_t width, std::uint32_t height);
    std::pair<int, int> window_size() const;

private:
    struct Session {
        Session();
        ~Session();
    };

    void log_display() const;
    void make_texture();

    Session session_;
    std::unique_ptr<SDL_Window, decltype(&SDL_DestroyWindow)> window_;
    std::unique_ptr<SDL_Renderer, decltype(&SDL_DestroyRenderer)> renderer_;
    std::unique_ptr<SDL_Texture, decltype(&SDL_DestroyTexture)> texture_;
    std::unique_ptr<SDL_GameController, decltype(&SDL_GameControllerClose)> controller_;
    std::uint32_t width_;
    std::uint32_t height_;
    std::uint32_t shown_height_;
    unsigned scale_;
};

} // namespace epic::platform
