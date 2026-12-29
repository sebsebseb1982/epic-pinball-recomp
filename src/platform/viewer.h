#pragma once

#include "core/data_locator.h"
#include "engine/table_assets.h"
#include "platform/framebuffer.h"

#include <array>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>

namespace epic::platform {

enum class ViewerScreen { selector, table };
enum class OverlayView { raw_playfield, overlays_only };

IndexedFrame make_preview_frame(const engine::TableAssets& assets);
IndexedFrame make_table_frame(const engine::TableAssets& assets, bool full, int camera_y,
                              OverlayView overlay_view);

class Viewer {
public:
    static constexpr int table_count = 13;
    static constexpr std::uint32_t playfield_width = 320;
    static constexpr std::uint32_t playfield_height = 400;
    static constexpr std::uint32_t camera_height = 240;
    static constexpr int maximum_camera_y = 160;

    explicit Viewer(const std::filesystem::path& data_root, int initial_table = 1,
                    bool start_in_table = false, bool preload_all = false);

    void select_table(int table);
    void select_delta(int delta);
    void open_selected();
    void back_to_selector();
    void move_camera(int delta);
    void set_camera_y(int camera_y);
    void set_full(bool full) noexcept { full_ = full; }
    void toggle_full() noexcept { full_ = !full_; }
    void toggle_overlays() noexcept {
        overlay_view_ = overlay_view_ == OverlayView::raw_playfield
                            ? OverlayView::overlays_only
                            : OverlayView::raw_playfield;
    }

    ViewerScreen screen() const noexcept { return screen_; }
    int selected_table() const noexcept { return selected_table_; }
    int camera_y() const noexcept { return camera_y_; }
    bool full() const noexcept { return full_; }
    OverlayView overlay_view() const noexcept { return overlay_view_; }
    const engine::TableAssets& current_assets() const;
    const engine::TableAssets& table_assets(int table) const;

    IndexedFrame render() const;
    std::string window_title() const;

private:
    void ensure_table(int table);
    void preload_all_tables();
    IndexedFrame render_selector() const;

    core::DataDirectory data_;
    std::array<std::optional<engine::TableAssets>, table_count> tables_;
    int selected_table_ = 1;
    int camera_y_ = 0;
    bool full_ = false;
    ViewerScreen screen_ = ViewerScreen::selector;
    OverlayView overlay_view_ = OverlayView::raw_playfield;
};

} // namespace epic::platform
