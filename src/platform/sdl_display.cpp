#include "platform/sdl_display.h"

#include "platform/exit_hotkey.h"

#include <iostream>
#include <limits>
#include <stdexcept>

namespace epic::platform {
namespace {

[[noreturn]] void sdl_fail(const char* operation) {
    throw std::runtime_error(std::string(operation) + ": " + SDL_GetError());
}

int scaled_dimension(const std::uint32_t value, const unsigned scale) {
    const auto extent = static_cast<std::uint64_t>(value) * static_cast<std::uint64_t>(scale);
    if (value == 0U || scale == 0U || extent > static_cast<std::uint64_t>(std::numeric_limits<int>::max())) {
        throw std::invalid_argument("SDL window dimensions must be positive and fit in a signed int");
    }
    return static_cast<int>(extent);
}

} // namespace

SdlDisplay::SdlDisplay(const std::string& title, const std::uint32_t width, const std::uint32_t height,
                       const unsigned scale, const bool fullscreen, const bool hidden,
                       const bool linear_interpolation)
    : window_(nullptr, &SDL_DestroyWindow), renderer_(nullptr, &SDL_DestroyRenderer),
      texture_(nullptr, &SDL_DestroyTexture), controller_(nullptr, &SDL_GameControllerClose),
      width_(width), height_(height), shown_height_(height), scale_(scale) {
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, linear_interpolation ? "linear" : "nearest");
    Uint32 flags = SDL_WINDOW_RESIZABLE | (hidden ? SDL_WINDOW_HIDDEN : SDL_WINDOW_SHOWN);
    if (fullscreen) {
        flags |= SDL_WINDOW_FULLSCREEN_DESKTOP;
    }
    window_.reset(SDL_CreateWindow(title.c_str(), SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                                   scaled_dimension(width, scale), scaled_dimension(height, scale), flags));
    if (!window_) {
        sdl_fail("SDL_CreateWindow");
    }
    renderer_.reset(SDL_CreateRenderer(window_.get(), -1, SDL_RENDERER_ACCELERATED));
    if (!renderer_) {
        renderer_.reset(SDL_CreateRenderer(window_.get(), -1, SDL_RENDERER_SOFTWARE));
    }
    if (!renderer_) {
        sdl_fail("SDL_CreateRenderer");
    }
    log_display();
    make_texture();
    for (int index = 0; index < SDL_NumJoysticks() && !controller_; ++index) {
        open_controller(index);
    }
    if (!controller_) {
        std::cout << "Controller: none (" << SDL_NumJoysticks() << " joysticks)" << std::endl;
    }
}

void SdlDisplay::present(const AbgrFrame& frame, const std::uint32_t shown_height) {
    validate_abgr_frame(frame);
    const auto shown = shown_height == 0 ? frame.height : shown_height;
    if (frame.width != width_ || frame.height != height_ || shown != shown_height_) {
        width_ = frame.width;
        height_ = frame.height;
        shown_height_ = shown;
        make_texture();
    }
    const std::uint64_t pitch = static_cast<std::uint64_t>(width_) * sizeof(std::uint32_t);
    if (pitch > static_cast<std::uint64_t>(std::numeric_limits<int>::max())) {
        throw std::runtime_error("SDL texture pitch overflow");
    }
    if (SDL_UpdateTexture(texture_.get(), nullptr, frame.pixels.data(), static_cast<int>(pitch)) != 0 ||
        SDL_RenderClear(renderer_.get()) != 0 ||
        SDL_RenderCopy(renderer_.get(), texture_.get(), nullptr, nullptr) != 0) {
        sdl_fail("SDL frame presentation");
    }
    SDL_RenderPresent(renderer_.get());
}

void SdlDisplay::set_title(const std::string& title) const {
    SDL_SetWindowTitle(window_.get(), title.c_str());
}

void SdlDisplay::toggle_fullscreen() const {
    const bool fullscreen = (SDL_GetWindowFlags(window_.get()) & SDL_WINDOW_FULLSCREEN_DESKTOP) != 0;
    if (SDL_SetWindowFullscreen(window_.get(),
                                fullscreen ? 0 : SDL_WINDOW_FULLSCREEN_DESKTOP) != 0) {
        sdl_fail("SDL_SetWindowFullscreen");
    }
}

void SdlDisplay::open_controller(const int index) {
    if (controller_ || !SDL_IsGameController(index)) {
        return;
    }
    controller_.reset(SDL_GameControllerOpen(index));
    if (controller_) {
        const char* const name = SDL_GameControllerName(controller_.get());
        std::cout << "Controller: " << (name != nullptr ? name : "?") << std::endl;
    }
}

// On a handheld, this log is all there is to understand a problem.
void SdlDisplay::log_display() const {
    SDL_version version{};
    SDL_GetVersion(&version);
    SDL_RendererInfo info{};
    static_cast<void>(SDL_GetRendererInfo(renderer_.get(), &info));
    int width = 0;
    int height = 0;
    static_cast<void>(SDL_GetRendererOutputSize(renderer_.get(), &width, &height));
    const char* const driver = SDL_GetCurrentVideoDriver();
    std::cout << "Display: SDL " << int{version.major} << '.' << int{version.minor} << '.' << int{version.patch}
              << ", " << (driver != nullptr ? driver : "?") << ", " << (info.name != nullptr ? info.name : "?")
              << ", " << width << 'x' << height << std::endl;
}

void SdlDisplay::resize_window(const std::uint32_t width, const std::uint32_t height) {
    SDL_SetWindowSize(window_.get(), scaled_dimension(width, scale_), scaled_dimension(height, scale_));
}

std::pair<int, int> SdlDisplay::window_size() const {
    int width = 0;
    int height = 0;
    SDL_GetWindowSize(window_.get(), &width, &height);
    return {width, height};
}

SdlDisplay::Session::Session() {
    SDL_SetMainReady();
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER) != 0) {
        sdl_fail("SDL_Init");
    }
    watch_exit_hotkey();
}

SdlDisplay::Session::~Session() {
    SDL_Quit();
}

void SdlDisplay::make_texture() {
    if (SDL_RenderSetLogicalSize(renderer_.get(), static_cast<int>(width_),
                                 static_cast<int>(shown_height_)) != 0) {
        sdl_fail("SDL_RenderSetLogicalSize");
    }
    texture_.reset(SDL_CreateTexture(renderer_.get(),
                                     static_cast<Uint32>(SDL_PIXELFORMAT_ABGR8888),
                                     SDL_TEXTUREACCESS_STREAMING, static_cast<int>(width_),
                                     static_cast<int>(height_)));
    if (!texture_) {
        sdl_fail("SDL_CreateTexture");
    }
}

} // namespace epic::platform
