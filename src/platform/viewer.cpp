#include "platform/viewer.h"

#include <algorithm>
#include <cctype>
#include <set>
#include <stdexcept>
#include <string_view>
#include <utility>

namespace epic::platform {
namespace {

const engine::Font* find_font8(const engine::TableAssets& assets) noexcept {
    for (const auto& font : assets.sprites.fonts) {
        if (font.kind == engine::FontKind::font8) {
            return &font;
        }
    }
    return nullptr;
}

void validate_font(const engine::Font& font) {
    const std::uint64_t expected = static_cast<std::uint64_t>(font.glyph_count) * font.width * font.height;
    if (font.width == 0 || font.height == 0 || font.glyph_count == 0 ||
        expected > maximum_frame_pixels || font.pixels.size() != static_cast<std::size_t>(expected)) {
        throw std::invalid_argument("Invalid font geometry in viewer");
    }
}

void put_pixel(IndexedFrame& frame, const int x, const int y, const std::uint8_t color) {
    if (x >= 0 && y >= 0 && static_cast<std::uint32_t>(x) < frame.width &&
        static_cast<std::uint32_t>(y) < frame.height) {
        frame.pixels[static_cast<std::size_t>(y) * frame.width + static_cast<std::size_t>(x)] = color;
    }
}

void fill_rect(IndexedFrame& frame, const int x, const int y, const int width, const int height,
               const std::uint8_t color) {
    if (width <= 0 || height <= 0) {
        return;
    }
    for (int row = 0; row < height; ++row) {
        for (int column = 0; column < width; ++column) {
            put_pixel(frame, x + column, y + row, color);
        }
    }
}

void draw_text(IndexedFrame& frame, const engine::Font* font, int x, const int y,
               std::string_view text, const std::uint8_t color, const unsigned scale = 1) {
    if (font == nullptr || scale == 0 || scale > maximum_output_scale) {
        return;
    }
    validate_font(*font);
    for (const unsigned char raw : text) {
        const unsigned char upper = static_cast<unsigned char>(std::toupper(raw));
        std::uint32_t glyph = upper;
        if (glyph < font->first_character || glyph >= font->first_character + font->glyph_count) {
            glyph = static_cast<std::uint32_t>('?');
        }
        if (glyph < font->first_character || glyph >= font->first_character + font->glyph_count) {
            glyph = font->first_character;
        }
        const std::uint32_t glyph_index = glyph - font->first_character;
        for (std::uint32_t row = 0; row < font->height; ++row) {
            for (std::uint32_t column = 0; column < font->width; ++column) {
                const std::size_t source =
                    (static_cast<std::size_t>(glyph_index) * font->height + row) * font->width + column;
                if (font->pixels[source] == 0) {
                    continue;
                }
                for (unsigned sy = 0; sy < scale; ++sy) {
                    for (unsigned sx = 0; sx < scale; ++sx) {
                        put_pixel(frame,
                                  x + static_cast<int>(column * scale + sx),
                                  y + static_cast<int>(row * scale + sy), color);
                    }
                }
            }
        }
        x += static_cast<int>(font->width * scale);
    }
}

void blit_frame(IndexedFrame& destination, const IndexedFrame& source, const int x, const int y) {
    validate_indexed_frame(destination);
    validate_indexed_frame(source);
    for (std::uint32_t row = 0; row < source.height; ++row) {
        for (std::uint32_t column = 0; column < source.width; ++column) {
            put_pixel(destination, x + static_cast<int>(column), y + static_cast<int>(row),
                      source.pixels[static_cast<std::size_t>(row) * source.width + column]);
        }
    }
}

bool ends_with(const std::string& value, const std::string_view suffix) {
    return value.size() >= suffix.size() &&
           std::string_view(value).substr(value.size() - suffix.size()) == suffix;
}

void draw_static_overlays(IndexedFrame& frame, const engine::TableAssets& assets) {
    std::fill(frame.pixels.begin(), frame.pixels.end(), nearest_color(frame.palette, 0, 0, 0));
    const auto draw_positioned = [&frame](const engine::Sprite& sprite) {
        blit_sprite(frame, sprite, sprite.x, sprite.y);
    };

    // EP8's centre records are shown as records, not as a reconstruction of
    // the robot rules. Only the explicitly named "on" set is selected.
    for (const auto& sprite : assets.sprites.sprites) {
        if (sprite.kind == engine::SpriteKind::centre && !sprite.dummy &&
            std::string_view(sprite.name).starts_with("centre_on_")) {
            draw_positioned(sprite);
        }
    }
    // Arbitrary viewer choice: every non-dummy lamp A record, at its stored position.
    for (const auto& sprite : assets.sprites.sprites) {
        if (sprite.kind == engine::SpriteKind::lamp && !sprite.dummy && ends_with(sprite.name, "_a")) {
            draw_positioned(sprite);
        }
    }
    // Arbitrary viewer choice: the first flipper frame at each distinct stored position.
    std::set<std::pair<std::uint32_t, std::uint32_t>> flipper_positions;
    for (const auto& sprite : assets.sprites.sprites) {
        if (sprite.kind == engine::SpriteKind::flipper && !sprite.dummy &&
            flipper_positions.emplace(sprite.x, sprite.y).second) {
            draw_positioned(sprite);
        }
    }
    // Ball templates have no stored position. This fixed inspector row is
    // deliberately arbitrary and is identified as such in the window title/help.
    std::size_t ball_index = 0;
    for (const auto& sprite : assets.sprites.sprites) {
        if (sprite.kind != engine::SpriteKind::ball) {
            continue;
        }
        const int x = 16 + static_cast<int>(ball_index % 6U) * 48;
        const int y = 210 + static_cast<int>(ball_index / 6U) * 32;
        blit_sprite(frame, sprite, x, y);
        ++ball_index;
    }
}

std::string shortened(std::string value, const std::size_t maximum) {
    if (value.size() > maximum) {
        value.resize(maximum);
    }
    return value;
}

} // namespace

IndexedFrame make_preview_frame(const engine::TableAssets& assets) {
    IndexedFrame result{assets.preview.width, assets.preview.height, assets.preview.pixels,
                        assets.preview.palette};
    validate_indexed_frame(result);
    return result;
}

IndexedFrame make_table_frame(const engine::TableAssets& assets, const bool full, const int camera_y,
                              const OverlayView overlay_view) {
    if (assets.playfield.pixels.size() !=
        static_cast<std::size_t>(Viewer::playfield_width) * Viewer::playfield_height) {
        throw std::invalid_argument("Table playfield is not 320x400 indexed pixels");
    }
    IndexedFrame table{Viewer::playfield_width, Viewer::playfield_height, assets.playfield.pixels,
                       assets.palette.colors};
    if (overlay_view == OverlayView::overlays_only) {
        draw_static_overlays(table, assets);
    }
    if (!full) {
        return extract_camera(table, Viewer::camera_height, camera_y);
    }
    return table;
}

Viewer::Viewer(const std::filesystem::path& data_root, const int initial_table,
               const bool start_in_table, const bool preload_all)
    : data_(data_root), selected_table_(initial_table), screen_(start_in_table
                                                                    ? ViewerScreen::table
                                                                    : ViewerScreen::selector) {
    if (initial_table < 1 || initial_table > table_count) {
        throw std::invalid_argument("Table number must be in 1..13");
    }
    ensure_table(initial_table);
    if (!start_in_table || preload_all) {
        preload_all_tables();
    }
}

void Viewer::ensure_table(const int table) {
    if (table < 1 || table > table_count) {
        throw std::invalid_argument("Table number must be in 1..13");
    }
    auto& slot = tables_[static_cast<std::size_t>(table - 1)];
    if (!slot) {
        slot.emplace(engine::load_table_assets(data_, table));
    }
}

void Viewer::preload_all_tables() {
    for (int table = 1; table <= table_count; ++table) {
        ensure_table(table);
    }
}

void Viewer::select_table(const int table) {
    ensure_table(table);
    selected_table_ = table;
}

void Viewer::select_delta(const int delta) {
    constexpr int count = table_count;
    const std::int64_t current = selected_table_ - 1;
    const std::int64_t selected = (current + delta) % count;
    select_table(static_cast<int>((selected + count) % count) + 1);
}

void Viewer::open_selected() {
    ensure_table(selected_table_);
    screen_ = ViewerScreen::table;
}

void Viewer::back_to_selector() {
    preload_all_tables();
    screen_ = ViewerScreen::selector;
}

void Viewer::move_camera(const int delta) {
    const std::int64_t moved = static_cast<std::int64_t>(camera_y_) + delta;
    camera_y_ = static_cast<int>(std::clamp<std::int64_t>(moved, 0, maximum_camera_y));
}

void Viewer::set_camera_y(const int camera_y) {
    camera_y_ = std::clamp(camera_y, 0, maximum_camera_y);
}

const engine::TableAssets& Viewer::current_assets() const {
    return table_assets(selected_table_);
}

const engine::TableAssets& Viewer::table_assets(const int table) const {
    if (table < 1 || table > table_count) {
        throw std::invalid_argument("Table number must be in 1..13");
    }
    const auto& slot = tables_[static_cast<std::size_t>(table - 1)];
    if (!slot) {
        throw std::logic_error("Requested table has not been loaded");
    }
    return *slot;
}

IndexedFrame Viewer::render() const {
    return screen_ == ViewerScreen::selector ? render_selector()
                                             : make_table_frame(current_assets(), full_, camera_y_,
                                                                overlay_view_);
}

IndexedFrame Viewer::render_selector() const {
    const auto& selected = current_assets();
    const auto preview = make_preview_frame(selected);
    IndexedFrame frame{640, 480,
                       std::vector<std::uint8_t>(static_cast<std::size_t>(640U * 480U)),
                       preview.palette};
    const auto background = nearest_color(frame.palette, 12, 16, 24);
    const auto panel = nearest_color(frame.palette, 28, 36, 52);
    const auto text = nearest_color(frame.palette, 240, 240, 240);
    const auto muted = nearest_color(frame.palette, 160, 170, 180);
    const auto accent = nearest_color(frame.palette, 255, 210, 80);
    const auto highlight = nearest_color(frame.palette, 40, 80, 140);
    std::fill(frame.pixels.begin(), frame.pixels.end(), background);
    fill_rect(frame, 0, 0, 640, 30, panel);

    const auto* font = find_font8(selected);
    draw_text(frame, font, 16, 7, "EPIC PINBALL VIEWER/WIP", accent, 2);
    draw_text(frame, font, 16, 38, "STATIC 13-TABLE SELECTOR - NO RULES / NO PHYSICS", text);

    for (int table = 1; table <= table_count; ++table) {
        const auto& assets = table_assets(table);
        const int y = 72 + (table - 1) * 27;
        if (table == selected_table_) {
            fill_rect(frame, 352, y - 4, 280, 24, highlight);
        }
        const std::string label = shortened("EP" + std::to_string(table) + " " + assets.name, 32);
        draw_text(frame, font, 356, y, table == selected_table_ ? ">" : " ", accent);
        draw_text(frame, font, 368, y, label, table == selected_table_ ? accent : text);
    }

    fill_rect(frame, 12, 88, 328, 208, accent);
    fill_rect(frame, 14, 90, 324, 204, background);
    blit_frame(frame, preview, 16, 92);
    const std::string suffix = std::to_string(selected_table_);
    draw_text(frame, font, 16, 312, shortened("ID" + suffix + ".DAT: " + selected.name, 38), accent);
    draw_text(frame, font, 16, 336, "EP" + suffix + ".DAT: PCX 320x200 / 8BPP", text);
    draw_text(frame, font, 16, 360, "NATIVE PREVIEW + ID TABLE NAME", muted);
    draw_text(frame, font, 16, 392, "ARROWS SELECT   ENTER VIEW   ESC QUIT", text);
    draw_text(frame, font, 16, 414, "GAME CONTROLLER D-PAD / A / B SUPPORTED", muted);
    draw_text(frame, font, 16, 446,
              "TABLE: UP/DOWN CAMERA  TAB/F7 FULL  O RAW/OVERLAYS  ESC SELECTOR", text);
    draw_text(frame, font, 16, 464,
              "VIEWER/WIP ONLY - ARBITRARY STATIC OVERLAYS - NO GAME STATE", accent);
    return frame;
}

std::string Viewer::window_title() const {
    if (screen_ == ViewerScreen::selector) {
        return "EPIC PINBALL VIEWER/WIP - 13 TABLE SELECTOR - NO GAME";
    }
    const auto& assets = current_assets();
    std::string title = "EPIC PINBALL VIEWER/WIP - ID" + std::to_string(selected_table_) +
                        ".DAT " + assets.name;
    title += full_ ? " - FULL 320x400" 
                   : " - CAMERA 320x240 Y=" + std::to_string(camera_y_);
    title += overlay_view_ == OverlayView::raw_playfield
                 ? " - RAW PLAYFIELD"
                 : " - OVERLAYS ONLY / LAMP-A + FIRST FLIPPERS + FIXED BALLS / NOT GAME STATE";
    return title;
}

} // namespace epic::platform
