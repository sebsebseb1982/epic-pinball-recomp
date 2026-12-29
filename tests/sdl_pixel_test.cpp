#include "platform/framebuffer.h"
#include "platform/launcher.h"
#include "platform/sdl_display.h"

#ifndef SDL_MAIN_HANDLED
#define SDL_MAIN_HANDLED
#endif
#include <algorithm>
#include <SDL.h>

#include <cstdint>
#include <exception>
#include <iostream>
#include <utility>
#include <vector>

int main() {
    SDL_SetMainReady();
    SDL_PixelFormat* format = SDL_AllocFormat(SDL_PIXELFORMAT_ABGR8888);
    if (format == nullptr) {
        std::cerr << "SDL_AllocFormat: " << SDL_GetError() << '\n';
        return 1;
    }

    const std::uint32_t pixel = epic::platform::pack_abgr8888(0x12, 0x34, 0x56, 0x78);
    Uint8 red = 0;
    Uint8 green = 0;
    Uint8 blue = 0;
    Uint8 alpha = 0;
    SDL_GetRGBA(pixel, format, &red, &green, &blue, &alpha);
    bool ok = pixel == 0x78563412U && red == 0x12 && green == 0x34 && blue == 0x56 && alpha == 0x78;
#if SDL_BYTEORDER == SDL_LIL_ENDIAN
    const auto* bytes = reinterpret_cast<const std::uint8_t*>(&pixel);
    ok = ok && bytes[0] == 0x12 && bytes[1] == 0x34 && bytes[2] == 0x56 && bytes[3] == 0x78;
#endif

    epic::platform::IndexedFrame indexed{1, 1, {3}, {}};
    indexed.palette[9] = 0xde;
    indexed.palette[10] = 0xad;
    indexed.palette[11] = 0xbe;
    const auto converted = epic::platform::to_abgr(indexed);
    SDL_GetRGBA(converted.pixels.front(), format, &red, &green, &blue, &alpha);
    ok = ok && red == 0xde && green == 0xad && blue == 0xbe && alpha == 255;
    SDL_FreeFormat(format);

    if (!ok) {
        std::cerr << "SDL ABGR8888 packed/RGBA-byte conversion mismatch\n";
        return 1;
    }
    bool frames_ok = true;
    try {
        // Reproduce the real M5a transition: the EP1 camera window is smaller
        // than the custom 640x480 initials/rank frames. Checking only BMP
        // dimensions would miss a prompt shrunk into the old SDL window.
        epic::platform::SdlDisplay display("M5A custom high-score smoke", 320, 260, 1, false, true);
        frames_ok = display.window_size() == std::pair<int, int>{320, 260};
        epic::platform::InitialsEntry entry;
        entry.type('a');
        display.resize_window(640, 480);
        frames_ok = (display.window_size() == std::pair<int, int>{640, 480}) && frames_ok;
        display.present(epic::platform::to_abgr(
            epic::platform::make_launcher_initials_frame(entry, 1, 12345U)));
        const epic::core::HighScoreEntry score{"ABC", 12345U, 1700000000U};
        display.present(epic::platform::to_abgr(
            epic::platform::make_launcher_high_score_result_frame(1, score, 0U)));
        display.resize_window(320, 260);
        frames_ok = (display.window_size() == std::pair<int, int>{320, 260}) && frames_ok;
        const epic::platform::IndexedFrame play_frame{
            320, 260, std::vector<std::uint8_t>(320U * 260U, 0), {}};
        display.present(epic::platform::to_abgr(play_frame));

        // The original menu's 200 lines fill the height of 240, as on a PC monitor.
        epic::platform::IndexedFrame menu{320, 200, std::vector<std::uint8_t>(320U * 200U, 1), {}};
        std::fill_n(menu.pixels.begin(), 320 * 100, std::uint8_t{2});
        menu.palette[3] = 255;  // Colour 1 is red, 2 green.
        menu.palette[7] = 255;
        display.resize_window(320, 240);
        display.present(epic::platform::to_abgr(menu), 240);
        auto* renderer = SDL_GetRenderer(SDL_GetWindowFromID(1));
        const auto shown = [&](const int y) {
            std::uint32_t pixel = 0;
            const SDL_Rect place{160, y, 1, 1};
            return SDL_RenderReadPixels(renderer, &place, SDL_PIXELFORMAT_ABGR8888, &pixel, 4) == 0 ? pixel : 0U;
        };
        frames_ok = shown(0) == 0xff00ff00U && shown(118) == 0xff00ff00U && shown(121) == 0xff0000ffU &&
                    shown(239) == 0xff0000ffU && frames_ok;
    } catch (const std::exception& error) {
        std::cerr << "SDL custom high-score geometry/presentation: " << error.what() << '\n';
        return 1;
    }
    if (!frames_ok) {
        std::cerr << "SDL custom high-score window geometry mismatch\n";
        return 1;
    }
    std::cout << "SDL ABGR8888 pixel/palette and M5A 320x260 <-> 640x480 dummy geometry passed\n";
    return 0;
}
