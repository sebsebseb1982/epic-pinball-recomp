#include "test_framework.h"

#include "core/sha256.h"
#include "platform/framebuffer.h"
#include "platform/viewer_options.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <span>
#include <string>
#include <vector>

namespace {

using epic::platform::AbgrFrame;
using epic::platform::IndexedFrame;
using epic::platform::ViewerOptions;

ViewerOptions parse(std::initializer_list<std::string> arguments) {
    std::vector<std::string> storage{"epic-pinball"};
    storage.insert(storage.end(), arguments.begin(), arguments.end());
    std::vector<char*> argv;
    for (auto& argument : storage) {
        argv.push_back(argument.data());
    }
    return epic::platform::parse_viewer_arguments(static_cast<int>(argv.size()), argv.data());
}

std::uint32_t read_u32(const std::vector<std::uint8_t>& bytes, const std::size_t offset) {
    return static_cast<std::uint32_t>(bytes.at(offset)) |
           (static_cast<std::uint32_t>(bytes.at(offset + 1U)) << 8U) |
           (static_cast<std::uint32_t>(bytes.at(offset + 2U)) << 16U) |
           (static_cast<std::uint32_t>(bytes.at(offset + 3U)) << 24U);
}

std::string hash_bytes(const std::vector<std::uint8_t>& bytes) {
    return epic::core::sha256(std::as_bytes(std::span<const std::uint8_t>(bytes)));
}

IndexedFrame palette_fixture() {
    IndexedFrame frame{2, 2, {0, 1, 2, 3}, {}};
    constexpr std::array<std::uint8_t, 12> colors{0x12, 0x34, 0x56, 0x78, 0x9a, 0xbc,
                                                  0xde, 0xf0, 0x12, 0x34, 0x56, 0x78};
    std::copy(colors.begin(), colors.end(), frame.palette.begin());
    return frame;
}

} // namespace

TEST_CASE("viewer palette indices convert to packed ABGR8888") {
    const auto indexed = palette_fixture();
    const auto frame = epic::platform::to_abgr(indexed);
    CHECK(frame.width == 2 && frame.height == 2);
    CHECK(frame.pixels[0] == 0xff563412U);
    CHECK(frame.pixels[1] == 0xffbc9a78U);
    CHECK(frame.pixels[2] == 0xff12f0deU);
    CHECK(frame.pixels[3] == 0xff785634U);
    CHECK(epic::platform::pack_abgr8888(0x12, 0x34, 0x56, 0x78) == 0x78563412U);

    // Hash a defined little-endian byte representation so the fixture is
    // independent of the host's integer endianness.
    std::vector<std::uint8_t> bytes;
    for (const std::uint32_t pixel : frame.pixels) {
        bytes.push_back(static_cast<std::uint8_t>(pixel & 0xffU));
        bytes.push_back(static_cast<std::uint8_t>((pixel >> 8U) & 0xffU));
        bytes.push_back(static_cast<std::uint8_t>((pixel >> 16U) & 0xffU));
        bytes.push_back(static_cast<std::uint8_t>((pixel >> 24U) & 0xffU));
    }
    CHECK(hash_bytes(indexed.pixels) == "054edec1d0211f624fed0cbca9d4f9400b0e491c43742af2c5b0abebf0c990d8");
    CHECK(hash_bytes(bytes) == "11a0b3de8e8b80aea436dbfc54c790e7c64fd59111aa0162e3551690a964c10c");
}

TEST_CASE("viewer rejects inconsistent framebuffer sizes") {
    IndexedFrame indexed{2, 2, {0, 1, 2}, {}};
    CHECK_THROWS_AS(epic::platform::validate_indexed_frame(indexed), std::invalid_argument);
    AbgrFrame abgr{2, 2, {0, 1, 2}};
    CHECK_THROWS_AS(epic::platform::validate_abgr_frame(abgr), std::invalid_argument);
    AbgrFrame huge{epic::platform::maximum_frame_pixels + 1U, 1, {}};
    CHECK_THROWS_AS(epic::platform::validate_abgr_frame(huge), std::invalid_argument);
}

TEST_CASE("viewer camera clamps and clips source rows") {
    IndexedFrame source{4, 5, {}, {}};
    source.pixels.resize(20);
    for (std::size_t index = 0; index < source.pixels.size(); ++index) {
        source.pixels[index] = static_cast<std::uint8_t>(index);
    }
    const auto top = epic::platform::extract_camera(source, 3, -100);
    const std::vector<std::uint8_t> expected_top{0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11};
    CHECK(top.pixels == expected_top);
    const auto bottom = epic::platform::extract_camera(source, 3, 100);
    const std::vector<std::uint8_t> expected_bottom{8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19};
    CHECK(bottom.pixels == expected_bottom);
    const auto middle = epic::platform::extract_camera(source, 3, 1);
    CHECK(middle.pixels.front() == 4 && middle.pixels.back() == 15);
    CHECK_THROWS_AS(epic::platform::extract_camera(source, 0, 0), std::invalid_argument);
    CHECK_THROWS_AS(epic::platform::extract_camera(source, 6, 0), std::invalid_argument);
}

TEST_CASE("viewer integer scaling duplicates pixels and enforces bounds") {
    const AbgrFrame source{2, 1,
                           {epic::platform::pack_abgr8888(255, 0, 0),
                            epic::platform::pack_abgr8888(0, 0, 255)}};
    const auto scaled = epic::platform::scale_abgr(source, 2);
    CHECK(scaled.width == 4 && scaled.height == 2);
    for (std::size_t row = 0; row < 2; ++row) {
        CHECK(scaled.pixels[row * 4U] == source.pixels[0]);
        CHECK(scaled.pixels[row * 4U + 1U] == source.pixels[0]);
        CHECK(scaled.pixels[row * 4U + 2U] == source.pixels[1]);
        CHECK(scaled.pixels[row * 4U + 3U] == source.pixels[1]);
    }
    CHECK_THROWS_AS(epic::platform::scale_abgr(source, 0), std::invalid_argument);
    CHECK_THROWS_AS(epic::platform::scale_abgr(source, epic::platform::maximum_output_scale + 1U),
                    std::invalid_argument);
}

TEST_CASE("viewer BMP is bounded bottom-up BGR with row padding") {
    const AbgrFrame source{1, 2,
                           {epic::platform::pack_abgr8888(0x12, 0x34, 0x56),
                            epic::platform::pack_abgr8888(0x78, 0x9a, 0xbc)}};
    const auto bmp = epic::platform::encode_bmp(source);
    CHECK(bmp.size() == 62);
    CHECK(bmp[0] == 'B' && bmp[1] == 'M');
    CHECK(read_u32(bmp, 2) == 62);
    CHECK(read_u32(bmp, 10) == 54);
    CHECK(read_u32(bmp, 18) == 1);
    CHECK(read_u32(bmp, 22) == 2);
    CHECK(read_u32(bmp, 28) == 24);
    CHECK(read_u32(bmp, 34) == 8);
    const std::vector<std::uint8_t> expected_pixels{0xbc, 0x9a, 0x78, 0,
                                                    0x56, 0x34, 0x12, 0};
    CHECK(std::equal(expected_pixels.begin(), expected_pixels.end(), bmp.begin() + 54));
    CHECK(hash_bytes(bmp) == "e0abdf7cf51d9a516a82695babb9be766bcc72fa248b9db83afd15c8c69279e5");
}

TEST_CASE("viewer synthetic framebuffer has stable dimensions and hashes") {
    const auto frame = epic::platform::make_synthetic_playfield();
    CHECK(frame.width == 320 && frame.height == 400);
    CHECK(frame.pixels.size() == 128000);
    CHECK(hash_bytes(frame.pixels) == "0ee59d8046fbd56c9256a2644fddb15fbe775703a351a86b56ef203a22c0b158");
    const std::vector<std::uint8_t> palette(frame.palette.begin(), frame.palette.end());
    CHECK(hash_bytes(palette) == "1bcc06e8be26bce91afa8952f2117358ed97ec6c96a6af66687c5e1c86fdae75");
}

TEST_CASE("viewer static sprite blits clip and respect transparency") {
    epic::engine::Sprite sprite;
    sprite.name = "synthetic";
    sprite.width = 2;
    sprite.height = 2;
    sprite.pixels = {std::uint8_t{1}, std::uint8_t{2}, std::uint8_t{3}, std::uint8_t{4}};
    sprite.transparent_index = std::uint8_t{2};
    IndexedFrame frame{2, 2, std::vector<std::uint8_t>(4, std::uint8_t{0}), {}};
    epic::platform::blit_sprite(frame, sprite, 0, 0);
    const std::vector<std::uint8_t> expected{std::uint8_t{1}, std::uint8_t{0}, std::uint8_t{3},
                                             std::uint8_t{4}};
    CHECK(frame.pixels == expected);
    std::fill(frame.pixels.begin(), frame.pixels.end(), std::uint8_t{0});
    epic::platform::blit_sprite(frame, sprite, -1, -1);
    const std::vector<std::uint8_t> clipped{std::uint8_t{4}, std::uint8_t{0}, std::uint8_t{0},
                                            std::uint8_t{0}};
    CHECK(frame.pixels == clipped);
}

TEST_CASE("viewer CLI accepts the complete headless compatibility surface") {
    const auto options = parse({"--data", "data", "--table", "13", "--viewer", "--fullscreen",
                                "--saves", "saves", "--headless", "--frames", "2",
                                "--snapshot", "capture.bmp", "--full", "--camera-y", "999",
                                "--scale", "4"});
    CHECK(options.viewer && options.headless && options.fullscreen && options.full);
    CHECK(options.table == 13 && options.table_explicit);
    CHECK(options.frames == 2 && options.camera_y == 999 && options.scale == 4);
    CHECK(options.saves == std::filesystem::path("saves"));
    CHECK(options.snapshot == std::filesystem::path("capture.bmp"));
    CHECK(options.uses_real_data());

    const auto synthetic = parse({"--smoke-test", "--frames", "2"});
    CHECK(!synthetic.uses_real_data());
    const auto real_smoke = parse({"--data", "data", "--smoke-test", "--frames", "2"});
    CHECK(real_smoke.uses_real_data());
    const auto headless_only = parse({"--headless", "--frames", "1", "--data", "data"});
    CHECK(headless_only.uses_real_data());
    CHECK(parse({"--help"}).help);
    CHECK(parse({"--version"}).version);
}

TEST_CASE("viewer CLI refuses unknown malformed and ambiguous arguments") {
    CHECK_THROWS_AS((parse({"--bogus"})), std::invalid_argument);
    CHECK_THROWS_AS((parse({"--viewer", "--table", "0"})), std::invalid_argument);
    CHECK_THROWS_AS((parse({"--viewer", "--table", "14"})), std::invalid_argument);
    CHECK_THROWS_AS((parse({"--viewer", "--table", "abc"})), std::invalid_argument);
    CHECK_THROWS_AS((parse({"--viewer", "--data"})), std::invalid_argument);
    CHECK_THROWS_AS((parse({"--viewer", "--frames", "2"})), std::invalid_argument);
    CHECK_THROWS_AS((parse({"--smoke-test"})), std::invalid_argument);
    CHECK_THROWS_AS((parse({"--smoke-test", "--frames", "0"})), std::invalid_argument);
    CHECK_THROWS_AS((parse({"--viewer", "--scale", "5"})), std::invalid_argument);
    CHECK_THROWS_AS((parse({"--viewer", "--snapshot", "capture.bmp"})), std::invalid_argument);
    CHECK_THROWS_AS((parse({"--viewer", "--table", "1", "--table", "2"})), std::invalid_argument);
    CHECK_THROWS_AS((parse({"--viewer", "--camera-y", "nope"})), std::invalid_argument);
}

TEST_CASE("viewer snapshots cannot be written inside the data directory") {
    CHECK_THROWS_AS((parse({"--data", "data", "--viewer", "--headless", "--frames", "1",
                            "--snapshot", "data/capture.bmp"})),
                    std::invalid_argument);
    CHECK_THROWS_AS((parse({"--data", "data", "--viewer", "--headless", "--frames", "1",
                            "--snapshot", "data/../data/capture.bmp"})),
                    std::invalid_argument);
    const auto sibling = parse({"--data", "data", "--viewer", "--headless", "--frames", "1",
                                "--snapshot", "data2/capture.bmp"});
    CHECK(sibling.snapshot == std::filesystem::path("data2/capture.bmp"));
    CHECK_THROWS_AS((parse({"--data", "data", "--viewer", "--headless", "--frames", "1",
                            "--snapshot", "capture.png"})),
                    std::invalid_argument);
}
