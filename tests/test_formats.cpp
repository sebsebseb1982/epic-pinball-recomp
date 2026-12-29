#include "test_framework.h"
#include "synthetic.h"

#include "core/format_error.h"
#include "core/mz_image.h"
#include "core/pcx.h"
#include "engine/audio.h"
#include "engine/palette.h"
#include "engine/sprites.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace {

using epic::core::ByteBuffer;
using epic::core::FormatError;
using epic::test::synthetic::set_bytes;
using epic::test::synthetic::set_u16;
using epic::test::synthetic::set_u32;

TEST_CASE("PCX decodes RLE row padding literals and trailing palette") {
    const auto bytes = epic::test::synthetic::make_pcx();
    const auto image = epic::core::decode_pcx(bytes);
    CHECK(image.width == 3);
    CHECK(image.height == 2);
    CHECK(image.rle_end == 136);
    CHECK(image.palette_offset == 140);
    CHECK(image.has_palette);
    const std::vector<std::uint8_t> expected{1, 1, 1, 0xc0, 2, 3};
    CHECK(image.pixels == expected);
    CHECK(image.palette[0] == 0);
    CHECK(image.palette[1] == 1);
    CHECK(image.palette[255] == 255);
    CHECK(image.palette[256] == 0);
    CHECK(image.palette[767] == 255);

    auto without_palette = bytes;
    without_palette.resize(140);
    const auto no_palette = epic::core::decode_pcx(without_palette);
    CHECK(!no_palette.has_palette);
    CHECK(no_palette.pixels == expected);
}

TEST_CASE("PCX rejects truncated malformed and overflowing RLE streams") {
    const auto valid = epic::test::synthetic::make_pcx();
    CHECK_THROWS_AS(epic::core::decode_pcx(std::span<const std::byte>(valid).first(127)), FormatError);
    auto wrong_version = valid;
    wrong_version[1] = std::byte{4};
    CHECK_THROWS_AS(epic::core::decode_pcx(wrong_version), FormatError);
    auto wrong_planes = valid;
    wrong_planes[65] = std::byte{2};
    CHECK_THROWS_AS(epic::core::decode_pcx(wrong_planes), FormatError);
    auto zero_run = valid;
    set_bytes(zero_run, 128, {0xc0, 0x01});
    CHECK_THROWS_AS(epic::core::decode_pcx(zero_run), FormatError);
    auto overflowing_run = valid;
    set_bytes(overflowing_run, 128, {0xc9, 0x01});
    CHECK_THROWS_AS(epic::core::decode_pcx(overflowing_run), FormatError);
    const ByteBuffer truncated(valid.begin(), valid.begin() + 129);
    CHECK_THROWS_AS(epic::core::decode_pcx(truncated), FormatError);
}

TEST_CASE("Planar Mode X decoder interleaves four planes in pixel order") {
    ByteBuffer data(16, std::byte{0});
    set_u16(data, 0, 4);
    set_u16(data, 2, 8);
    set_u16(data, 4, 2); // width = 8 pixels
    set_u16(data, 6, 1);
    set_bytes(data, 8, {1, 5, 2, 6, 3, 7, 4, 8});
    CHECK(epic::engine::is_valid_planar(data, 0));
    const auto image = epic::engine::decode_planar(data, 0);
    CHECK(image.x == 4);
    CHECK(image.y == 8);
    CHECK(image.width == 8);
    CHECK(image.height == 1);
    CHECK(image.record_size == 16);
    const std::vector<std::uint8_t> expected{1, 2, 3, 4, 5, 6, 7, 8};
    CHECK(image.pixels == expected);

    auto truncated = data;
    truncated.pop_back();
    CHECK(!epic::engine::is_valid_planar(truncated, 0));
    CHECK_THROWS_AS(epic::engine::decode_planar(truncated, 0), FormatError);
    auto too_wide = data;
    set_u16(too_wide, 4, 31);
    CHECK(!epic::engine::is_valid_planar(too_wide, 0));
    auto outside = data;
    set_u16(outside, 0, 320);
    CHECK(!epic::engine::is_valid_planar(outside, 0));
}

TEST_CASE("Chunky and ball headers are bounded and position aware") {
    ByteBuffer positioned(12, std::byte{0});
    set_u16(positioned, 0, 7);
    set_u16(positioned, 2, 9);
    set_u16(positioned, 4, 2);
    set_u16(positioned, 6, 2);
    set_bytes(positioned, 8, {0, 1, 2, 3});
    const auto banner = epic::engine::decode_chunky(positioned, 0, true);
    CHECK(banner.has_position);
    CHECK(banner.x == 7);
    CHECK(banner.y == 9);
    CHECK(banner.width == 2);
    CHECK(banner.height == 2);
    CHECK(banner.record_size == 12);

    ByteBuffer ball(8, std::byte{0});
    set_u16(ball, 0, 2);
    set_u16(ball, 2, 2);
    set_bytes(ball, 4, {0, 1, 2, 3});
    const auto image = epic::engine::decode_chunky(ball, 0, false);
    CHECK(!image.has_position);
    CHECK(image.record_size == 8);
    const std::vector<std::uint8_t> expected{0, 1, 2, 3};
    CHECK(image.pixels == expected);
    auto truncated = ball;
    truncated.pop_back();
    CHECK_THROWS_AS(epic::engine::decode_chunky(truncated, 0, false), FormatError);
    auto empty = ball;
    set_u16(empty, 0, 0);
    CHECK_THROWS_AS(epic::engine::decode_chunky(empty, 0, false), FormatError);
}

TEST_CASE("Font decoder uses MSB-first bits and bounded glyph strides") {
    const ByteBuffer data{std::byte{0x80}, std::byte{0x40}, std::byte{0x20}, std::byte{0x08},
                          std::byte{0xf8}};
    const auto font = epic::engine::decode_font(data, 0, epic::engine::FontKind::font5, 1, 5, 5, 5);
    CHECK(font.glyph_count == 1);
    CHECK(font.width == 5);
    CHECK(font.height == 5);
    const std::vector<std::uint8_t> expected{
        1, 0, 0, 0, 0,
        0, 1, 0, 0, 0,
        0, 0, 1, 0, 0,
        0, 0, 0, 0, 1,
        1, 1, 1, 1, 1,
    };
    CHECK(font.pixels == expected);
    CHECK_THROWS_AS(epic::engine::decode_font(std::span<const std::byte>(data).first(4), 0,
                                              epic::engine::FontKind::font5, 1, 5, 5, 5),
                    FormatError);
    CHECK_THROWS_AS(epic::engine::decode_font(data, 0, epic::engine::FontKind::font8,
                                              0xffffffffU, 65536, 65536, 1),
                    FormatError);
}

TEST_CASE("SFX launcher ranges are trimmed bounded and signed") {
    epic::engine::SfxBank bank(epic::test::synthetic::make_sfx());
    CHECK(bank.header_size() == 112);
    CHECK(bank.table_entry_count() == 28);
    CHECK(bank.samples().size() == 2);
    CHECK(!bank.launcher_entry_limit_reached());
    CHECK(bank.samples()[0].raw_file_offset == 112);
    CHECK(bank.samples()[0].file_offset == 128);
    CHECK(bank.samples()[0].size == 24);
    CHECK(bank.samples()[1].file_offset == 176);
    CHECK(bank.samples()[1].size == 10);
    const auto samples = bank.signed_samples(0);
    CHECK(samples.size() == 24);
    CHECK(samples[0] == -128);
    CHECK(samples[1] == -1);
    CHECK(samples[2] == 127);
    CHECK(bank.signed_samples(1)[0] == -2);
    CHECK_THROWS_AS(bank.signed_samples(2), std::out_of_range);

    auto short_sample = epic::test::synthetic::make_sfx();
    set_u16(short_sample, 0, 39);
    CHECK_THROWS_AS(epic::engine::SfxBank(std::move(short_sample)), FormatError);
    auto outside = epic::test::synthetic::make_sfx();
    set_u16(outside, 0, 0xffff);
    CHECK_THROWS_AS(epic::engine::SfxBank(std::move(outside)), FormatError);
    auto small_header = epic::test::synthetic::make_sfx();
    set_u16(small_header, 2, 1);
    CHECK_THROWS_AS(epic::engine::SfxBank(std::move(small_header)), FormatError);
    auto truncated = epic::test::synthetic::make_sfx();
    truncated.resize(100);
    CHECK_THROWS_AS(epic::engine::SfxBank(std::move(truncated)), FormatError);
}

TEST_CASE("PSM parses generic chunks and rejects inconsistent sizes") {
    epic::engine::PsmFile psm(epic::test::synthetic::make_psm());
    CHECK(psm.chunks().size() == 3);
    CHECK(psm.find_chunks("TITL").size() == 1);
    CHECK(psm.find_chunks("SDFT").size() == 1);
    CHECK(psm.find_chunks("SONG").size() == 1);
    CHECK(psm.declared_payload_size() + 12U == psm.file_bytes().size());
    const auto title = psm.payload(0);
    CHECK(std::string(reinterpret_cast<const char*>(title.data()), title.size()) == "ABC");
    const auto sub_song = psm.payload(1);
    CHECK(std::string(reinterpret_cast<const char*>(sub_song.data()), sub_song.size()) == "MAINSONG");
    CHECK_THROWS_AS(psm.payload(3), std::out_of_range);
    CHECK_THROWS_AS(psm.find_chunks("BAD"), std::invalid_argument);

    auto wrong_magic = epic::test::synthetic::make_psm();
    wrong_magic[0] = std::byte{'X'};
    CHECK_THROWS_AS(epic::engine::PsmFile(std::move(wrong_magic)), FormatError);
    auto wrong_size = epic::test::synthetic::make_psm();
    set_u32(wrong_size, 4, static_cast<std::uint32_t>(wrong_size.size() - 11U));
    CHECK_THROWS_AS(epic::engine::PsmFile(std::move(wrong_size)), FormatError);
    auto bad_id = epic::test::synthetic::make_psm();
    bad_id[12] = std::byte{1};
    CHECK_THROWS_AS(epic::engine::PsmFile(std::move(bad_id)), FormatError);
    auto truncated = epic::test::synthetic::make_psm();
    truncated.pop_back();
    set_u32(truncated, 4, static_cast<std::uint32_t>(truncated.size() - 12U));
    CHECK_THROWS_AS(epic::engine::PsmFile(std::move(truncated)), FormatError);
}

epic::core::PcxImage synthetic_preview() {
    epic::core::PcxImage preview;
    preview.has_palette = true;
    for (std::size_t index = 0; index < preview.palette.size(); ++index) {
        preview.palette[index] = static_cast<std::uint8_t>(index % 251U);
    }
    return preview;
}

TEST_CASE("Preview palette matching exposes offset method and score") {
    const auto preview = synthetic_preview();
    auto bytes = epic::test::synthetic::make_mz();
    for (std::size_t index = 0; index < 600; ++index) {
        bytes[100 + index] = static_cast<std::byte>(preview.palette[index]);
    }
    epic::core::MzImage executable(std::move(bytes));
    const auto palette = epic::engine::find_ingame_palette(executable, preview, 9);
    CHECK(palette.file_offset == 100);
    CHECK(palette.method == epic::engine::PaletteMethod::preview_match);
    CHECK(std::abs(palette.preview_match - 1.0) < 0.000001);
    CHECK(epic::engine::to_string(palette.method) == "preview-match");

    auto bad_preview = preview;
    bad_preview.palette.fill(0xff);
    epic::core::MzImage no_match(epic::test::synthetic::make_mz());
    CHECK_THROWS_AS(epic::engine::find_ingame_palette(no_match, bad_preview, 9), FormatError);
}

TEST_CASE("Fade palette signature is required for EP1 through EP8") {
    const auto preview = synthetic_preview();
    auto bytes = epic::test::synthetic::make_mz();
    set_bytes(bytes, 0x70, {0x8d, 0x3e, 0x00, 0x00, 0xb9, 0x00, 0x03, 0xb0,
                            0x00, 0xf3, 0xaa, 0x8d, 0x36, 0x20, 0x00});
    for (std::size_t index = 0; index < 768; ++index) {
        bytes[0x80 + index] = static_cast<std::byte>(preview.palette[index]);
    }
    epic::core::MzImage executable(std::move(bytes));
    const auto palette = epic::engine::find_ingame_palette(executable, preview, 1);
    CHECK(palette.file_offset == 0x80);
    CHECK(palette.method == epic::engine::PaletteMethod::fade_code);
    CHECK(std::abs(palette.preview_match - 1.0) < 0.000001);

    epic::core::MzImage missing(epic::test::synthetic::make_mz());
    CHECK_THROWS_AS(epic::engine::find_ingame_palette(missing, preview, 1), FormatError);
}

} // namespace
