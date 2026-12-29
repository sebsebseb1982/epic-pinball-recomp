#pragma once

// Per-user state for the custom port launcher.  This is deliberately a new,
// versioned format: data/HISCORE.PIN is encoded and undocumented, is never
// read here, and importing it remains future work.
//
// Canonical settings.json (version 1): fullscreen/scale, music/sfx booleans,
// master_volume/music_volume/sfx_volume integer percentages 0..100,
// interpolation ("nearest" or "linear"), presentation, last_table 1..13 and
// last_mode ("viewer", "play" or "game"). The reader also accepts the explicit
// *_enabled aliases and a boolean interpolation for hand-written files.
//
// Canonical highscores.json:
//   {"version":1,"tables":{"1":[{"initials":"ABC","score":123,"timestamp":1700000000}]}}
// There are at most ten entries per table, sorted descending with stable ties.
// initials is exactly three uppercase ASCII A-Z letters, score is uint32 and
// timestamp is unsigned Unix seconds bounded to 9999-12-31T23:59:59Z.
#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace epic::core {

inline constexpr std::uint32_t persistence_version = 1;
inline constexpr int persistence_table_count = 13;
inline constexpr std::size_t high_score_capacity = 10;
inline constexpr std::uint64_t maximum_persistence_timestamp = 253402300799ULL; // 9999-12-31T23:59:59Z
inline constexpr std::uint64_t maximum_settings_bytes = 64U * 1024U;
inline constexpr std::uint64_t maximum_highscores_bytes = 256U * 1024U;

enum class InterpolationSetting : std::uint8_t {
    nearest,
    linear,
};

struct Settings {
    bool fullscreen = false;
    unsigned scale = 1;
    bool music_enabled = true;
    bool sfx_enabled = true;
    // Integer percentages keep the file bounded and avoid NaN/Inf/float
    // round-trip differences. Defaults match the existing mixer gains.
    unsigned master_volume = 90;
    unsigned music_volume = 35;
    unsigned sfx_volume = 50;
    InterpolationSetting interpolation = InterpolationSetting::nearest;
    bool presentation_enabled = true;
    int last_table = 1;
    std::string last_mode = "viewer"; // viewer, play or game

    bool operator==(const Settings&) const = default;
};

struct HighScoreEntry {
    std::string initials = "AAA";
    std::uint32_t score = 0;
    std::uint64_t timestamp = 0; // Unix seconds, not a parsed HISCORE.PIN value

    bool operator==(const HighScoreEntry&) const = default;
};

// Exactly three ASCII letters. Lowercase input is accepted at the input/API
// boundary and normalized to uppercase; punctuation, digits, padding and
// overlong values are rejected rather than silently changing their meaning.
std::string normalize_initials(std::string_view value);
bool valid_initials(std::string_view value) noexcept;
void validate_settings(const Settings& settings);
void validate_high_score_entry(const HighScoreEntry& entry);

class HighScoreBook {
public:
    const std::vector<HighScoreEntry>& entries(int table) const;
    std::optional<std::size_t> rank(int table, std::uint32_t score) const;
    bool qualifies(int table, std::uint32_t score) const {
        return rank(table, score).has_value();
    }

    // Higher scores first. Equal scores retain their existing order and a new
    // equal score is appended after them. A full list therefore requires a
    // strictly greater score than its last entry to qualify.
    std::optional<std::size_t> insert(int table, HighScoreEntry entry);
    // Validated replacement used by the versioned JSON reader and tests.
    void set_entries(int table, std::vector<HighScoreEntry> entries);
    void clear(int table);

    const std::array<std::vector<HighScoreEntry>, persistence_table_count + 1>& tables() const noexcept {
        return tables_;
    }

    bool operator==(const HighScoreBook&) const = default;

private:
    // Index zero is intentionally unused so table numbers can be used directly.
    std::array<std::vector<HighScoreEntry>, persistence_table_count + 1> tables_{};
};

std::string settings_to_json(const Settings& settings);
Settings settings_from_json(std::string_view json);
std::string highscores_to_json(const HighScoreBook& book);
HighScoreBook highscores_from_json(std::string_view json);

std::filesystem::path default_save_directory();
// Returns a stable normalized absolute path; later current_path changes cannot
// reinterpret an explicit relative --saves directory.
std::filesystem::path resolve_save_directory(const std::filesystem::path& explicit_directory);

// The path guard is also used for temporary and .bad files. It compares
// normalized absolute paths (with native case-insensitive comparison on
// Windows), so data/../data cannot bypass the no-writes-in-data rule.
bool persistence_path_within(const std::filesystem::path& directory,
                             const std::filesystem::path& path);
void ensure_persistence_outside_data(const std::filesystem::path& save_directory,
                                     const std::filesystem::path& data_directory);

// Same-directory exclusive temporary file (CREATE_NEW/O_EXCL, no followed
// final symlink) + atomic replacement. The caller supplies a bound; no target
// inside data_directory is ever created or replaced. Low-level callers must
// provide their own read/write/quarantine synchronization. Atomic-replacement
// primitives do not prove power-loss durability or every concurrent-reader
// behavior on Windows; those remain validation items.
void atomic_write_text(const std::filesystem::path& target, std::string_view contents,
                       std::uint64_t maximum_bytes,
                       const std::filesystem::path& data_directory = {});

class Persistence {
public:
    // data_directory is optional for isolated format users, but the launcher
    // always supplies it. Missing files mean defaults; malformed/oversized
    // files are quarantined to a non-overwriting .bad name and defaults are used.
    // I/O, permission and non-regular-file errors propagate without quarantine.
    // Persistence methods cooperate through per-file locks. The threat model is
    // accidental conflicts between cooperating port processes, not a hostile
    // local attacker replacing directory topology during a call.
    explicit Persistence(std::filesystem::path save_directory,
                         std::filesystem::path data_directory = {});

    const std::filesystem::path& directory() const noexcept { return directory_; }
    const std::filesystem::path& settings_path() const noexcept { return settings_path_; }
    const std::filesystem::path& highscores_path() const noexcept { return highscores_path_; }

    Settings& settings() noexcept { return settings_; }
    const Settings& settings() const noexcept { return settings_; }
    const HighScoreBook& highscores() const noexcept { return highscores_; }

    void save_settings();
    // Reload + insert + write runs under an interprocess .lock. The in-memory
    // book changes only after the atomic write succeeds; the returned rank is
    // the rank at insertion time and can subsequently be moved by another writer.
    std::optional<std::size_t> add_high_score(int table, HighScoreEntry entry);

    const std::vector<std::filesystem::path>& quarantined_files() const noexcept {
        return quarantined_files_;
    }

private:
    void ensure_directory() const;
    // These read/quarantine helpers require the corresponding per-file lock.
    std::optional<std::string> read_persistence_file(const std::filesystem::path& path,
                                                     std::uint64_t maximum_bytes);
    Settings read_settings();
    HighScoreBook read_highscores();
    void load_settings();
    void load_highscores();
    std::filesystem::path quarantine(const std::filesystem::path& path);

    std::filesystem::path directory_;
    std::filesystem::path data_directory_;
    std::filesystem::path settings_path_;
    std::filesystem::path highscores_path_;
    Settings settings_{};
    HighScoreBook highscores_{};
    std::vector<std::filesystem::path> quarantined_files_{};
};

} // namespace epic::core
