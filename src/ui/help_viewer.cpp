#include "ui/help_viewer.h"

#include "core/format_error.h"
#include "core/pcx.h"

#include <algorithm>
#include <string>
#include <utility>

namespace epic::ui {
namespace {

constexpr std::uint8_t down_key = 0x50;
constexpr std::uint8_t page_down_key = 0x51;
constexpr std::uint8_t up_key = 0x48;
constexpr std::uint8_t page_up_key = 0x49;
constexpr std::uint8_t escape = 0x1b;
constexpr std::uint8_t enter = 0x0d;

constexpr std::size_t dissolve_cells = 4000;
constexpr std::size_t cell_size = 4;
// Port choice: the original waits with empty loops, so its duration depended on the machine.
constexpr std::size_t dissolve_frames = 35;
constexpr std::size_t scroll_rows = 5; // Per frame.

enum Operation : std::uint8_t {
    image = 0x02,
    set_font = 0x03,
    text = 0x05,
    position = 0x06,
    colour = 0x07,
    previous = 0x09,
    next = 0x0a,
    menu_item = 0x0b,
    no_previous = 0x0e,
    no_next = 0x0f,
    escape_to = 0x10,
    character_gap = 0x11,
    line_gap = 0x12,
    leave = 0x13,
    picture_file = 0x15,
};

} // namespace

std::vector<std::uint16_t> read_dissolve_order(const std::span<const std::byte> order_exe) {
    constexpr std::size_t table = 0x1e47;
    core::BinaryReader reader(core::checked_subspan(order_exe, table, 2 * dissolve_cells, "ORDER.EXE table"));
    std::vector<std::uint16_t> result(dissolve_cells);
    for (auto& cell : result) {
        cell = reader.read_u16_le();
        if (cell / 80U + cell_size > screen_height) {
            throw core::FormatError("ORDER.EXE is not the known version of the original help viewer");
        }
    }
    return result;
}

HelpViewer::HelpViewer(MenuHost& host, const core::DataDirectory& data, const core::HelpFile& file,
                       std::vector<std::uint16_t> dissolve)
    : host_(host), data_(data), file_(file), dissolve_order_(std::move(dissolve)) {}

std::span<std::uint8_t> HelpViewer::view(const std::size_t row) {
    return std::span<std::uint8_t>(rows_).subspan(row * screen_width, view_rows * screen_width);
}

void HelpViewer::copy_view(const std::size_t from, const std::size_t to) {
    std::ranges::copy(view(from), view(to).begin());
}

void HelpViewer::refresh(const std::size_t first_row) {
    std::ranges::copy(view(first_row), picture_.pixels.begin());
    if (!host_.refresh(picture_)) {
        throw MenuClosed{};
    }
}

void HelpViewer::load_palette(const std::size_t first, const std::size_t end) { // cs:03A5.
    std::copy(page_palette_.begin() + static_cast<std::ptrdiff_t>(3 * first),
              page_palette_.begin() + static_cast<std::ptrdiff_t>(3 * end),
              picture_.palette.begin() + static_cast<std::ptrdiff_t>(3 * first));
}

void HelpViewer::run() {
    for (;;) {
        if (changed_) {
            render();
            show();
            changed_ = false;
            host_.clear_presses();
            if (on_page) {
                on_page(page_);
            }
            if (leave_after_page_) {
                return;
            }
        }
        refresh(shown_row_);
        if (!items_.empty()) {
            pulse();
        }
        if (const auto key = host_.next_press()) {
            bool leaves = false;
            press(*key, leaves);
            if (leaves) {
                return;
            }
        }
    }
}

// cs:0B44.
void HelpViewer::render() {
    std::ranges::fill(view(drawn_row_), std::uint8_t{0});
    text_x_ = line_x_ = 0;
    text_y_ = 0;
    previous_page_ = next_page_ = 0;
    previous_transition_ = next_transition_ = Transition::fade;
    items_.clear();
    escape_page_ = last_menu_page_;

    core::BinaryReader page(file_.page(page_));
    const auto transition = [&]() { return static_cast<Transition>(page.read_u8()); };
    while (!page.empty()) {
        const auto operation = page.read_u8();
        switch (operation) {
        case image: {
            const auto source = file_.image(page.read_u8());
            const std::size_t x = page.read_u16_le();
            draw_image(source, x, page.read_u8());
            break;
        }
        case picture_file: draw_picture_file(page.read_u8()); break;
        case set_font: font_ = page.read_u8(); break;
        case colour: text_colour_ = page.read_u8(); break;
        case position:
            text_x_ = line_x_ = page.read_u16_le();
            text_y_ = page.read_u8();
            break;
        case text: {
            // The number of the page (\p) or of pages (\n) takes the next character with it.
            for (unsigned left = page.read_u8(); left != 0; --left) {
                auto character = page.read_u8();
                while (character == '\\') {
                    character = page.read_u8();
                    if (character != 'p' && character != 'n') {
                        draw_character('\\');
                        --left;
                        break;
                    }
                    draw_number(character == 'p' ? page_ : file_.page_count() - 1);
                    --left;
                    character = page.read_u8();
                }
                draw_character(character);
                if (left == 0) {
                    break;
                }
            }
            text_x_ = line_x_;
            text_y_ = static_cast<std::uint8_t>(text_y_ + file_.font_height(font_) + line_gap_);
            break;
        }
        case previous:
            previous_page_ = page.read_u8();
            previous_transition_ = transition();
            break;
        case next:
            next_page_ = page.read_u8();
            next_transition_ = transition();
            break;
        case no_previous: previous_page_ = page_; break;
        case no_next: next_page_ = page_; break;
        case menu_item: {
            MenuItem item;
            item.key = static_cast<char>(page.read_u8());
            item.first_colour = page.read_u8();
            item.last_colour = page.read_u8();
            item.page = page.read_u8();
            items_.push_back(item);
            break;
        }
        case escape_to:
            escape_page_ = page.read_u8();
            escape_transition_ = transition();
            break;
        case character_gap: character_gap_ = page.read_u8(); break;
        case line_gap: line_gap_ = page.read_u8(); break;
        case leave: leave_after_page_ = true; break;
        case 0x04:
        case 0x08:
        case 0x0c:
        case 0x0d: throw core::FormatError("TFP operation that no file of the game uses");
        default: break; // Padding, as in the original.
        }
    }
    if (!items_.empty()) {
        select(std::min(item_, items_.size()));
    }
}

void HelpViewer::draw_image(const core::HelpImage& source, const std::size_t x, const std::size_t y) {
    auto target = view(drawn_row_);
    for (std::size_t row = 0; row < source.height && y + row < view_rows; ++row) {
        for (std::size_t column = 0; column < source.width && x + column < screen_width; ++column) {
            if (const auto pixel = source.pixels[row * source.width + column]; pixel != 0) {
                target[(y + row) * screen_width + x + column] = pixel;
            }
        }
    }
    page_palette_ = source.palette;
    if (transition_ != Transition::fade) {
        load_palette(0, 255); // Colour 255 keeps its value: the original counts one too few.
    }
}

void HelpViewer::draw_picture_file(const std::size_t number) {
    const auto source = core::decode_pcx(data_.read(file_.picture_file(number)));
    if (source.width != screen_width || source.height < view_rows || !source.has_palette) {
        throw core::FormatError("The help page's picture must have 320x200 pixels and a palette");
    }
    std::copy_n(source.pixels.begin(), view_rows * screen_width, view(drawn_row_).begin());
    std::ranges::transform(source.palette, page_palette_.begin(),
                           [](const std::uint8_t component) { return static_cast<std::uint8_t>(component >> 2U); });
    if (transition_ != Transition::fade) {
        load_palette(0, 255);
    }
}

void HelpViewer::draw_character(const std::uint8_t character) { // cs:05C2.
    const auto glyph = file_.glyph(font_, character);
    if (glyph.width != 0) {
        const std::size_t origin = (drawn_row_ + text_y_) * screen_width + text_x_;
        for (std::size_t index = 0; index < glyph.pixels.size(); ++index) {
            const auto pixel = std::to_integer<std::uint8_t>(glyph.pixels[index]);
            const std::size_t at = origin + index / glyph.width * screen_width + index % glyph.width;
            if (pixel != 0 && at < rows_.size()) {
                rows_[at] = pixel == 0xfe ? text_colour_ : pixel;
            }
        }
    }
    text_x_ += glyph.width + character_gap_;
}

void HelpViewer::draw_number(const std::size_t number) {
    for (const char digit : std::to_string(number)) {
        draw_character(static_cast<std::uint8_t>(digit));
    }
}

// cs:0A3D, then the two pages change places.
void HelpViewer::show() {
    switch (transition_) {
    case Transition::none: refresh(drawn_row_); break;
    case Transition::scroll: scroll(); break;
    case Transition::fade: fade(); break;
    case Transition::dissolve: dissolve(); break;
    case Transition::wipe: throw core::FormatError("TFP transition that no file of the game uses");
    }
    std::swap(drawn_row_, shown_row_);
    transition_ = Transition::fade;
}

void HelpViewer::scroll() { // cs:0736.
    constexpr std::size_t spare = 2 * view_rows;
    const std::size_t from = forward_ ? 0 : view_rows;
    const std::size_t to = view_rows - from;
    if (shown_row_ != from) {
        copy_view(drawn_row_, spare);
        copy_view(shown_row_, from);
        refresh(from);
        copy_view(spare, to);
        shown_row_ = from;
        drawn_row_ = to;
    }
    for (std::size_t row = from; row != to;) {
        row = forward_ ? row + scroll_rows : row - scroll_rows;
        refresh(row);
    }
}

void HelpViewer::fade() { // cs:094A.
    const auto scaled = [](const std::uint8_t component, const unsigned factor) {
        return static_cast<std::uint8_t>(component * factor >> 8U);
    };
    const auto before = picture_.palette;
    for (unsigned factor = 0x100; factor != 0;) {
        factor -= 8;
        refresh(shown_row_);
        std::ranges::transform(before, picture_.palette.begin(),
                               [&](const std::uint8_t component) { return scaled(component, factor); });
    }
    refresh(drawn_row_);
    for (unsigned factor = 0; factor != 0x100; factor += 8) {
        refresh(drawn_row_);
        std::ranges::transform(page_palette_, picture_.palette.begin(),
                               [&](const std::uint8_t component) { return scaled(component, factor); });
    }
    load_palette(0, 255);
}

void HelpViewer::dissolve() { // cs:09DE.
    auto target = view(shown_row_);
    const auto source = view(drawn_row_);
    for (std::size_t frame = 0; frame < dissolve_frames; ++frame) {
        const std::size_t end = dissolve_order_.size() * (frame + 1) / dissolve_frames;
        for (std::size_t cell = dissolve_order_.size() * frame / dissolve_frames; cell < end; ++cell) {
            const std::size_t origin = dissolve_order_[cell] * cell_size;
            for (std::size_t row = 0; row < cell_size; ++row) {
                const std::size_t at = origin + row * screen_width;
                std::copy_n(source.begin() + static_cast<std::ptrdiff_t>(at), cell_size,
                            target.begin() + static_cast<std::ptrdiff_t>(at));
            }
        }
        refresh(shown_row_);
    }
    refresh(drawn_row_);
}

void HelpViewer::go_to(const std::size_t page, const Transition transition) {
    if (page != page_) {
        page_ = page;
        transition_ = transition;
        changed_ = true;
    }
}

void HelpViewer::press(const KeyPress& pressed, bool& leaves) { // cs:0110.
    auto key = pressed;
    if (key.character >= 'a' && key.character <= 'z') {
        key.character = static_cast<std::uint8_t>(key.character - 0x20);
    }
    if (key.character == 'X' || (key.character == escape && page_ == 1)) {
        leaves = true;
    } else if (!items_.empty()) {
        press_in_menu(key);
    } else {
        press_in_text(key);
    }
}

void HelpViewer::press_in_menu(const KeyPress& key) { // cs:019A.
    if (key.character == escape) {
        go_to(escape_page_, Transition::fade);
        return;
    }
    last_menu_page_ = page_;
    if (key.character == 0) {
        if (key.scan_code == down_key) {
            load_palette(pulse_first_, pulse_last_ + 1U);
            select(item_ == items_.size() ? 1 : item_ + 1);
        } else if (key.scan_code == up_key) {
            load_palette(pulse_first_, pulse_last_ + 1U);
            select(item_ == 1 ? items_.size() : item_ - 1);
        }
        return;
    }
    if (key.character == enter || key.character == ' ') {
        go_to(items_[item_ - 1].page, Transition::fade);
        return;
    }
    for (const auto& item : items_) {
        if (static_cast<std::uint8_t>(item.key) == key.character) {
            go_to(item.page, Transition::fade);
            return;
        }
    }
}

void HelpViewer::press_in_text(const KeyPress& key) { // cs:0285.
    if (key.character == 0) {
        if (key.scan_code == down_key || key.scan_code == page_down_key) {
            const auto page = next_page_ != 0 ? next_page_ : page_ + 1;
            if (page <= file_.page_count()) {
                go_to(page, next_transition_);
                forward_ = true;
            }
        } else if (key.scan_code == up_key || key.scan_code == page_up_key) {
            const auto page = previous_page_ != 0 ? previous_page_ : page_ - 1;
            if (page != 0) {
                go_to(page, previous_transition_);
                forward_ = false;
            }
        }
    } else if (key.character == escape) {
        go_to(escape_page_, escape_transition_);
    } else if ((key.character == enter || key.character == ' ') && next_page_ != page_) {
        forward_ = true;
        go_to(page_ + 1, next_transition_); // Not next_page_, as in the original.
    }
}

void HelpViewer::select(const std::size_t item) {
    item_ = item;
    pulse_first_ = items_[item - 1].first_colour;
    pulse_last_ = items_[item - 1].last_colour;
    pulse_falls_ = false;
    pulse_ = 8;
}

void HelpViewer::pulse() { // cs:0891.
    pulse_ = static_cast<std::uint8_t>(pulse_falls_ ? pulse_ - 1 : pulse_ + 1);
    if (pulse_ == (pulse_falls_ ? 0 : 12)) {
        pulse_falls_ = !pulse_falls_;
    }
    for (std::size_t index = 3U * pulse_first_; index < 3U * (pulse_last_ + 1U); ++index) {
        const unsigned component = page_palette_[index];
        picture_.palette[index] = static_cast<std::uint8_t>(component + ((0x3fU - component) * pulse_ >> 4U));
    }
}

} // namespace epic::ui
