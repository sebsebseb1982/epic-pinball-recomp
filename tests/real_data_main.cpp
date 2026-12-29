#include "core/data_locator.h"
#include "core/sha256.h"
#include "core/version.h"
#include "engine/audio.h"
#include "engine/table_assets.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace {

void expect(const bool condition, const std::string& message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

template <typename Function>
void run_test(const std::string& name, Function&& function, int& failures) {
    try {
        function();
        std::cout << "[PASS] " << name << '\n';
    } catch (const std::exception& error) {
        ++failures;
        std::cerr << "[FAIL] " << name << ": " << error.what() << '\n';
    }
}

std::vector<std::uint8_t> read_oracle_npy(const std::filesystem::path& path, const std::size_t expected_size) {
    const auto bytes = epic::core::read_file_bytes(path, 2U * 1024U * 1024U);
    expect(bytes.size() >= 10, "Oracle NPY header is truncated: " + path.string());
    constexpr std::array<std::byte, 6> magic{std::byte{0x93}, std::byte{'N'}, std::byte{'U'},
                                             std::byte{'M'}, std::byte{'P'}, std::byte{'Y'}};
    expect(std::equal(magic.begin(), magic.end(), bytes.begin()), "Oracle is not an NPY file: " + path.string());
    expect(bytes[6] == std::byte{1}, "Only NPY v1 oracles are supported: " + path.string());
    const std::size_t header_size = static_cast<std::size_t>(std::to_integer<std::uint8_t>(bytes[8])) |
                                    (static_cast<std::size_t>(std::to_integer<std::uint8_t>(bytes[9])) << 8U);
    const std::size_t data_offset = 10U + header_size;
    expect(data_offset <= bytes.size() && expected_size == bytes.size() - data_offset,
           "Oracle NPY payload size mismatch: " + path.string());
    std::vector<std::uint8_t> result;
    result.reserve(expected_size);
    for (std::size_t index = 0; index < expected_size; ++index) {
        result.push_back(std::to_integer<std::uint8_t>(bytes[data_offset + index]));
    }
    return result;
}

void validate_oracles(const epic::engine::TableAssets& assets, const std::filesystem::path& directory) {
    const auto playfield = read_oracle_npy(directory / "playfield_idx.npy", assets.playfield.pixels.size());
    expect(playfield == assets.playfield.pixels, "Playfield pixels differ from local oracle");

    const auto json_bytes = epic::core::read_file_bytes(directory / "palette.json", 1024U * 1024U);
    const std::string json(reinterpret_cast<const char*>(json_bytes.data()), json_bytes.size());
    std::vector<int> values;
    for (std::size_t position = 0; position < json.size();) {
        if (json[position] < '0' || json[position] > '9') {
            ++position;
            continue;
        }
        int value = 0;
        const auto parsed = std::from_chars(json.data() + position, json.data() + json.size(), value);
        expect(parsed.ec == std::errc{}, "Invalid integer in palette oracle");
        values.push_back(value);
        position = static_cast<std::size_t>(parsed.ptr - json.data());
    }
    expect(values.size() == assets.palette.colors.size(), "Palette oracle does not contain 768 values");
    for (std::size_t index = 0; index < values.size(); ++index) {
        expect(values[index] >= 0 && values[index] <= 255 &&
                   assets.palette.colors[index] == static_cast<std::uint8_t>(values[index]),
               "Palette bytes differ from local oracle at index " + std::to_string(index));
    }
}

std::size_t sequence_count(const epic::engine::SpriteSet& sprites, const epic::engine::SpriteKind kind) {
    std::size_t result = 0;
    for (const auto& sequence : sprites.sequences) {
        result += sequence.kind == kind ? 1U : 0U;
    }
    return result;
}

void validate_table(const epic::core::DataDirectory& data, const int table) {
    constexpr std::array<std::size_t, 13> playfield_offsets{
        0x7230, 0x6a40, 0x62f0, 0x7220, 0x5900, 0x7160, 0x6a20,
        0x77f0, 0x56a0, 0x4da0, 0x5270, 0x5450, 0x5470,
    };
    constexpr std::array<std::size_t, 13> palette_offsets{
        0x1310, 0x49cf, 0x42d5, 0x4e95, 0x394c, 0x4e08, 0x4a5a,
        0x5138, 0x0dc0, 0x0bda, 0x0bb5, 0x0b0a, 0x0b59,
    };
    constexpr std::array<double, 13> palette_scores{
        1.00, 0.76, 0.67, 0.77, 0.72, 0.76, 0.82, 0.09, 0.93, 1.00, 0.85, 0.89, 0.94,
    };
    constexpr std::array<std::uint16_t, 39> segments{
        0x06e3, 0x1683, 0x2623, 0x0664, 0x1604, 0x25a4, 0x05ef, 0x158f, 0x252f,
        0x06e2, 0x1682, 0x2622, 0x0550, 0x14f0, 0x2490, 0x06d6, 0x1676, 0x2616,
        0x0662, 0x1602, 0x25a2, 0x073f, 0x16df, 0x267f, 0x052a, 0x14ca, 0x246a,
        0x049a, 0x143a, 0x23da, 0x04e7, 0x1487, 0x2427, 0x0505, 0x14a5, 0x2445,
        0x0507, 0x14a7, 0x2447,
    };
    constexpr std::array<std::size_t, 13> lamp_table_offsets{
        0x2802d, 0x278d9, 0x27181, 0x280dd, 0x276cb, 0x2baf3, 0x2782d,
        0x278c1, 0x26116, 0x258ee, 0x25c3a, 0x25e7e, 0x25fb2,
    };
    constexpr std::array<std::size_t, 13> first_ball_offsets{
        0x7086, 0x689c, 0x6113, 0x7077, 0x571d, 0x6f73, 0x686f,
        0x72dc, 0x54e2, 0x4bed, 0x50b9, 0x52ab, 0x52ce,
    };
    constexpr std::array<std::size_t, 13> lamp_counts{124, 112, 80, 106, 96, 106, 74, 120, 148, 164, 114, 126, 132};
    constexpr std::array<std::size_t, 13> flipper_counts{8, 8, 8, 16, 8, 8, 8, 8, 8, 8, 8, 12, 8};
    constexpr std::array<std::size_t, 13> ball_counts{1, 1, 1, 1, 1, 1, 1, 5, 1, 1, 1, 1, 1};
    constexpr std::array<std::size_t, 13> animation_counts{0, 6, 6, 7, 0, 63, 0, 0, 15, 6, 0, 0, 0};
    constexpr std::array<std::size_t, 13> total_sprite_counts{
        146, 140, 108, 143, 118, 191, 96, 157, 173, 180, 124, 140, 142,
    };

    const std::size_t index = static_cast<std::size_t>(table - 1);
    const std::string suffix = std::to_string(table);
    const auto executable_path = data.require("EP" + suffix + ".EXE");
    const std::string hash = epic::core::sha256_file(executable_path);
    expect(hash == epic::core::expected_table_sha256(table), "unexpected EP" + suffix + " SHA-256 " + hash);
    const auto identified = epic::core::identify_table_executable(table, hash);
    expect(identified.supported && identified.table == table, "version identification failed");

    auto assets = epic::engine::load_table_assets(data, table);
    expect(assets.version.supported, "TableAssets accepted an unsupported hash");
    expect(assets.name != "Table " + suffix, "ID name was not read");
    expect(assets.playfield.file_offset == playfield_offsets[index], "playfield offset mismatch");
    expect(assets.playfield.pixels.size() == 128000, "playfield size mismatch");
    expect(assets.playfield.segments.top == segments[index * 3], "top segment mismatch");
    expect(assets.playfield.segments.bottom == segments[index * 3 + 1], "bottom segment mismatch");
    expect(assets.playfield.segments.after == segments[index * 3 + 2], "after segment mismatch");
    expect(assets.executable.data_segment() == (table == 1 ? 0x15 : 0x0e), "data segment mismatch");
    expect(assets.preview.width == 320 && assets.preview.height == 200, "preview dimensions mismatch");
    expect(assets.preview.pixels.size() == 64000, "preview pixel count mismatch");
    expect(assets.preview.has_palette, "preview palette missing");
    expect(assets.preview.rle_end <= assets.preview.palette_offset, "preview palette overlaps RLE");
    expect(assets.palette.file_offset == palette_offsets[index], "palette offset mismatch");
    expect(assets.palette.method == (table <= 8 ? epic::engine::PaletteMethod::fade_code
                                                : epic::engine::PaletteMethod::preview_match),
           "palette method mismatch");
    expect(std::abs(assets.palette.preview_match - palette_scores[index]) <= 0.0051,
           "palette match score mismatch");
    if (table == 8) {
        expect(assets.palette.file_offset == 0x5138, "EP8 must use palette offset 0x5138");
    }

    const auto& sprites = assets.sprites;
    expect(sprites.lamp_table_offset == lamp_table_offsets[index], "lamp table offset mismatch");
    expect(sprites.count_kind(epic::engine::SpriteKind::lamp) == lamp_counts[index], "lamp count mismatch");
    expect(sprites.count_kind(epic::engine::SpriteKind::flipper) == flipper_counts[index],
           "flipper frame count mismatch");
    expect(sprites.count_kind(epic::engine::SpriteKind::ball) == ball_counts[index], "ball count mismatch");
    expect(sprites.count_kind(epic::engine::SpriteKind::animation) == animation_counts[index],
           "animation count mismatch");
    expect(sprites.sprites.size() == total_sprite_counts[index], "total sprite count mismatch");
    expect(sprites.count_kind(epic::engine::SpriteKind::digit) == (table <= 8 ? 11U : 0U),
           "digit count/stub handling mismatch");
    expect(sprites.count_kind(epic::engine::SpriteKind::pause_banner) == (table <= 8 ? 1U : 0U),
           "pause banner count mismatch");
    expect(sprites.count_kind(epic::engine::SpriteKind::plunger) == (table == 8 ? 0U : 1U),
           "plunger count mismatch");
    expect(sprites.count_kind(epic::engine::SpriteKind::centre) == (table == 8 ? 12U : 0U),
           "centre-set count mismatch");
    expect(sprites.fonts.size() == (table <= 8 ? 2U : 3U), "font bank count mismatch");
    expect(sprites.glyph_count() == (table <= 8 ? 142U : 193U), "font glyph count mismatch");
    expect(sequence_count(sprites, epic::engine::SpriteKind::flipper) == 1, "flipper sequence count mismatch");
    expect(sequence_count(sprites, epic::engine::SpriteKind::digit) == (table <= 8 ? 1U : 0U),
           "digit sequence count mismatch");

    std::vector<std::size_t> ball_offsets;
    for (const auto& sprite : sprites.sprites) {
        expect(sprite.pixels.size() == static_cast<std::size_t>(sprite.width) * sprite.height,
               "sprite pixel buffer size mismatch: " + sprite.name);
        expect(sprite.file_offset <= assets.executable.image_end() &&
                   sprite.record_size <= assets.executable.image_end() - sprite.file_offset,
               "sprite record outside load image: " + sprite.name);
        if (sprite.kind == epic::engine::SpriteKind::ball) {
            ball_offsets.push_back(sprite.file_offset);
            expect(sprite.transparent_index.has_value() && *sprite.transparent_index == 0,
                   "ball transparency mismatch");
        }
    }
    for (const auto& font : sprites.fonts) {
        expect(font.pixels.size() == static_cast<std::size_t>(font.glyph_count) * font.width * font.height,
               "font pixel buffer size mismatch");
        expect(font.file_offset <= assets.executable.image_end() &&
                   static_cast<std::size_t>(font.glyph_count) * font.bytes_per_glyph <=
                       assets.executable.image_end() - font.file_offset,
               "font data outside load image");
    }
    expect(!ball_offsets.empty() && ball_offsets.front() == first_ball_offsets[index], "ball offset mismatch");
    if (table == 8) {
        const std::vector<std::size_t> expected{0x72dc, 0x73b4, 0x748b, 0x7563, 0x763e};
        expect(ball_offsets == expected, "EP8 ball variant offsets mismatch");
    }
    for (const auto& sequence : sprites.sequences) {
        if (sequence.kind == epic::engine::SpriteKind::flipper) {
            expect(sequence.sprite_indices.size() == flipper_counts[index], "flipper sequence length mismatch");
        }
        for (const std::size_t sprite_index : sequence.sprite_indices) {
            expect(sprite_index < sprites.sprites.size(), "sequence sprite index outside sprite array");
        }
    }

    const char* oracle = std::getenv("EPIC_PINBALL_ORACLE_DIR");
    if (oracle != nullptr && *oracle != '\0') {
        validate_oracles(assets, std::filesystem::path(oracle) / ("EP" + suffix));
    }
}

void validate_audio(const epic::core::DataDirectory& data, const int table) {
    constexpr std::array<std::size_t, 14> sample_counts{5, 19, 18, 13, 16, 8, 20, 19, 16, 18, 18, 18, 18, 20};
    const std::string suffix = std::to_string(table);
    const auto sfx_path = data.require("SFX" + suffix + ".PIN");
    const auto sfx_file_size = std::filesystem::file_size(sfx_path);
    epic::engine::SfxBank sfx(data.read("SFX" + suffix + ".PIN"));
    expect(sfx.samples().size() == sample_counts[static_cast<std::size_t>(table)], "SFX sample count mismatch");
    for (std::size_t index = 0; index < sfx.samples().size(); ++index) {
        const auto& sample = sfx.samples()[index];
        expect(sample.index == index, "SFX sample index mismatch");
        expect(sample.size > 0, "empty real SFX sample");
        expect(sample.file_offset <= sfx_file_size && sample.size <= sfx_file_size - sample.file_offset,
               "SFX launcher range outside file");
        expect(sfx.sample_bytes(index).size() == sample.size, "SFX byte span size mismatch");
        expect(sfx.signed_samples(index).size() == sample.size, "SFX signed span size mismatch");
    }

    epic::engine::PsmFile psm(data.read("SONG" + suffix + ".PSM"));
    expect(!psm.chunks().empty(), "PSM has no chunks");
    expect(static_cast<std::uint64_t>(psm.declared_payload_size()) + 12U == psm.file_bytes().size(),
           "PSM declared size mismatch");
    expect(psm.find_chunks("SONG").size() == 1, "PSM SONG chunk count mismatch");
    expect(psm.find_chunks("SDFT").size() == 1, "PSM SDFT chunk count mismatch");
    expect(!psm.find_chunks("PBOD").empty(), "PSM has no PBOD chunks");
    expect(!psm.find_chunks("DSMP").empty(), "PSM has no DSMP chunks");
    const auto sdft = psm.payload(psm.find_chunks("SDFT").front());
    expect(std::string(reinterpret_cast<const char*>(sdft.data()), sdft.size()) == "MAINSONG",
           "PSM subsong name mismatch");
    for (std::size_t index = 0; index < psm.chunks().size(); ++index) {
        expect(psm.payload(index).size() == psm.chunks()[index].payload_size, "PSM payload size mismatch");
    }
}

} // namespace

int main() {
    const char* environment = std::getenv("EPIC_PINBALL_DATA");
    const bool explicit_root = environment != nullptr && *environment != '\0';
    const std::filesystem::path root = explicit_root ? std::filesystem::path(environment)
                                                     : std::filesystem::path(EPIC_SOURCE_DATA_DIR);
    std::error_code error;
    if (!std::filesystem::is_directory(root, error)) {
        if (explicit_root) {
            std::cerr << "EPIC_PINBALL_DATA is not a directory: " << root << '\n';
            return 1;
        }
        std::cout << "SKIP: no real data directory (set EPIC_PINBALL_DATA to run these tests)\n";
        return 77;
    }

    std::string missing;
    try {
        const epic::core::DataDirectory data(root);
        const auto check_file = [&](const std::string& filename) {
            if (missing.empty() && data.find(filename) == nullptr) {
                missing = filename;
            }
        };
        check_file("PINBALL.EXE");
        for (int table = 1; table <= 13 && missing.empty(); ++table) {
            const std::string suffix = std::to_string(table);
            check_file("EP" + suffix + ".EXE");
            check_file("EP" + suffix + ".DAT");
            check_file("ID" + suffix + ".DAT");
        }
        for (int table = 0; table <= 13 && missing.empty(); ++table) {
            const std::string suffix = std::to_string(table);
            check_file("SFX" + suffix + ".PIN");
            check_file("SONG" + suffix + ".PSM");
        }
    } catch (const std::exception& exception) {
        if (explicit_root) {
            std::cerr << "Cannot index EPIC_PINBALL_DATA: " << exception.what() << '\n';
            return 1;
        }
        std::cout << "SKIP: cannot index the default real data directory\n";
        return 77;
    }
    if (!missing.empty()) {
        if (explicit_root) {
            std::cerr << "EPIC_PINBALL_DATA is incomplete; missing " << missing << '\n';
            return 1;
        }
        std::cout << "SKIP: default real data is incomplete; missing " << missing << '\n';
        return 77;
    }

    int failures = 0;
    try {
        const epic::core::DataDirectory data(root);
        run_test("PINBALL.EXE", [&] {
            const auto path = data.require("PINBALL.EXE");
            const auto hash = epic::core::sha256_file(path);
            expect(hash == epic::core::expected_launcher_sha256(), "launcher SHA-256 mismatch");
            expect(epic::core::identify_launcher(hash).supported, "launcher version refused");
        }, failures);
        for (int table = 1; table <= 13; ++table) {
            run_test("EP" + std::to_string(table), [&, table] { validate_table(data, table); }, failures);
        }
        for (int table = 0; table <= 13; ++table) {
            run_test("SFX" + std::to_string(table) + "/SONG" + std::to_string(table),
                     [&, table] { validate_audio(data, table); }, failures);
        }
    } catch (const std::exception& exception) {
        std::cerr << "Real-data test setup failed: " << exception.what() << '\n';
        return 1;
    }

    if (failures != 0) {
        std::cerr << failures << " real-data checks failed\n";
        return 1;
    }
    std::cout << "Real-data validation passed: 13 tables, 14 SFX banks, 14 PSM modules\n";
    return 0;
}
