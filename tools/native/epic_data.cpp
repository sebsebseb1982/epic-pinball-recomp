#include "core/data_locator.h"
#include "core/sha256.h"
#include "engine/audio.h"
#include "engine/table_assets.h"

#include <charconv>
#include <cstddef>
#include <exception>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

namespace {

using epic::core::DataDirectory;
using epic::engine::TableAssets;

struct Arguments {
    enum class Mode { none, check_data, info } mode = Mode::none;
    std::string directory;
    int table = 0;
    bool allow_unknown = false;
    bool help = false;
};

std::string hex(const std::size_t value) {
    std::ostringstream output;
    output << "0x" << std::hex << value;
    return output.str();
}

void help(std::ostream& output) {
    output <<
        "epic-data - bounded, read-only Epic Pinball DOS format inspection\n\n"
        "Usage:\n"
        "  epic-data --check-data DIR [--allow-unknown-hashes]\n"
        "  epic-data --table N --info DIR [--allow-unknown-hashes]\n"
        "  epic-data --help\n\n"
        "--check-data validates PINBALL.EXE and all 13 complete table sets.\n"
        "--info prints details for one table (N = 1..13), including SFX/PSM structure.\n"
        "Hashes are refused when unknown. --allow-unknown-hashes is a clearly marked\n"
        "DEVELOPMENT override for analysis only; it never marks an edition supported.\n"
        "No original file is executed or modified, and no asset is exported.\n"
        "Audio output is structural only; playback and sound validity are not claimed.\n";
}

std::string take_value(int& index, const int argc, char* argv[], const std::string_view option) {
    if (index + 1 >= argc) {
        throw std::invalid_argument("Missing value after " + std::string(option));
    }
    return argv[++index];
}

Arguments parse_arguments(const int argc, char* argv[]) {
    Arguments result;
    for (int index = 1; index < argc; ++index) {
        const std::string_view argument(argv[index]);
        if (argument == "--help" || argument == "-h") {
            result.help = true;
        } else if (argument == "--allow-unknown-hashes") {
            result.allow_unknown = true;
        } else if (argument == "--check-data") {
            if (result.mode != Arguments::Mode::none) {
                throw std::invalid_argument("Choose exactly one of --check-data and --info");
            }
            result.mode = Arguments::Mode::check_data;
            result.directory = take_value(index, argc, argv, argument);
        } else if (argument == "--info") {
            if (result.mode != Arguments::Mode::none) {
                throw std::invalid_argument("Choose exactly one of --check-data and --info");
            }
            result.mode = Arguments::Mode::info;
            result.directory = take_value(index, argc, argv, argument);
        } else if (argument == "--table") {
            const std::string value = take_value(index, argc, argv, argument);
            const auto* begin = value.data();
            const auto* end = begin + value.size();
            const auto parsed = std::from_chars(begin, end, result.table);
            if (parsed.ec != std::errc{} || parsed.ptr != end || result.table < 1 || result.table > 13) {
                throw std::invalid_argument("--table requires an integer in 1..13");
            }
        } else {
            throw std::invalid_argument("Unknown argument: " + std::string(argument));
        }
    }
    if (result.help) {
        return result;
    }
    if (result.mode == Arguments::Mode::none) {
        throw std::invalid_argument("No operation selected; use --help");
    }
    if (result.mode == Arguments::Mode::info && (result.table == 0 || result.directory.empty())) {
        throw std::invalid_argument("--info requires both --table N and DIR");
    }
    if (result.mode == Arguments::Mode::check_data && result.table != 0) {
        throw std::invalid_argument("--table is only valid with --info");
    }
    return result;
}

std::string version_label(const epic::core::VersionInfo& version) {
    if (version.supported) {
        return version.kind == epic::core::ExecutableKind::launcher
                   ? "PINBALL.EXE supported"
                   : "EP" + std::to_string(version.table) + " supported";
    }
    return "DEVELOPMENT OVERRIDE - UNSUPPORTED HASH";
}

void print_warnings(const TableAssets& assets) {
    for (const auto& warning : assets.warnings) {
        std::cout << "Warning: " << warning << '\n';
    }
    for (const auto& warning : assets.sprites.warnings) {
        std::cout << "Warning: " << warning << '\n';
    }
    if (assets.version.development_override) {
        std::cout << "Warning: development hash override active; this edition is not supported\n";
    }
}

void print_info(const DataDirectory& data, const int table, const bool allow_unknown) {
    const epic::engine::TableLoadOptions options{allow_unknown};
    auto assets = epic::engine::load_table_assets(data, table, options);
    const std::string suffix = std::to_string(table);
    epic::engine::SfxBank sfx(data.read("SFX" + suffix + ".PIN", options.maximum_file_size));
    epic::engine::PsmFile psm(data.read("SONG" + suffix + ".PSM", options.maximum_file_size));

    const auto& exe = assets.executable;
    const auto& segments = assets.playfield.segments;
    std::cout << "Table: " << table << '\n'
              << "Name: " << assets.name << '\n'
              << "SHA-256: " << assets.version.actual_sha256 << '\n'
              << "Version: " << version_label(assets.version) << '\n'
              << "Entry CS:IP: " << hex(exe.entry_cs()) << ':' << hex(exe.entry_ip()) << '\n'
              << "Data segment: " << hex(exe.data_segment()) << '\n'
              << "Playfield segments: " << hex(segments.top) << ", " << hex(segments.bottom) << ", "
              << hex(segments.after) << '\n'
              << "Playfield: " << epic::core::PlayfieldImage::width << 'x'
              << epic::core::PlayfieldImage::height << " 8bpp @ " << hex(assets.playfield.file_offset)
              << " (" << assets.playfield.pixels.size() << " bytes)\n"
              << "Palette: @ " << hex(assets.palette.file_offset) << ", method "
              << epic::engine::to_string(assets.palette.method) << ", preview-match="
              << std::fixed << std::setprecision(4) << assets.palette.preview_match << '\n'
              << "Preview: " << assets.preview.width << 'x' << assets.preview.height
              << " PCX v5 8bpp, RLE-end=" << hex(assets.preview.rle_end)
              << ", palette=" << (assets.preview.has_palette ? "yes" : "no") << '\n'
              << "Sprites: " << assets.sprites.sprites.size()
              << " (lamp=" << assets.sprites.count_kind(epic::engine::SpriteKind::lamp)
              << ", flipper=" << assets.sprites.count_kind(epic::engine::SpriteKind::flipper)
              << ", digit=" << assets.sprites.count_kind(epic::engine::SpriteKind::digit)
              << ", animation=" << assets.sprites.count_kind(epic::engine::SpriteKind::animation)
              << ", ball=" << assets.sprites.count_kind(epic::engine::SpriteKind::ball)
              << ", pause=" << assets.sprites.count_kind(epic::engine::SpriteKind::pause_banner)
              << ", plunger=" << assets.sprites.count_kind(epic::engine::SpriteKind::plunger)
              << ", centre=" << assets.sprites.count_kind(epic::engine::SpriteKind::centre) << ")\n"
              << "Fonts: " << assets.sprites.fonts.size() << ", glyphs=" << assets.sprites.glyph_count() << '\n'
              << "Sprite sequences: " << assets.sprites.sequences.size() << '\n'
              << "Samples: " << sfx.samples().size() << " signed 8-bit launcher-trimmed ranges\n"
              << "PSM chunks: " << psm.chunks().size() << " (PBOD=" << psm.find_chunks("PBOD").size()
              << ", SONG=" << psm.find_chunks("SONG").size()
              << ", DSMP=" << psm.find_chunks("DSMP").size() << ")\n";
    print_warnings(assets);
}

bool check_launcher(const DataDirectory& data, const bool allow_unknown) {
    try {
        const auto bytes = data.read("PINBALL.EXE");
        const auto version = epic::core::identify_launcher(
            epic::core::sha256(std::span<const std::byte>(bytes)), allow_unknown);
        std::cout << "PINBALL.EXE: " << version.actual_sha256 << " - " << version_label(version) << '\n';
        return true;
    } catch (const std::exception& error) {
        std::cerr << "ERROR PINBALL.EXE: " << error.what() << '\n';
        return false;
    }
}

bool check_table(const DataDirectory& data, const int table, const bool allow_unknown) {
    const std::string suffix = std::to_string(table);
    try {
        const epic::engine::TableLoadOptions options{allow_unknown};
        auto assets = epic::engine::load_table_assets(data, table, options);
        epic::engine::SfxBank sfx(data.read("SFX" + suffix + ".PIN", options.maximum_file_size));
        epic::engine::PsmFile psm(data.read("SONG" + suffix + ".PSM", options.maximum_file_size));
        const auto& segments = assets.playfield.segments;
        std::cout << "EP" << table << ": " << version_label(assets.version)
                  << " hash=" << assets.version.actual_sha256
                  << " segments=" << hex(segments.top) << ',' << hex(segments.bottom) << ',' << hex(segments.after)
                  << " playfield=" << hex(assets.playfield.file_offset)
                  << " palette=" << hex(assets.palette.file_offset) << '(' 
                  << epic::engine::to_string(assets.palette.method) << ','
                  << std::fixed << std::setprecision(2) << assets.palette.preview_match << ')'
                  << " preview=" << assets.preview.width << 'x' << assets.preview.height
                  << " sprites=" << assets.sprites.sprites.size()
                  << " fonts=" << assets.sprites.fonts.size()
                  << " samples=" << sfx.samples().size()
                  << " psm-chunks=" << psm.chunks().size() << '\n';
        print_warnings(assets);
        return true;
    } catch (const std::exception& error) {
        std::cerr << "ERROR EP" << table << ": " << error.what() << '\n';
        return false;
    }
}

} // namespace

int main(const int argc, char* argv[]) {
    try {
        const auto arguments = parse_arguments(argc, argv);
        if (arguments.help) {
            help(std::cout);
            return 0;
        }
        const DataDirectory data(arguments.directory);
        if (arguments.mode == Arguments::Mode::info) {
            print_info(data, arguments.table, arguments.allow_unknown);
            return 0;
        }

        bool ok = check_launcher(data, arguments.allow_unknown);
        for (int table = 1; table <= 13; ++table) {
            ok = check_table(data, table, arguments.allow_unknown) && ok;
        }
        return ok ? 0 : 1;
    } catch (const std::exception& error) {
        std::cerr << "epic-data: " << error.what() << '\n';
        std::cerr << "Try 'epic-data --help'.\n";
        return 1;
    }
}
