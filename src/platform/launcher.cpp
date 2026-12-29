#include "platform/launcher.h"

#include "game/table_rules.h"

#include "platform/viewer.h"

#include <algorithm>
#include <cctype>
#include <ctime>
#include <stdexcept>
#include <utility>

namespace epic::platform {
namespace {

using epic::core::HighScoreBook;
using epic::core::HighScoreEntry;
using epic::core::InterpolationSetting;
using epic::core::Settings;

int wrap_index(const int value, const int count) noexcept {
    const int result = value % count;
    return result < 0 ? result + count : result;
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

ColorPalette project_palette() {
    ColorPalette palette{};
    for (std::size_t index = 0; index < 256U; ++index) {
        palette[index * 3U] = static_cast<std::uint8_t>(index);
        palette[index * 3U + 1U] = static_cast<std::uint8_t>(255U - index);
        palette[index * 3U + 2U] = static_cast<std::uint8_t>((index * 53U) & 0xffU);
    }
    return palette;
}

bool empty_palette(const ColorPalette& palette) noexcept {
    return std::all_of(palette.begin(), palette.end(), [](const std::uint8_t value) { return value == 0; });
}

IndexedFrame canvas(const ColorPalette& requested) {
    IndexedFrame frame{640, 480, std::vector<std::uint8_t>(640U * 480U),
                       empty_palette(requested) ? project_palette() : requested};
    std::fill(frame.pixels.begin(), frame.pixels.end(), nearest_color(frame.palette, 8, 12, 20));
    return frame;
}

std::uint8_t ink(const IndexedFrame& frame, const std::uint8_t red, const std::uint8_t green,
                 const std::uint8_t blue) noexcept {
    return nearest_color(frame.palette, red, green, blue);
}

// Original tiny 5x7 project font. Each row uses the low five bits, with bit
// four at the left. It is code, not a font extracted from an original EXE.
using Glyph = std::array<std::uint8_t, 7>;

Glyph glyph_for(char character) noexcept {
    if (character >= 'a' && character <= 'z') {
        character = static_cast<char>(character - 'a' + 'A');
    }
    switch (character) {
    case 'A': return {0x0e, 0x11, 0x11, 0x1f, 0x11, 0x11, 0x11};
    case 'B': return {0x1e, 0x11, 0x11, 0x1e, 0x11, 0x11, 0x1e};
    case 'C': return {0x0e, 0x11, 0x10, 0x10, 0x10, 0x11, 0x0e};
    case 'D': return {0x1e, 0x11, 0x11, 0x11, 0x11, 0x11, 0x1e};
    case 'E': return {0x1f, 0x10, 0x10, 0x1e, 0x10, 0x10, 0x1f};
    case 'F': return {0x1f, 0x10, 0x10, 0x1e, 0x10, 0x10, 0x10};
    case 'G': return {0x0e, 0x11, 0x10, 0x17, 0x11, 0x11, 0x0f};
    case 'H': return {0x11, 0x11, 0x11, 0x1f, 0x11, 0x11, 0x11};
    case 'I': return {0x0e, 0x04, 0x04, 0x04, 0x04, 0x04, 0x0e};
    case 'J': return {0x07, 0x02, 0x02, 0x02, 0x12, 0x12, 0x0c};
    case 'K': return {0x11, 0x12, 0x14, 0x18, 0x14, 0x12, 0x11};
    case 'L': return {0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x1f};
    case 'M': return {0x11, 0x1b, 0x15, 0x15, 0x11, 0x11, 0x11};
    case 'N': return {0x11, 0x19, 0x15, 0x13, 0x11, 0x11, 0x11};
    case 'O': return {0x0e, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0e};
    case 'P': return {0x1e, 0x11, 0x11, 0x1e, 0x10, 0x10, 0x10};
    case 'Q': return {0x0e, 0x11, 0x11, 0x11, 0x15, 0x12, 0x0d};
    case 'R': return {0x1e, 0x11, 0x11, 0x1e, 0x14, 0x12, 0x11};
    case 'S': return {0x0f, 0x10, 0x10, 0x0e, 0x01, 0x01, 0x1e};
    case 'T': return {0x1f, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04};
    case 'U': return {0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0e};
    case 'V': return {0x11, 0x11, 0x11, 0x11, 0x11, 0x0a, 0x04};
    case 'W': return {0x11, 0x11, 0x11, 0x15, 0x15, 0x15, 0x0a};
    case 'X': return {0x11, 0x11, 0x0a, 0x04, 0x0a, 0x11, 0x11};
    case 'Y': return {0x11, 0x11, 0x0a, 0x04, 0x04, 0x04, 0x04};
    case 'Z': return {0x1f, 0x01, 0x02, 0x04, 0x08, 0x10, 0x1f};
    case '0': return {0x0e, 0x11, 0x13, 0x15, 0x19, 0x11, 0x0e};
    case '1': return {0x04, 0x0c, 0x04, 0x04, 0x04, 0x04, 0x0e};
    case '2': return {0x0e, 0x11, 0x01, 0x02, 0x04, 0x08, 0x1f};
    case '3': return {0x1e, 0x01, 0x01, 0x0e, 0x01, 0x01, 0x1e};
    case '4': return {0x02, 0x06, 0x0a, 0x12, 0x1f, 0x02, 0x02};
    case '5': return {0x1f, 0x10, 0x10, 0x1e, 0x01, 0x01, 0x1e};
    case '6': return {0x0e, 0x10, 0x10, 0x1e, 0x11, 0x11, 0x0e};
    case '7': return {0x1f, 0x01, 0x02, 0x04, 0x08, 0x08, 0x08};
    case '8': return {0x0e, 0x11, 0x11, 0x0e, 0x11, 0x11, 0x0e};
    case '9': return {0x0e, 0x11, 0x11, 0x0f, 0x01, 0x01, 0x0e};
    case '.': return {0x00, 0x00, 0x00, 0x00, 0x00, 0x04, 0x04};
    case ',': return {0x00, 0x00, 0x00, 0x00, 0x04, 0x04, 0x08};
    case ':': return {0x00, 0x04, 0x04, 0x00, 0x04, 0x04, 0x00};
    case '-': return {0x00, 0x00, 0x00, 0x1f, 0x00, 0x00, 0x00};
    case '_': return {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x1f};
    case '/': return {0x01, 0x02, 0x02, 0x04, 0x08, 0x08, 0x10};
    case '\\': return {0x10, 0x08, 0x08, 0x04, 0x02, 0x02, 0x01};
    case '>': return {0x08, 0x04, 0x02, 0x01, 0x02, 0x04, 0x08};
    case '<': return {0x02, 0x04, 0x08, 0x10, 0x08, 0x04, 0x02};
    case '+': return {0x00, 0x04, 0x04, 0x1f, 0x04, 0x04, 0x00};
    case '=': return {0x00, 0x00, 0x1f, 0x00, 0x1f, 0x00, 0x00};
    case '!': return {0x04, 0x04, 0x04, 0x04, 0x04, 0x00, 0x04};
    case '?': return {0x0e, 0x11, 0x01, 0x02, 0x04, 0x00, 0x04};
    case '(': return {0x02, 0x04, 0x08, 0x08, 0x08, 0x04, 0x02};
    case ')': return {0x08, 0x04, 0x02, 0x02, 0x02, 0x04, 0x08};
    case '%': return {0x11, 0x01, 0x02, 0x04, 0x08, 0x10, 0x11};
    case ' ': return {0, 0, 0, 0, 0, 0, 0};
    default: return {0x0e, 0x11, 0x01, 0x02, 0x04, 0x00, 0x04};
    }
}

std::string shortened(std::string value, const std::size_t maximum) {
    if (value.size() > maximum) {
        value.resize(maximum);
    }
    return value;
}

void header(IndexedFrame& frame, const std::string_view title, const std::string_view subtitle) {
    fill_rect(frame, 0, 0, 640, 54, ink(frame, 24, 32, 48));
    draw_launcher_text(frame, 16, 10, title, ink(frame, 255, 210, 80), 2);
    draw_launcher_text(frame, 16, 36, subtitle, ink(frame, 180, 190, 205));
}

void footer(IndexedFrame& frame, const std::string_view text) {
    fill_rect(frame, 0, 448, 640, 32, ink(frame, 24, 32, 48));
    draw_launcher_text(frame, 12, 458, shortened(std::string(text), 100), ink(frame, 220, 220, 220));
}

void blit_preview_fit(IndexedFrame& destination, const IndexedFrame& source, const int x, const int y,
                      const int width, const int height) {
    validate_indexed_frame(destination);
    validate_indexed_frame(source);
    if (width <= 0 || height <= 0) {
        return;
    }
    for (int row = 0; row < height; ++row) {
        const auto source_y = static_cast<std::uint32_t>(static_cast<std::uint64_t>(row) * source.height /
                                                         static_cast<unsigned>(height));
        for (int column = 0; column < width; ++column) {
            const auto source_x = static_cast<std::uint32_t>(static_cast<std::uint64_t>(column) * source.width /
                                                             static_cast<unsigned>(width));
            put_pixel(destination, x + column, y + row,
                      source.pixels[static_cast<std::size_t>(source_y) * source.width + source_x]);
        }
    }
}

std::string bool_text(const bool value) {
    return value ? "ON" : "OFF";
}

std::string mode_description(const LauncherMode mode, const int table) {
    switch (mode) {
    case LauncherMode::viewer: return "STATIC VIEWER - ALL 13 TABLES";
    case LauncherMode::play:
        return table == 1 || table == 2 || table == 13
                   ? "PHYSICS SANDBOX - NO TABLE RULES"
                   : "UNAVAILABLE - EP1/EP2/EP13 ONLY";
    case LauncherMode::game:
        return game::game_rules_available(table) ? "ORIGINAL RULES - WORK IN PROGRESS"
                                                 : "UNAVAILABLE - RULES NOT WRITTEN YET";
    }
    return "UNKNOWN MODE";
}

std::string game_tables_text() {
    std::string text = "GAME:";
    bool all = true;
    for (int table = 1; table <= 13; ++table) {
        if (game::game_rules_available(table)) {
            text += ' ' + std::to_string(table);
        } else {
            all = false;
        }
    }
    return all ? "GAME: ALL TABLES" : text;
}

} // namespace

const char* launcher_mode_name(const LauncherMode mode) noexcept {
    switch (mode) {
    case LauncherMode::viewer: return "viewer";
    case LauncherMode::play: return "play";
    case LauncherMode::game: return "game";
    }
    return "viewer";
}

std::vector<LauncherMode> available_launcher_modes(const int table) {
    if (table < 1 || table > core::persistence_table_count) {
        throw std::invalid_argument("Launcher table must be in 1..13");
    }
    std::vector<LauncherMode> result{LauncherMode::viewer};
    if (table == 1 || table == 2 || table == 13) {
        result.push_back(LauncherMode::play);
    }
    if (game::game_rules_available(table)) {
        result.push_back(LauncherMode::game);
    }
    return result;
}

bool launcher_mode_available(const LauncherMode mode, const int table) noexcept {
    if (table < 1 || table > core::persistence_table_count) {
        return false;
    }
    switch (mode) {
    case LauncherMode::viewer: return true;
    case LauncherMode::play: return table == 1 || table == 2 || table == 13;
    case LauncherMode::game: return game::game_rules_available(table);
    }
    return false;
}

LauncherModel::LauncherModel(Settings settings) : settings_(std::move(settings)) {
    core::validate_settings(settings_);
    selected_table_ = settings_.last_table;
    score_table_ = selected_table_;
    selected_index_ = static_cast<std::size_t>(selected_table_ - 1);
}

std::optional<LauncherMode> LauncherModel::selected_mode() const noexcept {
    if (screen_ != LauncherScreen::modes || selected_index_ >= 3U) {
        return std::nullopt;
    }
    return static_cast<LauncherMode>(selected_index_);
}

void LauncherModel::select_table(const int table) {
    if (table < 1 || table > core::persistence_table_count) {
        throw std::invalid_argument("Launcher table must be in 1..13");
    }
    pending_launch_.reset();
    selected_table_ = table;
    score_table_ = table;
    if (screen_ == LauncherScreen::tables) {
        selected_index_ = static_cast<std::size_t>(table - 1);
    }
}

void LauncherModel::set_status(std::string status) {
    if (status.size() > 160U) {
        status.resize(160U);
    }
    status_ = std::move(status);
}

std::optional<LaunchRequest> LauncherModel::take_launch_request() noexcept {
    auto result = pending_launch_;
    pending_launch_.reset();
    return result;
}

void LauncherModel::handle(const LauncherAction action) {
    if (quit_requested_) {
        return;
    }
    if (action == LauncherAction::back) {
        pending_launch_.reset();
    }
    status_.clear();
    const auto normalized = action == LauncherAction::start ? LauncherAction::accept : action;
    switch (screen_) {
    case LauncherScreen::tables: handle_tables(normalized); break;
    case LauncherScreen::modes: handle_modes(normalized); break;
    case LauncherScreen::options: handle_options(normalized); break;
    case LauncherScreen::scores: handle_scores(normalized); break;
    }
}

void LauncherModel::handle_tables(const LauncherAction action) {
    const auto move = [this](const int delta) {
        selected_index_ = static_cast<std::size_t>(wrap_index(static_cast<int>(selected_index_) + delta,
                                                              static_cast<int>(root_item_count)));
        if (selected_index_ < 13U) {
            selected_table_ = static_cast<int>(selected_index_ + 1U);
            score_table_ = selected_table_;
        }
    };
    switch (action) {
    case LauncherAction::up:
    case LauncherAction::left: move(-1); break;
    case LauncherAction::down:
    case LauncherAction::right: move(1); break;
    case LauncherAction::accept:
        if (selected_index_ < 13U) {
            screen_ = LauncherScreen::modes;
            selected_index_ = 0;
            const auto& name = settings_.last_mode;
            for (std::size_t index = 0; index < 3U; ++index) {
                const auto mode = static_cast<LauncherMode>(index);
                if (name == launcher_mode_name(mode) && launcher_mode_available(mode, selected_table_)) {
                    selected_index_ = index;
                }
            }
        } else if (selected_index_ == 13U) {
            screen_ = LauncherScreen::options;
            selected_index_ = 0;
        } else if (selected_index_ == 14U) {
            score_table_ = selected_table_;
            screen_ = LauncherScreen::scores;
            selected_index_ = 0;
        } else {
            quit_requested_ = true;
        }
        break;
    case LauncherAction::back: quit_requested_ = true; break;
    default: break;
    }
}

void LauncherModel::handle_modes(const LauncherAction action) {
    const auto move = [this](const int delta) {
        selected_index_ = static_cast<std::size_t>(wrap_index(static_cast<int>(selected_index_) + delta, 4));
    };
    const auto back = [this]() {
        screen_ = LauncherScreen::tables;
        selected_index_ = static_cast<std::size_t>(selected_table_ - 1);
    };
    if ((action == LauncherAction::left || action == LauncherAction::right) &&
        selected_mode() == LauncherMode::game && launcher_mode_available(LauncherMode::game, selected_table_)) {
        if (!settings_.presentation_enabled) {
            set_status("SEVERAL PLAYERS NEED THE PRESENTATION OPTION");
            return;
        }
        players_ = static_cast<unsigned>(
            wrap_index(static_cast<int>(players_) - 1 + (action == LauncherAction::left ? -1 : 1), 4) + 1);
        return;
    }
    switch (action) {
    case LauncherAction::up:
    case LauncherAction::left: move(-1); break;
    case LauncherAction::down:
    case LauncherAction::right: move(1); break;
    case LauncherAction::back: back(); break;
    case LauncherAction::accept:
        if (selected_index_ == 3U) {
            back();
            return;
        }
        {
            const auto mode = static_cast<LauncherMode>(selected_index_);
            if (!launcher_mode_available(mode, selected_table_)) {
                set_status(mode_description(mode, selected_table_));
                return;
            }
            pending_launch_ = LaunchRequest{mode, selected_table_, mode == LauncherMode::game ? players() : 1U};
            settings_.last_table = selected_table_;
            settings_.last_mode = launcher_mode_name(mode);
            change_revision();
        }
        break;
    default: break;
    }
}

void LauncherModel::handle_options(const LauncherAction action) {
    const auto back = [this]() {
        screen_ = LauncherScreen::tables;
        selected_index_ = 13U;
    };
    switch (action) {
    case LauncherAction::up:
        selected_index_ = static_cast<std::size_t>(wrap_index(static_cast<int>(selected_index_) - 1,
                                                              static_cast<int>(option_count)));
        break;
    case LauncherAction::down:
        selected_index_ = static_cast<std::size_t>(wrap_index(static_cast<int>(selected_index_) + 1,
                                                              static_cast<int>(option_count)));
        break;
    case LauncherAction::left: adjust_option(-1); break;
    case LauncherAction::right: adjust_option(1); break;
    case LauncherAction::accept: activate_option(); break;
    case LauncherAction::back: back(); break;
    default: break;
    }
}

void LauncherModel::adjust_option(const int direction) {
    if (selected_index_ >= option_count - 1U || direction == 0) {
        return;
    }
    const auto before = settings_;
    const int delta = direction < 0 ? -1 : 1;
    switch (selected_index_) {
    case 0: settings_.fullscreen = direction > 0; break;
    case 1: settings_.scale = static_cast<unsigned>(std::clamp(static_cast<int>(settings_.scale) + delta, 1, 4)); break;
    case 2: settings_.music_enabled = direction > 0; break;
    case 3: settings_.sfx_enabled = direction > 0; break;
    case 4:
        settings_.master_volume = static_cast<unsigned>(std::clamp(static_cast<int>(settings_.master_volume) + delta * 5,
                                                                   0, 100));
        break;
    case 5:
        settings_.music_volume = static_cast<unsigned>(std::clamp(static_cast<int>(settings_.music_volume) + delta * 5,
                                                                  0, 100));
        break;
    case 6:
        settings_.sfx_volume = static_cast<unsigned>(std::clamp(static_cast<int>(settings_.sfx_volume) + delta * 5,
                                                                0, 100));
        break;
    case 7:
        settings_.interpolation = direction > 0 ? InterpolationSetting::linear : InterpolationSetting::nearest;
        break;
    case 8: settings_.presentation_enabled = direction > 0; break;
    default: break;
    }
    if (!(before == settings_)) {
        change_revision();
    }
}

void LauncherModel::activate_option() {
    if (selected_index_ == option_count - 1U) {
        screen_ = LauncherScreen::tables;
        selected_index_ = 13U;
        return;
    }
    const auto before = settings_;
    switch (selected_index_) {
    case 0: settings_.fullscreen = !settings_.fullscreen; break;
    case 1: settings_.scale = settings_.scale >= 4U ? 1U : settings_.scale + 1U; break;
    case 2: settings_.music_enabled = !settings_.music_enabled; break;
    case 3: settings_.sfx_enabled = !settings_.sfx_enabled; break;
    case 4: settings_.master_volume = std::min(100U, settings_.master_volume + 5U); break;
    case 5: settings_.music_volume = std::min(100U, settings_.music_volume + 5U); break;
    case 6: settings_.sfx_volume = std::min(100U, settings_.sfx_volume + 5U); break;
    case 7:
        settings_.interpolation = settings_.interpolation == InterpolationSetting::nearest
                                      ? InterpolationSetting::linear
                                      : InterpolationSetting::nearest;
        break;
    case 8: settings_.presentation_enabled = !settings_.presentation_enabled; break;
    default: break;
    }
    if (!(before == settings_)) {
        change_revision();
    }
}

void LauncherModel::handle_scores(const LauncherAction action) {
    const auto back = [this]() {
        screen_ = LauncherScreen::tables;
        selected_index_ = 14U;
    };
    switch (action) {
    case LauncherAction::left:
    case LauncherAction::up:
        score_table_ = score_table_ <= 1 ? core::persistence_table_count : score_table_ - 1;
        break;
    case LauncherAction::right:
    case LauncherAction::down:
        score_table_ = score_table_ >= core::persistence_table_count ? 1 : score_table_ + 1;
        break;
    case LauncherAction::accept:
    case LauncherAction::back: back(); break;
    default: break;
    }
}

void InitialsEntry::step(const int direction) noexcept {
    if (done() || cancelled_) {
        return;
    }
    const auto current = std::find(alphabet.begin(), alphabet.end(), letters_[position_]);
    const int index = current == alphabet.end() ? 0 : static_cast<int>(current - alphabet.begin());
    letters_[position_] = alphabet[static_cast<std::size_t>(wrap_index(index + direction,
                                                                       static_cast<int>(alphabet.size())))];
}

void InitialsEntry::accept() noexcept {
    if (!done() && !cancelled_) {
        ++position_;
    }
}

void InitialsEntry::backspace() noexcept {
    if (cancelled_) {
        return;
    }
    if (position_ == 0U) {
        cancelled_ = true;
    } else {
        --position_;
    }
}

void InitialsEntry::type(const char character) {
    if (done() || cancelled_) {
        return;
    }
    char upper = character;
    if (upper >= 'a' && upper <= 'z') {
        upper = static_cast<char>(upper - 'a' + 'A');
    }
    if (upper < 'A' || upper > 'Z') {
        return;
    }
    letters_[position_] = upper;
    ++position_;
}

void InitialsEntry::handle(const LauncherAction action) {
    switch (action) {
    case LauncherAction::up: step(1); break;
    case LauncherAction::down: step(-1); break;
    case LauncherAction::left: backspace(); break;
    case LauncherAction::right:
    case LauncherAction::accept:
    case LauncherAction::start: accept(); break;
    case LauncherAction::back: backspace(); break;
    }
}

std::string InitialsEntry::text() const {
    return std::string(letters_.begin(), letters_.end());
}

bool high_score_entry_enabled(const ViewerOptions& options) noexcept {
    return options.game && !options.play && !options.viewer && !options.launcher &&
           !options.demo && !options.headless && !options.smoke_test && !options.game_scripted();
}

void HighScoreController::reset_game() {
    score_ = 0;
    final_scores_ = {};
    final_players_ = 0;
    next_player_ = 0;
    player_ = 0;
    initials_ = InitialsEntry{};
    entering_ = false;
    result_ = false;
    acknowledged_ = false;
    handled_ = false;
    previous_game_over_ = false;
    saved_.reset();
    rank_ = 0;
    error_.clear();
}

void HighScoreController::reset() {
    reset_game();
    persistence_ = nullptr;
    table_ = 1;
}

void HighScoreController::update(const ViewerOptions& options, const game::RulesRuntime* rules,
                                 const int table, core::Persistence* persistence) {
    if (!high_score_entry_enabled(options) || rules == nullptr || persistence == nullptr) {
        reset();
        return;
    }
    if (entering_ || result_) {
        return; // Simulation is paused while the custom prompt is visible.
    }
    persistence_ = persistence;
    table_ = table;
    const bool over = rules->game_over();
    if (over && !previous_game_over_ && !handled_) {
        handled_ = true;
        final_players_ = std::min(rules->player_count(), final_scores_.size());
        for (std::size_t player = 0; player < final_players_; ++player) {
            final_scores_[player] = rules->score(player);
        }
        next_player_ = 0;
        error_.clear();
        static_cast<void>(next_player());
    }
    previous_game_over_ = over;
    if (!over) {
        handled_ = false;
        result_ = false;
        acknowledged_ = false;
        saved_.reset();
    }
}

bool HighScoreController::next_player() {
    while (persistence_ != nullptr && next_player_ < final_players_) {
        player_ = next_player_++;
        score_ = final_scores_[player_];
        if (persistence_->highscores().qualifies(table_, score_)) {
            initials_ = InitialsEntry{};
            entering_ = true;
            result_ = false;
            acknowledged_ = false;
            saved_.reset();
            return true;
        }
    }
    return false;
}

void HighScoreController::finish() {
    if (!entering_ || !initials_.done() || initials_.cancelled() || persistence_ == nullptr) {
        return;
    }
    try {
        const std::time_t now = std::time(nullptr);
        if (now < 0) {
            throw std::runtime_error("Cannot obtain a Unix timestamp for the high score");
        }
        core::HighScoreEntry entry{core::normalize_initials(initials_.text()), score_,
                                   static_cast<std::uint64_t>(now)};
        const auto position = persistence_->add_high_score(table_, entry);
        if (!position) {
            entering_ = false;
            error_ = "The score no longer qualifies for the top 10";
            static_cast<void>(next_player());
            return;
        }
        saved_ = entry;
        rank_ = *position;
        entering_ = false;
        result_ = true;
        acknowledged_ = false;
        error_.clear();
    } catch (const std::exception& error) {
        // Persistence writes a copy and renames it only on success, so the last
        // known good file and in-memory book survive this failure path.
        entering_ = false;
        result_ = false;
        saved_.reset();
        error_ = error.what();
        static_cast<void>(next_player());
    }
}

void HighScoreController::handle(const LauncherAction action) {
    if (result_) {
        if (action == LauncherAction::accept || action == LauncherAction::back ||
            action == LauncherAction::start) {
            acknowledged_ = !next_player();
        }
        return;
    }
    if (!entering_) {
        return;
    }
    initials_.handle(action);
    if (initials_.cancelled()) {
        cancel();
    } else if (initials_.done()) {
        finish();
    }
}

void HighScoreController::type(const char character) {
    if (!entering_ || result_) {
        return;
    }
    initials_.type(character);
    if (initials_.done()) {
        finish();
    }
}

void HighScoreController::cancel() {
    initials_.cancel();
    entering_ = false;
    result_ = false;
    acknowledged_ = false;
    saved_.reset();
    static_cast<void>(next_player());
}

void draw_launcher_text(IndexedFrame& frame, int x, const int y, const std::string_view text,
                        const std::uint8_t color, const unsigned scale) {
    validate_indexed_frame(frame);
    if (scale == 0U || scale > 4U) {
        throw std::invalid_argument("Launcher font scale must be in 1..4");
    }
    for (const unsigned char raw : text) {
        const char character = raw < 0x80U ? static_cast<char>(raw) : '?';
        const auto glyph = glyph_for(character);
        for (std::size_t row = 0; row < glyph.size(); ++row) {
            for (unsigned column = 0; column < 5U; ++column) {
                if ((glyph[row] & (0x10U >> column)) == 0U) {
                    continue;
                }
                for (unsigned sy = 0; sy < scale; ++sy) {
                    for (unsigned sx = 0; sx < scale; ++sx) {
                        put_pixel(frame, x + static_cast<int>(column * scale + sx),
                                  y + static_cast<int>(row * scale + sy), color);
                    }
                }
            }
        }
        x += static_cast<int>(6U * scale);
    }
}

LauncherRenderer::LauncherRenderer(const std::filesystem::path& data_directory) : data_(data_directory) {
    for (int table = 1; table <= core::persistence_table_count; ++table) {
        assets_[static_cast<std::size_t>(table)].emplace(engine::load_table_assets(data_, table));
    }
}

const engine::TableAssets& LauncherRenderer::table_assets(const int table) const {
    if (table < 1 || table > core::persistence_table_count) {
        throw std::invalid_argument("Launcher renderer table must be in 1..13");
    }
    const auto& asset = assets_[static_cast<std::size_t>(table)];
    if (!asset) {
        throw std::logic_error("Launcher table asset was not loaded");
    }
    return *asset;
}

IndexedFrame LauncherRenderer::render(const LauncherModel& model, const HighScoreBook& scores) const {
    const auto& selected = table_assets(model.selected_table());
    auto frame = canvas(selected.preview.palette);
    const auto text = ink(frame, 235, 235, 235);
    const auto muted = ink(frame, 155, 165, 180);
    const auto accent = ink(frame, 255, 210, 80);
    const auto highlight = ink(frame, 35, 70, 115);
    header(frame, "EPIC PINBALL PORT LAUNCHER / M5A",
           "CUSTOM PORT MENU - NOT THE ORIGINAL PINBALL.EXE MENU");

    if (model.screen() == LauncherScreen::tables) {
        for (int table = 1; table <= core::persistence_table_count; ++table) {
            const int y = 66 + (table - 1) * 22;
            if (model.selected_index() == static_cast<std::size_t>(table - 1U)) {
                fill_rect(frame, 8, y - 3, 330, 20, highlight);
            }
            const std::string label = "EP" + std::to_string(table) + " " + table_assets(table).name;
            draw_launcher_text(frame, 16, y, shortened(label, 51),
                               model.selected_index() == static_cast<std::size_t>(table - 1U) ? accent : text);
        }
        const std::array<std::string_view, 3> items{"OPTIONS", "HIGH SCORES", "QUIT"};
        for (std::size_t index = 0; index < items.size(); ++index) {
            const std::size_t root_index = 13U + index;
            const int y = 366 + static_cast<int>(index) * 24;
            if (model.selected_index() == root_index) {
                fill_rect(frame, 8, y - 3, 330, 21, highlight);
            }
            draw_launcher_text(frame, 16, y, items[index], model.selected_index() == root_index ? accent : text);
        }
        const auto preview = make_preview_frame(selected);
        fill_rect(frame, 352, 70, 276, 190, accent);
        fill_rect(frame, 354, 72, 272, 186, ink(frame, 8, 12, 20));
        blit_preview_fit(frame, preview, 356, 74, 268, 182);
        draw_launcher_text(frame, 352, 274, shortened("EP" + std::to_string(model.selected_table()) + " " +
                                                         selected.name, 43), accent);
        draw_launcher_text(frame, 352, 300, "NATIVE NAME + PREVIEW", muted);
        draw_launcher_text(frame, 352, 326, "VIEWER: ALL TABLES", text);
        draw_launcher_text(frame, 352, 346, "PLAY: EP1/EP2/EP13", text);
        draw_launcher_text(frame, 352, 366, game_tables_text(), text);
        footer(frame, "ARROWS/DPAD SELECT  ENTER/A OPEN  ESC/B QUIT  START/A ACCEPT");
        return frame;
    }

    if (model.screen() == LauncherScreen::modes) {
        const auto preview = make_preview_frame(selected);
        blit_preview_fit(frame, preview, 16, 82, 300, 188);
        draw_launcher_text(frame, 16, 282, shortened("EP" + std::to_string(model.selected_table()) + " " +
                                                        selected.name, 48), accent);
        const std::array<LauncherMode, 3> modes{LauncherMode::viewer, LauncherMode::play, LauncherMode::game};
        for (std::size_t index = 0; index < modes.size(); ++index) {
            const int y = 88 + static_cast<int>(index) * 74;
            if (model.selected_index() == index) {
                fill_rect(frame, 336, y - 8, 292, 62, highlight);
            }
            const bool available = launcher_mode_available(modes[index], model.selected_table());
            std::string label = std::string(launcher_mode_name(modes[index])) + " - " +
                                (available ? "AVAILABLE" : "UNAVAILABLE");
            draw_launcher_text(frame, 344, y, shortened(label, 43), available ? accent : muted);
            draw_launcher_text(frame, 344, y + 22, shortened(mode_description(modes[index], model.selected_table()), 45),
                               available ? text : muted);
            if (available && modes[index] == LauncherMode::game) {
                draw_launcher_text(frame, 344, y + 38, "< PLAYERS: " + std::to_string(model.players()) + " >",
                                   accent);
            }
        }
        if (model.selected_index() == 3U) {
            fill_rect(frame, 336, 310, 292, 30, highlight);
        }
        draw_launcher_text(frame, 344, 318, "BACK", model.selected_index() == 3U ? accent : text);
        draw_launcher_text(frame, 16, 352, shortened(model.status(), 100), accent);
        draw_launcher_text(frame, 16, 382, "ONLY THE LISTED PORT MODES ARE LAUNCHED", muted);
        footer(frame, "UP/DOWN SELECT  LEFT/RIGHT PLAYERS  ENTER/A/START LAUNCH  ESC/B BACK");
        return frame;
    }

    if (model.screen() == LauncherScreen::options) {
        const auto& settings = model.settings();
        const std::array<std::string, 9> labels{
            "FULLSCREEN", "SCALE", "MUSIC", "SFX", "MASTER VOLUME", "MUSIC VOLUME", "SFX VOLUME",
            "INTERPOLATION", "PRESENTATION"};
        const std::array<std::string, 9> values{
            bool_text(settings.fullscreen), std::to_string(settings.scale), bool_text(settings.music_enabled),
            bool_text(settings.sfx_enabled), std::to_string(settings.master_volume) + "%",
            std::to_string(settings.music_volume) + "%", std::to_string(settings.sfx_volume) + "%",
            settings.interpolation == InterpolationSetting::linear ? "LINEAR" : "NEAREST",
            bool_text(settings.presentation_enabled)};
        for (std::size_t index = 0; index < labels.size(); ++index) {
            const int y = 76 + static_cast<int>(index) * 36;
            if (model.selected_index() == index) {
                fill_rect(frame, 12, y - 5, 616, 29, highlight);
            }
            draw_launcher_text(frame, 24, y, labels[index], model.selected_index() == index ? accent : text);
            draw_launcher_text(frame, 420, y, values[index], model.selected_index() == index ? accent : text);
        }
        if (model.selected_index() == 9U) {
            fill_rect(frame, 12, 400, 616, 29, highlight);
        }
        draw_launcher_text(frame, 24, 406, "BACK", model.selected_index() == 9U ? accent : text);
        footer(frame, "LEFT/RIGHT ADJUST  ENTER/A TOGGLE  ESC/B SAVE + BACK");
        return frame;
    }

    const int table = model.score_table();
    draw_launcher_text(frame, 16, 70, "HIGH SCORES - EP" + std::to_string(table), accent, 2);
    draw_launcher_text(frame, 16, 100, "PORT highscores.json ONLY - HISCORE.PIN IMPORT NOT DONE", muted);
    const auto& list = scores.entries(table);
    if (list.empty()) {
        draw_launcher_text(frame, 24, 150, "NO SCORES RECORDED FOR THIS TABLE", text);
    }
    for (std::size_t index = 0; index < list.size(); ++index) {
        const int y = 138 + static_cast<int>(index) * 28;
        const auto& entry = list[index];
        const std::string row = std::to_string(index + 1U) + "  " + entry.initials + "  " +
                                std::to_string(entry.score) + "  " + std::to_string(entry.timestamp);
        draw_launcher_text(frame, 24, y, row, index == 0U ? accent : text);
    }
    footer(frame, "LEFT/RIGHT TABLE  ENTER/A/ESC/B BACK  TOP 10 PER TABLE");
    return frame;
}

IndexedFrame make_launcher_initials_frame(const InitialsEntry& entry, const int table,
                                          const std::uint32_t score, const ColorPalette& palette,
                                          const std::size_t player) {
    if (table < 1 || table > core::persistence_table_count) {
        throw std::invalid_argument("High-score table must be in 1..13");
    }
    auto frame = canvas(palette);
    header(frame, "NEW HIGH SCORE - PORT LAUNCHER",
           "EP" + std::to_string(table) + " PARTIAL GAME - CUSTOM M5A ENTRY");
    draw_launcher_text(frame, 24, 92, "SCORE " + std::to_string(score), ink(frame, 255, 210, 80), 2);
    if (player != 0) {
        draw_launcher_text(frame, 400, 92, "PLAYER " + std::to_string(player), ink(frame, 255, 210, 80), 2);
    }
    draw_launcher_text(frame, 24, 142, "ENTER THREE LETTERS", ink(frame, 235, 235, 235), 2);
    for (std::size_t index = 0; index < InitialsEntry::length; ++index) {
        const int x = 220 + static_cast<int>(index) * 72;
        if (!entry.done() && entry.position() == index) {
            fill_rect(frame, x - 10, 194, 58, 58, ink(frame, 35, 70, 115));
        }
        draw_launcher_text(frame, x, 202, std::string(1, entry.letters()[index]), ink(frame, 255, 210, 80), 4);
    }
    draw_launcher_text(frame, 24, 292, "KEYBOARD: A-Z TYPE  ARROWS SELECT  ENTER ACCEPT", ink(frame, 220, 220, 220));
    draw_launcher_text(frame, 24, 318, "PAD: DPAD UP/DOWN LETTER  A ACCEPT  B BACK", ink(frame, 220, 220, 220));
    draw_launcher_text(frame, 24, 344, "ESC CANCELS WITHOUT SAVING", ink(frame, 255, 160, 120));
    footer(frame, "PORT highscores.json - ORIGINAL HISCORE.PIN IMPORT REMAINS TODO");
    return frame;
}

IndexedFrame make_launcher_high_score_result_frame(const int table, const HighScoreEntry& entry,
                                                   const std::size_t rank, const ColorPalette& palette) {
    if (table < 1 || table > core::persistence_table_count || rank >= core::high_score_capacity) {
        throw std::invalid_argument("Invalid high-score result");
    }
    core::validate_high_score_entry(entry);
    auto frame = canvas(palette);
    header(frame, "HIGH SCORE SAVED - PORT LAUNCHER",
           "CUSTOM PERSISTENCE - NOT THE ORIGINAL PINBALL.EXE MENU");
    draw_launcher_text(frame, 24, 100, "RANK #" + std::to_string(rank + 1U), ink(frame, 255, 210, 80), 3);
    draw_launcher_text(frame, 24, 164, "EP" + std::to_string(table) + "  " + entry.initials + "  " +
                                           std::to_string(entry.score), ink(frame, 235, 235, 235), 2);
    draw_launcher_text(frame, 24, 224, "TIMESTAMP " + std::to_string(entry.timestamp), ink(frame, 180, 190, 205));
    draw_launcher_text(frame, 24, 266, "SAVED ATOMICALLY IN highscores.json", ink(frame, 180, 190, 205));
    draw_launcher_text(frame, 24, 308, "ENTER/A/START OR ESC/B TO CONTINUE", ink(frame, 220, 220, 220));
    footer(frame, "TOP 10 PER TABLE - STABLE ORDER FOR EQUAL SCORES");
    return frame;
}

} // namespace epic::platform
