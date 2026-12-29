#include "core/data_locator.h"
#include "core/sha256.h"
#include "platform/framebuffer.h"
#include "platform/viewer.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <iostream>
#include <set>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

void expect(const bool condition, const std::string& message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

std::string hash_pixels(const std::vector<std::uint8_t>& pixels) {
    return epic::core::sha256(std::as_bytes(std::span<const std::uint8_t>(pixels)));
}

void validate_loaded_table(epic::platform::Viewer& viewer, const int table,
                           std::set<std::string>& playfield_hashes) {
    viewer.select_table(table);
    viewer.set_full(true);
    viewer.set_camera_y(0);
    if (viewer.overlay_view() != epic::platform::OverlayView::raw_playfield) {
        viewer.toggle_overlays();
    }
    const auto& assets = viewer.current_assets();
    const std::string suffix = std::to_string(table);
    expect(assets.table == table, "EP" + suffix + " table identity mismatch");
    expect(assets.name != "Table " + suffix, "EP" + suffix + " ID name was not loaded");
    expect(assets.playfield.pixels.size() == 320U * 400U, "EP" + suffix + " playfield size mismatch");
    expect(assets.preview.width == 320 && assets.preview.height == 200,
           "EP" + suffix + " preview dimensions mismatch");
    expect(assets.preview.pixels.size() == 320U * 200U, "EP" + suffix + " preview size mismatch");
    expect(assets.preview.has_palette && assets.palette.colors.size() == 768,
           "EP" + suffix + " palette missing");

    const auto raw = viewer.render();
    expect(raw.width == 320 && raw.height == 400, "EP" + suffix + " full frame dimensions mismatch");
    expect(raw.pixels == assets.playfield.pixels, "EP" + suffix + " raw playfield was altered");
    expect(raw.palette == assets.palette.colors, "EP" + suffix + " raw palette mismatch");
    const auto raw_abgr = epic::platform::to_abgr(raw);
    expect(raw_abgr.pixels.size() == 128000, "EP" + suffix + " ABGR playfield size mismatch");
    const std::size_t first_color = static_cast<std::size_t>(raw.pixels.front()) * 3U;
    expect(raw_abgr.pixels.front() ==
               epic::platform::pack_abgr8888(raw.palette[first_color], raw.palette[first_color + 1U],
                                             raw.palette[first_color + 2U]),
           "EP" + suffix + " palette/ABGR conversion mismatch");
    playfield_hashes.insert(hash_pixels(raw.pixels));

    const auto preview = epic::platform::make_preview_frame(assets);
    expect(preview.width == 320 && preview.height == 200 && preview.pixels.size() == 64000,
           "EP" + suffix + " preview frame mismatch");
    expect(preview.palette == assets.preview.palette, "EP" + suffix + " preview palette mismatch");
    expect(epic::platform::to_abgr(preview).pixels.size() == 64000,
           "EP" + suffix + " preview ABGR conversion mismatch");

    viewer.set_full(false);
    viewer.set_camera_y(-100);
    const auto top = viewer.render();
    expect(top.width == 320 && top.height == 240, "EP" + suffix + " top camera dimensions mismatch");
    expect(std::equal(top.pixels.begin(), top.pixels.end(), raw.pixels.begin()),
           "EP" + suffix + " top camera clipping mismatch");
    viewer.set_camera_y(1000);
    expect(viewer.camera_y() == 160, "EP" + suffix + " camera upper clamp mismatch");
    const auto bottom = viewer.render();
    expect(std::equal(bottom.pixels.begin(), bottom.pixels.end(), raw.pixels.begin() + 160U * 320U),
           "EP" + suffix + " bottom camera clipping mismatch");
    viewer.set_camera_y(-1000);
    expect(viewer.camera_y() == 0, "EP" + suffix + " camera lower clamp mismatch");

    viewer.set_full(true);
    viewer.toggle_overlays();
    const auto overlays = viewer.render();
    expect(overlays.width == 320 && overlays.height == 400 && overlays.pixels.size() == 128000,
           "EP" + suffix + " overlay inspector dimensions mismatch");
    expect(epic::platform::to_abgr(overlays).pixels.size() == 128000,
           "EP" + suffix + " overlay ABGR conversion mismatch");
    if (table == 8) {
        expect(overlays.pixels != raw.pixels, "EP8 raw and separate overlay views must differ");
    }
    viewer.toggle_overlays();

    std::cout << "[PASS] EP" << suffix << " ID" << suffix << ".DAT " << assets.name
              << " playfield=320x400 preview=320x200 palette=256\n";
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
        std::cout << "SKIP: no real data directory (set EPIC_PINBALL_DATA to run viewer tests)\n";
        return 77;
    }

    std::string missing;
    try {
        const epic::core::DataDirectory data(root);
        for (int table = 1; table <= 13 && missing.empty(); ++table) {
            const std::string suffix = std::to_string(table);
            const std::array<std::string, 3> required{"EP" + suffix + ".EXE", "EP" + suffix + ".DAT",
                                                       "ID" + suffix + ".DAT"};
            for (const auto& filename : required) {
                if (data.find(filename) == nullptr) {
                    missing = filename;
                    break;
                }
            }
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

    try {
        epic::platform::Viewer viewer(root, 1, true, false);
        std::set<std::string> playfield_hashes;
        for (int table = 1; table <= 13; ++table) {
            validate_loaded_table(viewer, table, playfield_hashes);
        }
        expect(playfield_hashes.size() == 13, "The 13 real playfields are not distinct");

        viewer.back_to_selector();
        expect(viewer.screen() == epic::platform::ViewerScreen::selector, "Escape selector transition failed");
        const auto selector = viewer.render();
        expect(selector.width == 640 && selector.height == 480 && selector.pixels.size() == 640U * 480U,
               "13-table selector framebuffer dimensions mismatch");
        viewer.select_delta(1);
        expect(viewer.selected_table() == 1, "Selector forward wrap failed");
        viewer.select_delta(-1);
        expect(viewer.selected_table() == 13, "Selector backward wrap failed");
        viewer.select_table(8);
        viewer.open_selected();
        expect(viewer.screen() == epic::platform::ViewerScreen::table && viewer.selected_table() == 8,
               "Enter table transition failed");
        viewer.set_full(false);
        viewer.set_camera_y(160);
        viewer.move_camera(16);
        expect(viewer.camera_y() == 160, "Camera movement upper clamp failed");
        viewer.move_camera(-1000);
        expect(viewer.camera_y() == 0, "Camera movement lower clamp failed");
        viewer.back_to_selector();
        expect(viewer.screen() == epic::platform::ViewerScreen::selector, "Return to selector failed");
    } catch (const std::exception& exception) {
        std::cerr << "Viewer real-data validation failed: " << exception.what() << '\n';
        return 1;
    }

    std::cout << "Viewer real-data validation passed: 13 playfields, palettes, previews and navigation\n";
    return 0;
}
