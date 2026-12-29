#include "platform/sdl_app.h"

#include <exception>
#include <iostream>
#include <stdexcept>

int main(const int argc, char* argv[]) {
    try {
        return epic::platform::run_viewer_app(argc, argv);
    } catch (const std::invalid_argument& error) {
        std::cerr << "epic-pinball: " << error.what() << "\nTry 'epic-pinball --help'.\n";
        return 2;
    } catch (const std::exception& error) {
        std::cerr << "epic-pinball: " << error.what() << '\n';
        return 1;
    }
}
