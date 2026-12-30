#pragma once

#include "platform/sdl_display.h"
#include "platform/viewer_options.h"

#include <array>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>

namespace epic::platform {

struct TableResult {
    std::array<std::uint32_t, 4> scores{}; // 0 for the absent players.
    bool closed = false;                   // The window was closed: the menu stops too.
};

using TableRunner = std::function<TableResult(const ViewerOptions&, SdlDisplay&)>;

// The original's menu in a window. Each table runs in the same window through run_table.
// hiscore.pin and config.pin are kept in the directory of saves, first copied from the
// user's HISCORE.PIN and CONFIG.PIN, which are only read.
// version and executable are those of this program, for its updates: only a release looks for
// them. True when one was installed: the program must start again.
bool run_menu_windowed(const ViewerOptions& options, const std::filesystem::path& saves,
                       const TableRunner& run_table, const std::string& version,
                       const std::filesystem::path& executable);

} // namespace epic::platform
