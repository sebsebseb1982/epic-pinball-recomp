// Optional real-data check: the production kernel decoded from the user's EXE
// against the independent runners, for every F5 message and both effect-8 hints.
#include "ep1_dmd_kernel_oracle.h"

#include "core/mz_image.h"
#include "engine/table_assets.h"
#include "core/data_locator.h"
#include "game/ep1_rules.h"

#include <filesystem>
#include <iostream>

namespace {

using epic::game::Ep1DmdKernel;
using epic::test::compare_dmd_message;
using epic::test::require;

std::vector<std::uint8_t> ds_text(const std::vector<std::uint8_t>& ds, const std::size_t address) {
    const auto begin = ds.begin() + static_cast<std::ptrdiff_t>(address);
    return {begin, std::find(begin, ds.end(), std::uint8_t{0})};
}

void run(const std::filesystem::path& root) {
    const epic::core::DataDirectory directory(root);
    const auto assets = epic::engine::load_table_assets(directory, 1);
    const auto presentation = epic::game::Ep1PresentationData::from_executable(assets.executable);
    require(presentation.dmd_kernel_data.has_value(), "real EP1 kernel data does not decode");
    const auto& data = *presentation.dmd_kernel_data;
    const auto& ds = presentation.data_segment;
    require(presentation.dmd_data_layout->initial_counter == 0, "real EP1 starts with a live message");
    // The kernel's own font bytes must describe the fonts the sprite scan finds.
    const auto fonts = epic::test::dmd_fonts(data);
    for (const auto& font : fonts.fonts) {
        const auto found = std::ranges::find(assets.sprites.fonts, font.kind, &epic::engine::Font::kind);
        require(found != assets.sprites.fonts.end() && found->pixels == font.pixels,
                "kernel and sprite-scan fonts differ");
    }

    Ep1DmdKernel kernel(data);
    unsigned ticks = 0;
    ticks += compare_dmd_message(kernel, data, ds_text(ds, 0x941), 1, 0x0280,
                                 {{0, ds_text(ds, 0x95e), Ep1DmdKernel::append_font5_routine, 0x11c0}}, 400);
    ticks += compare_dmd_message(kernel, data, ds_text(ds, 0x562), 0x0103, 0x3e80, {}, 350);
    // The two armed physical-system hints: drop bank and right hole.
    ticks += compare_dmd_message(kernel, data, ds_text(ds, 881), 8, 3840, {}, 400);
    ticks += compare_dmd_message(kernel, data, ds_text(ds, 1458), 8, 3200, {}, 400);
    // Multiball: the three award texts, the FB jackpot and every countdown value.
    for (const std::size_t pointer : {0x6dbU, 0x6dfU, 0x6e3U}) {
        const auto address = static_cast<std::size_t>(ds[pointer] | (ds[pointer + 1] << 8));
        ticks += compare_dmd_message(kernel, data, ds_text(ds, address), 0x0101, 0x0c80, {}, 400);
    }
    ticks += compare_dmd_message(kernel, data, ds_text(ds, 0x9b7), 0x0103, 0x3e80, {}, 350);
    for (std::size_t mode = 1; mode <= 4; ++mode) {
        const auto address = static_cast<std::size_t>(ds[0x66f + 2 * mode] | (ds[0x670 + 2 * mode] << 8));
        for (unsigned seconds = 1; seconds <= 29; ++seconds) {
            const std::string digits{seconds < 10 ? ' ' : static_cast<char>('0' + seconds / 10),
                                     static_cast<char>('0' + seconds % 10)};
            ticks += compare_dmd_message(
                kernel, data, ds_text(ds, address), 1, 0x0140,
                {{0, epic::test::dmd_text(digits), Ep1DmdKernel::append_font8_routine, 0x12c3}}, 400);
        }
    }
    // F9: installation texts and hints, then every message with its appended line.
    for (const std::size_t address : {0x43fU, 0x456U, 0x468U, 0x47bU, 0x493U, 0x4d5U, 0x4f0U, 0x50eU,
                                      0x52bU, 0x548U}) {
        ticks += compare_dmd_message(kernel, data, ds_text(ds, address), 1, 0x0640, {}, 400);
    }
    ticks += compare_dmd_message(kernel, data, ds_text(ds, 0x4c1), 0x0101, 0x4b00,
                                 {{0, ds_text(ds, 0x4d0), Ep1DmdKernel::append_font8_routine, 0x6480}}, 400);
    ticks += compare_dmd_message(kernel, data, ds_text(ds, 0x9c2), 0x000b, 0x0280,
                                 {{0, ds_text(ds, 0x9db), Ep1DmdKernel::append_font5_routine, 0x11de}}, 400);
    ticks += compare_dmd_message(kernel, data, ds_text(ds, 0x970), 0x000b, 0x0640, {}, 400);
    ticks += compare_dmd_message(kernel, data, ds_text(ds, 0x655), 8, 0x0c80, {}, 400);
    ticks += compare_dmd_message(kernel, data, ds_text(ds, 0x648), 0x0109, 0x0f00,
                                 {{0, epic::test::dmd_text("        888"), Ep1DmdKernel::append_font8_routine,
                                   0x2310}}, 400);
    ticks += compare_dmd_message(kernel, data, ds_text(ds, 0x7fb), 1, 0x0f38,
                                 {{0, epic::test::dmd_text("        888"), Ep1DmdKernel::append_font8_routine,
                                   0x1e3c}}, 400);
    for (std::size_t row = 0; row < 7; ++row) {
        const std::size_t pointer = static_cast<std::size_t>(ds[0x752 + row * 2] | (ds[0x753 + row * 2] << 8));
        for (char digit = '1'; digit <= '5'; ++digit) {
            auto text = ds_text(ds, pointer);
            text.at(6) = static_cast<std::uint8_t>(digit);
            ticks += compare_dmd_message(
                kernel, data, text, 1, 0x0f00,
                {{0, epic::test::dmd_text("   25000000"), Ep1DmdKernel::append_font8_routine, 0x1e28}}, 400);
        }
    }
    // Ball cycle: start, launch, tilt, replay, no bonus and the longest bonus screen.
    ticks += compare_dmd_message(kernel, data, ds_text(ds, 0x571), 6, 0xc800, {}, 400);
    ticks += compare_dmd_message(kernel, data, ds_text(ds, 0x323), 1, 0x12c0, {}, 400);
    ticks += compare_dmd_message(kernel, data, ds_text(ds, 0xa3b), 0x0102, 0xc800, {}, 900);
    ticks += compare_dmd_message(kernel, data, ds_text(ds, 0x9ff), 0x0108, 0x9600, {}, 400);
    const epic::test::DmdAppend enter{2, ds_text(ds, 0x9f3), Ep1DmdKernel::append_font5_routine, 0xf564};
    ticks += compare_dmd_message(kernel, data, ds_text(ds, 0xabd), 0x0100, 0x7080, {enter}, 253);
    std::vector<epic::test::DmdAppend> lines;
    for (const auto [text, di] : {std::pair{0x3ad, 0x3e94}, {0x3c8, 0x5294}, {0x3e3, 0x6694}, {0x3fe, 0x7a94},
                                  {0x419, 0x8e94}, {0xab4, 0xaa7a}}) {
        auto bytes = ds_text(ds, static_cast<std::size_t>(text));
        if (text == 0xab4) {
            bytes.at(7) = '5';
        } else {
            bytes.at(24) = '8'; // 88 has more dots than 99.
            bytes.push_back('8');
            bytes.resize(26);
            bytes.at(25) = '8';
        }
        lines.push_back({0, bytes, Ep1DmdKernel::append_font5_routine, static_cast<std::uint16_t>(di)});
    }
    lines.push_back({0, epic::test::dmd_text(" 888888888"), Ep1DmdKernel::append_font5_routine, 0xc354});
    lines.push_back(enter);
    ticks += compare_dmd_message(kernel, data, ds_text(ds, 0x31d), 0x0064, 0x2584, lines, 253);
    std::cout << "largest bonus screen: " << kernel.raw_words().size() << " of "
              << Ep1DmdKernel::max_storage_words << " words\n";
    // Several players: GAME OVER, then both score screens for four nine-digit scores,
    // with the digits that have the most dots.
    ticks += compare_dmd_message(kernel, data, ds_text(ds, 0x5a2), 0x0105, 0x7080, {}, 500);
    std::size_t largest = 0;
    for (const bool final : {false, true}) {
        lines.clear();
        for (std::size_t player = 0; player < 4; ++player) {
            const auto row = player * 0x1900U;
            const auto line = [&](std::vector<std::uint8_t> bytes, const bool font8, const std::size_t di) {
                lines.push_back({0, std::move(bytes),
                                 font8 ? Ep1DmdKernel::append_font8_routine : Ep1DmdKernel::append_font5_routine,
                                 static_cast<std::uint16_t>(di + row)});
            };
            line(ds_text(ds, 0x341 + player * 9U), false, final ? 0x8368 : 0x5de2);
            const auto score = epic::test::dmd_text(" 500000000");
            if (final) {
                line(score, false, 0x83d4);
            } else {
                line(score, player == 0, player == 0 ? 0x5ba4 : 0x5e5a);
            }
        }
        if (!final) {
            lines.push_back({0, ds_text(ds, 0x365), Ep1DmdKernel::append_font5_routine, 0xe79e});
        }
        ticks += compare_dmd_message(kernel, data, ds_text(ds, 0x33a), 0x0100, final ? 0x5780 : 0x3200, lines, 50);
        largest = std::max(largest, kernel.raw_words().size());
    }
    std::cout << "largest score screen: " << largest << " of " << Ep1DmdKernel::max_storage_words << " words\n";
    require(ticks == 410U + 2U * 50U + 261U + 260U + 800U + 180U + 2U * 253U + 260U + 2U * 350U + 2U * 180U + (35U + 3U + 4U * 29U + 12U) * 260U +
                         2U * 150U + 2U * 180U, "unexpected real-data tick count");
    std::cout << "[PASS] real EP1 DMD kernel: 37 F5, 2 armed, 120 multiball, 16 F9, 6 ball-cycle and 3 score messages, " << ticks << " ticks match the oracles\n";
}

} // namespace

int main(const int argc, char* argv[]) {
    std::filesystem::path root = EPIC_TEST_DATA_DIR;
    if (argc == 3 && std::string_view(argv[1]) == "--data") {
        root = argv[2];
    } else if (argc != 1) {
        std::cerr << "Usage: epic-dmd-kernel-real-data-tests [--data DIRECTORY]\n";
        return 64;
    }
    std::error_code error;
    if (!std::filesystem::is_regular_file(root / "EP1.EXE", error) || error) {
        std::cout << "SKIP: legal EP1.EXE is absent\n";
        return 77;
    }
    try {
        run(root);
        return 0;
    } catch (const std::exception& exception) {
        std::cerr << "Real DMD kernel test error: " << exception.what() << '\n';
        return 6;
    }
}
