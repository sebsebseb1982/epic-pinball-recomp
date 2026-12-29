#pragma once

#include "core/data_locator.h"
#include "core/id_file.h"
#include "core/mz_image.h"
#include "core/pcx.h"
#include "core/version.h"
#include "engine/palette.h"
#include "engine/sprites.h"

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace epic::engine {

struct TableLoadOptions {
    bool allow_unknown_development = false;
    std::uint64_t maximum_file_size = 16U * 1024U * 1024U;
};

struct TableAssets {
    int table = 0;
    core::VersionInfo version;
    std::string name;
    core::MzImage executable;
    core::PlayfieldImage playfield;
    core::PcxImage preview;
    Palette palette;
    SpriteSet sprites;
    std::vector<std::string> warnings;
};

// Reads only EPn.EXE, EPn.DAT and, when present, IDn.DAT from the user's
// directory. No file is executed, modified, exported, or copied.
TableAssets load_table_assets(const core::DataDirectory& data, int table,
                              const TableLoadOptions& options = {});
TableAssets load_table_assets(const std::filesystem::path& data_root, int table,
                              const TableLoadOptions& options = {});

} // namespace epic::engine
