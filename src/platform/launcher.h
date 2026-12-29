#pragma once

// M5a custom port launcher. This is intentionally not a reconstruction of the
// original PINBALL.EXE menu or of its encoded HISCORE.PIN file.
#include "core/persistence.h"
#include "engine/table_assets.h"
#include "game/rules.h"
#include "platform/framebuffer.h"
#include "platform/viewer_options.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace epic::platform {

enum class LauncherMode : std::uint8_t { viewer, play, game };
enum class LauncherScreen : std::uint8_t { tables, modes, options, scores };
enum class LauncherAction : std::uint8_t { up, down, left, right, accept, back, start };

struct LaunchRequest {
    LauncherMode mode = LauncherMode::viewer;
    int table = 1;
    unsigned players = 1;
    bool operator==(const LaunchRequest&) const = default;
};

const char* launcher_mode_name(LauncherMode mode) noexcept;
std::vector<LauncherMode> available_launcher_modes(int table);
bool launcher_mode_available(LauncherMode mode, int table) noexcept;

class LauncherModel {
public:
    static constexpr std::size_t root_item_count = 16; // 13 tables + options + scores + quit
    static constexpr std::size_t option_count = 10;    // 9 settings + back

    explicit LauncherModel(core::Settings settings = {});

    void handle(LauncherAction action);
    void select_table(int table);

    LauncherScreen screen() const noexcept { return screen_; }
    std::size_t selected_index() const noexcept { return selected_index_; }
    int selected_table() const noexcept { return selected_table_; }
    int score_table() const noexcept { return score_table_; }
    std::optional<LauncherMode> selected_mode() const noexcept;
    // Left/right on the EP1 game line. Asked for at each start, never saved; one player
    // when presentation is off, because that path has no turns.
    unsigned players() const noexcept { return settings_.presentation_enabled ? players_ : 1U; }
    std::size_t selected_option() const noexcept { return selected_index_; }
    bool quit_requested() const noexcept { return quit_requested_; }
    const std::string& status() const noexcept { return status_; }
    void set_status(std::string status);

    core::Settings& settings() noexcept { return settings_; }
    const core::Settings& settings() const noexcept { return settings_; }
    std::uint64_t revision() const noexcept { return revision_; }

    std::optional<LaunchRequest> pending_launch() const noexcept { return pending_launch_; }
    std::optional<LaunchRequest> take_launch_request() noexcept;

private:
    void handle_tables(LauncherAction action);
    void handle_modes(LauncherAction action);
    void handle_options(LauncherAction action);
    void handle_scores(LauncherAction action);
    void adjust_option(int direction);
    void activate_option();
    void change_revision() noexcept { ++revision_; }

    core::Settings settings_{};
    LauncherScreen screen_ = LauncherScreen::tables;
    std::size_t selected_index_ = 0;
    int selected_table_ = 1;
    int score_table_ = 1;
    unsigned players_ = 1;
    bool quit_requested_ = false;
    std::optional<LaunchRequest> pending_launch_{};
    std::string status_{};
    std::uint64_t revision_ = 0;
};

// Three-letter entry shared by keyboard and controller input. Up/down cycle
// A-Z, left/backspace steps back, right/A/Enter/Start accepts a letter. Typing
// an ASCII letter sets the current cell and advances automatically.
class InitialsEntry {
public:
    static constexpr std::size_t length = 3;
    static constexpr std::string_view alphabet = "ABCDEFGHIJKLMNOPQRSTUVWXYZ";

    InitialsEntry() = default;

    void handle(LauncherAction action);
    void type(char character);
    void backspace() noexcept;
    void cancel() noexcept { cancelled_ = true; }

    bool done() const noexcept { return position_ >= length; }
    bool cancelled() const noexcept { return cancelled_; }
    std::size_t position() const noexcept { return position_; }
    const std::array<char, length>& letters() const noexcept { return letters_; }
    std::string text() const;

private:
    void step(int direction) noexcept;
    void accept() noexcept;

    std::array<char, length> letters_{'A', 'A', 'A'};
    std::size_t position_ = 0;
    bool cancelled_ = false;
};

// True only for an interactive EP1 --game. In particular, launcher children
// are eligible, while --play, viewer, smoke and every scripted/headless path
// are not. This predicate is shared by the SDL loop and tests.
bool high_score_entry_enabled(const ViewerOptions& options) noexcept;

class HighScoreController {
public:
    // Call after each simulated interactive game frame. The rules pointer is
    // observed only; no rule state or event queue is modified.
    void update(const ViewerOptions& options, const game::RulesRuntime* rules, int table,
                core::Persistence* persistence);
    void handle(LauncherAction action);
    void type(char character);
    void cancel();
    void reset();

    bool entering() const noexcept { return entering_; }
    bool result() const noexcept { return result_; }
    bool acknowledged() const noexcept { return acknowledged_; }
    std::uint32_t score() const noexcept { return score_; }
    // Zero-based owner of score(). Several players are asked one after the other.
    std::size_t player() const noexcept { return player_; }
    int table() const noexcept { return table_; }
    const InitialsEntry& initials() const noexcept { return initials_; }
    const std::optional<core::HighScoreEntry>& saved_entry() const noexcept { return saved_; }
    std::size_t rank() const noexcept { return rank_; }
    const std::string& error() const noexcept { return error_; }
    void clear_error() noexcept { error_.clear(); }

private:
    void finish();
    void reset_game();
    bool next_player(); // Opens the prompt of the next qualifying score, if any.

    core::Persistence* persistence_ = nullptr;
    int table_ = 1;
    std::uint32_t score_ = 0;
    std::array<std::uint32_t, 4> final_scores_{};
    std::size_t final_players_ = 0;
    std::size_t next_player_ = 0;
    std::size_t player_ = 0;
    InitialsEntry initials_{};
    bool entering_ = false;
    bool result_ = false;
    bool acknowledged_ = false;
    bool handled_ = false;
    bool previous_game_over_ = false;
    std::optional<core::HighScoreEntry> saved_{};
    std::size_t rank_ = 0;
    std::string error_{};
};

// Loads only the user's EPn.EXE/EPn.DAT/IDn.DAT assets through the existing
// reader. No HISCORE.PIN or other commercial resource is embedded or parsed.
class LauncherRenderer {
public:
    explicit LauncherRenderer(const std::filesystem::path& data_directory);

    IndexedFrame render(const LauncherModel& model, const core::HighScoreBook& scores) const;
    const engine::TableAssets& table_assets(int table) const;

private:
    core::DataDirectory data_;
    std::array<std::optional<engine::TableAssets>, core::persistence_table_count + 1> assets_{};
};

// Standalone frames are also used by the interactive M3a/M3b/M3c/M3d/M3e/M3f/M3h/M3i/M3j/M3k end-of-game path.
// The tiny 5x7 glyphs below are project-owned code, not extracted font data.
// player is one-based; zero names nobody.
IndexedFrame make_launcher_initials_frame(const InitialsEntry& entry, int table, std::uint32_t score,
                                          const ColorPalette& palette = {}, std::size_t player = 0);
IndexedFrame make_launcher_high_score_result_frame(int table, const core::HighScoreEntry& entry,
                                                   std::size_t rank, const ColorPalette& palette = {});
void draw_launcher_text(IndexedFrame& frame, int x, int y, std::string_view text,
                        std::uint8_t color, unsigned scale = 1);

} // namespace epic::platform
