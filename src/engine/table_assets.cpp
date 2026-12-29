#include "engine/table_assets.h"

#include "core/format_error.h"
#include "core/sha256.h"

#include <stdexcept>
#include <utility>

namespace epic::engine {

TableAssets load_table_assets(const core::DataDirectory& data, const int table,
                              const TableLoadOptions& options) {
    if (table < 1 || table > 13) {
        throw std::invalid_argument("Table number must be in 1..13");
    }
    const std::string suffix = std::to_string(table);
    auto executable_bytes = data.read("EP" + suffix + ".EXE", options.maximum_file_size);
    const auto version = core::identify_table_executable(
        table, core::sha256(std::span<const std::byte>(executable_bytes)),
        options.allow_unknown_development);

    core::MzImage executable(std::move(executable_bytes));
    auto playfield = executable.extract_playfield();
    auto preview_bytes = data.read("EP" + suffix + ".DAT", options.maximum_file_size);
    auto preview = core::decode_pcx(preview_bytes);
    if (!preview.has_palette) {
        throw core::FormatError("EP" + suffix + ".DAT has no 256-colour preview palette");
    }
    auto palette = find_ingame_palette(executable, preview, table);
    auto sprites = scan_table_sprites(executable, table);

    std::string name = "Table " + suffix;
    std::vector<std::string> warnings;
    const std::string id_name = "ID" + suffix + ".DAT";
    if (const auto* id_path = data.find(id_name)) {
        const auto id_bytes = core::read_file_bytes(*id_path, options.maximum_file_size);
        name = core::parse_table_name(id_bytes);
    } else {
        warnings.push_back(id_name + " is missing; using the explicit placeholder name '" + name + "'");
    }

    return TableAssets{table,
                       version,
                       std::move(name),
                       std::move(executable),
                       std::move(playfield),
                       std::move(preview),
                       std::move(palette),
                       std::move(sprites),
                       std::move(warnings)};
}

TableAssets load_table_assets(const std::filesystem::path& data_root, const int table,
                              const TableLoadOptions& options) {
    const core::DataDirectory data(data_root);
    return load_table_assets(data, table, options);
}

} // namespace epic::engine
