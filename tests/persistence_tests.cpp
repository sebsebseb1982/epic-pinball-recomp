#include "test_framework.h"

#include "core/persistence.h"
#include "synthetic.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cerrno>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <fstream>
#include <limits>
#include <memory>
#include <string>
#include <system_error>
#include <thread>
#include <vector>

namespace {

namespace fs = std::filesystem;
using epic::core::HighScoreBook;
using epic::core::HighScoreEntry;
using epic::core::InterpolationSetting;
using epic::core::Persistence;
using epic::core::Settings;

void write_text(const fs::path& path, const std::string& text) {
    fs::create_directories(path.parent_path());
    std::ofstream output(path, std::ios::binary | std::ios::trunc);
    output << text;
    if (!output) {
        throw std::runtime_error("Cannot write persistence test fixture");
    }
}

std::string read_text(const fs::path& path) {
    std::ifstream input(path, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>());
}

Settings custom_settings() {
    Settings settings;
    settings.fullscreen = true;
    settings.scale = 4;
    settings.music_enabled = false;
    settings.sfx_enabled = true;
    settings.master_volume = 0;
    settings.music_volume = 100;
    settings.sfx_volume = 25;
    settings.interpolation = InterpolationSetting::linear;
    settings.presentation_enabled = false;
    settings.last_table = 1;
    settings.last_mode = "game";
    return settings;
}

class CurrentPathGuard {
public:
    CurrentPathGuard() : original_(fs::current_path()) {}
    ~CurrentPathGuard() {
        std::error_code ignored;
        fs::current_path(original_, ignored);
    }

private:
    fs::path original_;
};

void create_test_symlink(const fs::path& target, const fs::path& link) {
    std::error_code error;
    fs::create_directories(link.parent_path());
    fs::create_symlink(target, link, error);
    if (error) {
#ifdef _WIN32
        constexpr int privilege_not_held = 1314; // ERROR_PRIVILEGE_NOT_HELD
        if (error.value() == privilege_not_held) {
            throw epic::test::SkipTest("symlink privilege not held: " + error.message());
        }
#else
        if (error.value() == EPERM || error.value() == EACCES) {
            throw epic::test::SkipTest("symlink creation not permitted: " + error.message());
        }
#endif
        throw std::runtime_error("symlink fixture failed: " + error.message());
    }
}

} // namespace

TEST_CASE("persistence defaults round trip and survive restart") {
    epic::test::synthetic::TempDirectory temporary;
    const auto data = temporary.path() / "data";
    const auto saves = temporary.path() / "saves";
    fs::create_directories(data);
    {
        Persistence store(saves, data);
        CHECK(store.settings() == Settings{});
        CHECK(store.highscores().entries(1).empty());
        store.settings() = custom_settings();
        store.save_settings();
        const auto rank = store.add_high_score(1, HighScoreEntry{"abc", 123456U, 1700000000U});
        CHECK(rank == 0U);
        CHECK(fs::exists(store.settings_path()));
        CHECK(fs::exists(store.highscores_path()));
    }
    {
        Persistence restarted(saves, data);
        CHECK(restarted.settings() == custom_settings());
        CHECK(restarted.highscores().entries(1).size() == 1U);
        CHECK(restarted.highscores().entries(1)[0].initials == "ABC");
        CHECK(restarted.highscores().entries(1)[0].score == 123456U);
        CHECK(restarted.highscores().entries(1)[0].timestamp == 1700000000U);
        CHECK(restarted.quarantined_files().empty());
    }
    CHECK(read_text(saves / "settings.json").find("\"version\": 1") != std::string::npos);
    CHECK(read_text(saves / "highscores.json").find("\"tables\"") != std::string::npos);
}

TEST_CASE("persistence rejects absurd values and normalizes only ASCII letters") {
    CHECK(epic::core::normalize_initials("aBc") == "ABC");
    CHECK_THROWS(epic::core::normalize_initials("AB"));
    CHECK_THROWS(epic::core::normalize_initials("A1C"));
    CHECK_THROWS(epic::core::normalize_initials("ABCD"));
    CHECK(!epic::core::valid_initials("abc"));
    CHECK(epic::core::valid_initials("ABC"));

    auto settings = custom_settings();
    settings.scale = 0;
    CHECK_THROWS(epic::core::validate_settings(settings));
    settings = custom_settings();
    settings.scale = 5;
    CHECK_THROWS(epic::core::validate_settings(settings));
    settings = custom_settings();
    settings.music_volume = 101;
    CHECK_THROWS(epic::core::validate_settings(settings));
    settings = custom_settings();
    settings.last_table = 14;
    settings.last_mode = "game";
    CHECK_THROWS(epic::core::validate_settings(settings));
    settings = custom_settings();
    settings.last_table = 3;
    settings.last_mode = "play";
    CHECK_THROWS(epic::core::validate_settings(settings));
    CHECK_THROWS(epic::core::validate_high_score_entry(HighScoreEntry{"abc", 1U, 0U}));
    CHECK_THROWS(epic::core::validate_high_score_entry(
        HighScoreEntry{"ABC", 1U, epic::core::maximum_persistence_timestamp + 1U}));

    const std::string valid = epic::core::settings_to_json(custom_settings());
    auto invalid = valid;
    const auto scale = invalid.find("\"scale\": 4");
    CHECK(scale != std::string::npos);
    invalid.replace(scale, std::string("\"scale\": 4").size(), "\"scale\": 99");
    CHECK_THROWS(epic::core::settings_from_json(invalid));
    CHECK_THROWS(epic::core::settings_from_json("{\"version\":1}"));
    auto duplicate = valid;
    duplicate.replace(scale, std::string("\"scale\": 4").size(), "\"scale\": 4, \"scale\": 4");
    CHECK_THROWS(epic::core::settings_from_json(duplicate));
    auto duplicate_alias = valid;
    const auto music = duplicate_alias.find("\"music\": false");
    CHECK(music != std::string::npos);
    duplicate_alias.replace(music, std::string("\"music\": false").size(),
                            "\"music\": false, \"music_enabled\": false");
    CHECK_THROWS(epic::core::settings_from_json(duplicate_alias));
    CHECK_THROWS(epic::core::highscores_from_json(
        "{\"version\":1,\"tables\":{\"1\":[{\"initials\":\"abc\",\"score\":1,\"timestamp\":0}]}}"));
    CHECK_THROWS(epic::core::highscores_from_json(
        "{\"version\":1,\"tables\":{\"1\":[{\"initials\":\"ABC\",\"score\":4294967296,\"timestamp\":0}]}}"));
}

TEST_CASE("persistence corruption is quarantined without overwriting bad files") {
    epic::test::synthetic::TempDirectory temporary;
    const auto data = temporary.path() / "data";
    const auto saves = temporary.path() / "saves";
    fs::create_directories(data);
    write_text(saves / "settings.json", "{not valid json");
    write_text(saves / "settings.json.bad", "previous quarantine");
    write_text(saves / "highscores.json", "{\"version\":1,\"tables\":{\"1\":[]}} trailing");
    {
        Persistence store(saves, data);
        CHECK(store.settings() == Settings{});
        CHECK(store.highscores().entries(1).empty());
        CHECK(store.quarantined_files().size() == 2U);
        CHECK(!fs::exists(saves / "settings.json"));
        CHECK(!fs::exists(saves / "highscores.json"));
    }
    CHECK(read_text(saves / "settings.json.bad") == "previous quarantine");
    CHECK(read_text(saves / "settings.json.bad.1") == "{not valid json");
    CHECK(read_text(saves / "highscores.json.bad").find("trailing") != std::string::npos);
}

TEST_CASE("oversized persistence input is quarantined within its byte bound") {
    epic::test::synthetic::TempDirectory temporary;
    const auto data = temporary.path() / "data";
    const auto saves = temporary.path() / "saves";
    fs::create_directories(data);
    const std::string oversized(epic::core::maximum_settings_bytes + 1U, ' ');
    write_text(saves / "settings.json", oversized);
    Persistence store(saves, data);
    CHECK(store.settings() == Settings{});
    CHECK(store.quarantined_files().size() == 1U);
    CHECK(!fs::exists(saves / "settings.json"));
    CHECK(fs::file_size(saves / "settings.json.bad") == oversized.size());
}

TEST_CASE("persistence writes are atomic bounded and never inside data") {
    epic::test::synthetic::TempDirectory temporary;
    const auto data = temporary.path() / "data";
    const auto saves = temporary.path() / "saves";
    fs::create_directories(data);
    CHECK_THROWS(epic::core::ensure_persistence_outside_data(data / "saves", data));
    CHECK_THROWS(epic::core::atomic_write_text(data / "settings.json", "x", 10, data));
    CHECK(!fs::exists(data / "settings.json"));
    CHECK_THROWS(epic::core::atomic_write_text(saves / "large.json", "12345", 4, data));
    CHECK(!fs::exists(saves / "large.json"));

    Persistence store(saves, data);
    store.settings().scale = 2;
    store.save_settings();
    CHECK(epic::core::settings_from_json(read_text(saves / "settings.json")).scale == 2U);
    store.settings().scale = 3;
    store.save_settings(); // Replace an existing file, not just create it.
    CHECK(epic::core::settings_from_json(read_text(saves / "settings.json")).scale == 3U);

    const auto blocked = saves / "blocked.json";
    fs::create_directories(blocked);
    write_text(blocked / "sentinel.txt", "keep me");
    CHECK_THROWS(epic::core::atomic_write_text(blocked, "replacement", 100, data));
    CHECK(read_text(blocked / "sentinel.txt") == "keep me");
    for (const auto& entry : fs::directory_iterator(saves)) {
        CHECK(entry.path().filename().string().find(".tmp-") == std::string::npos);
    }
    CHECK_THROWS(Persistence(data / "nested", data));
}

TEST_CASE("high scores are per table sorted stable and capped at ten") {
    HighScoreBook book;
    CHECK(book.insert(1, HighScoreEntry{"AAA", 100U, 1U}) == 0U);
    CHECK(book.insert(1, HighScoreEntry{"BBB", 200U, 2U}) == 0U);
    CHECK(book.insert(1, HighScoreEntry{"CCC", 200U, 3U}) == 1U);
    CHECK(book.insert(1, HighScoreEntry{"DDD", 150U, 4U}) == 2U);
    CHECK(book.insert(2, HighScoreEntry{"ZZZ", 999U, 5U}) == 0U);
    const auto& list = book.entries(1);
    CHECK(list.size() == 4U);
    CHECK(list[0].initials == "BBB" && list[1].initials == "CCC");
    CHECK(list[2].initials == "DDD" && list[3].initials == "AAA");
    CHECK(book.entries(2).size() == 1U && book.entries(2)[0].score == 999U);
    CHECK(epic::core::highscores_from_json(epic::core::highscores_to_json(book)) == book);
    CHECK(!book.insert(1, HighScoreEntry{"ZER", 0U, 6U}));

    HighScoreBook full;
    for (unsigned index = 0; index < 10U; ++index) {
        CHECK(full.insert(1, HighScoreEntry{"AAA", 1000U - index, index}) == index);
    }
    CHECK(full.entries(1).size() == 10U);
    CHECK(!full.insert(1, HighScoreEntry{"LOW", 991U, 20U})); // Equal to last: stable order rejects it.
    CHECK(full.insert(1, HighScoreEntry{"NEW", 992U, 21U}) == 9U);
    CHECK(full.entries(1).size() == 10U);
    CHECK(full.entries(1).back().initials == "NEW");
    CHECK(full.insert(1, HighScoreEntry{"MAX", std::numeric_limits<std::uint32_t>::max(), 22U}) == 0U);

    const auto encoded = epic::core::highscores_to_json(full);
    const auto decoded = epic::core::highscores_from_json(encoded);
    CHECK(decoded == full);
    CHECK_THROWS(epic::core::highscores_from_json(
        "{\"version\":1,\"tables\":{\"1\":[{\"initials\":\"AAA\",\"score\":1,\"timestamp\":0},"
        "{\"initials\":\"BBB\",\"score\":2,\"timestamp\":1}]}}"));
}

TEST_CASE("persistence path comparison uses native platform case rules") {
    epic::test::synthetic::TempDirectory temporary;
#ifdef _WIN32
    CHECK(epic::core::persistence_path_within(temporary.path() / L"\u00C4",
                                               temporary.path() / L"\u00E4" / "saves"));
#else
    CHECK(!epic::core::persistence_path_within(temporary.path() / "Data",
                                                temporary.path() / "data" / "saves"));
#endif
}

TEST_CASE("persistence paths remain stable when the current directory changes") {
    epic::test::synthetic::TempDirectory temporary;
    CurrentPathGuard current_path_guard;
    const auto data = temporary.path() / "data";
    const auto saves = temporary.path() / "saves";
    fs::create_directories(data);
    fs::current_path(temporary.path());
    Persistence store("saves", "data");
    store.settings().scale = 2;
    fs::current_path(data);
    store.save_settings();
    fs::current_path(temporary.path());
    CHECK(fs::exists(saves / "settings.json"));
    CHECK(!fs::exists(data / "saves" / "settings.json"));
}

TEST_CASE("a stale persistence instance cannot erase another instance's high score") {
    epic::test::synthetic::TempDirectory temporary;
    const auto data = temporary.path() / "data";
    const auto saves = temporary.path() / "saves";
    fs::create_directories(data);
    Persistence first(saves, data);
    Persistence second(saves, data);
    CHECK(first.add_high_score(1, HighScoreEntry{"AAA", 100U, 1U}) == 0U);
    CHECK(second.add_high_score(1, HighScoreEntry{"BBB", 200U, 2U}) == 0U);
    Persistence reloaded(saves, data);
    const auto& entries = reloaded.highscores().entries(1);
    CHECK(entries.size() == 2U);
    CHECK(entries[0].initials == "BBB" && entries[0].score == 200U);
    CHECK(entries[1].initials == "AAA" && entries[1].score == 100U);
}

TEST_CASE("failed high score insertion preserves the in-memory book") {
    epic::test::synthetic::TempDirectory temporary;
    const auto data = temporary.path() / "data";
    const auto saves = temporary.path() / "saves";
    fs::create_directories(data);
    Persistence first(saves, data);
    Persistence second(saves, data);
    CHECK(first.add_high_score(1, HighScoreEntry{"AAA", 100U, 1U}) == 0U);
    const auto before = second.highscores();
    CHECK(before.entries(1).empty());
    CHECK_THROWS(second.add_high_score(1, HighScoreEntry{"A1C", 200U, 2U}));
    CHECK(second.highscores() == before);
    CHECK(!second.add_high_score(1, HighScoreEntry{"BBB", 0U, 2U}));
    CHECK(second.highscores() == before);
}

TEST_CASE("concurrent persistence instances merge high scores under the lock") {
    epic::test::synthetic::TempDirectory temporary;
    const auto data = temporary.path() / "data";
    const auto saves = temporary.path() / "saves";
    fs::create_directories(data);
    constexpr std::size_t instance_count = 3U;
    std::array<std::unique_ptr<Persistence>, instance_count> stores;
    for (auto& store : stores) {
        store = std::make_unique<Persistence>(saves, data);
    }
    std::array<std::exception_ptr, instance_count> errors{};
    std::array<std::thread, instance_count> threads;
    std::atomic<unsigned> ready{0};
    std::atomic<bool> start{false};
    for (std::size_t index = 0; index < instance_count; ++index) {
        threads[index] = std::thread([&, index]() {
            ready.fetch_add(1U);
            while (!start.load()) {
                std::this_thread::yield();
            }
            try {
                for (unsigned item = 0; item < 2U; ++item) {
                    std::string initials = "AAA";
                    initials[0] = static_cast<char>('A' + index);
                    initials[1] = static_cast<char>('A' + item);
                    const auto score = static_cast<std::uint32_t>(1000U + index * 10U + item);
                    static_cast<void>(stores[index]->add_high_score(
                        1, HighScoreEntry{initials, score, static_cast<std::uint64_t>(index * 2U + item + 1U)}));
                }
            } catch (...) {
                errors[index] = std::current_exception();
            }
        });
    }
    while (ready.load() != instance_count) {
        std::this_thread::yield();
    }
    start.store(true);
    for (auto& thread : threads) {
        thread.join();
    }
    for (const auto& error : errors) {
        if (error) {
            std::rethrow_exception(error);
        }
    }
    Persistence reloaded(saves, data);
    const auto& entries = reloaded.highscores().entries(1);
    CHECK(entries.size() == instance_count * 2U);
    for (std::size_t index = 0; index < instance_count; ++index) {
        for (unsigned item = 0; item < 2U; ++item) {
            const auto score = static_cast<std::uint32_t>(1000U + index * 10U + item);
            const auto found = std::find_if(entries.begin(), entries.end(), [score](const HighScoreEntry& entry) {
                return entry.score == score;
            });
            CHECK(found != entries.end());
        }
    }
}

TEST_CASE("persistence IO failures are not mislabeled as JSON corruption") {
    epic::test::synthetic::TempDirectory temporary;
    const auto data = temporary.path() / "data";
    const auto saves = temporary.path() / "saves";
    fs::create_directories(data);
    fs::create_directories(saves / "settings.json");
    write_text(saves / "settings.json" / "sentinel.txt", "keep me");
    CHECK_THROWS_AS(Persistence(saves, data), std::runtime_error);
    CHECK(read_text(saves / "settings.json" / "sentinel.txt") == "keep me");
    CHECK(!fs::exists(saves / "settings.json.bad"));
}

TEST_CASE("persistence refuses a symbolic-link write target") {
    epic::test::synthetic::TempDirectory temporary;
    const auto data = temporary.path() / "data";
    const auto saves = temporary.path() / "saves";
    const auto victim = temporary.path() / "victim.json";
    fs::create_directories(data);
    write_text(victim, "OLD");
    create_test_symlink(victim, saves / "settings.json");
    CHECK_THROWS_AS(epic::core::atomic_write_text(saves / "settings.json", "NEW", 100, data),
                    std::invalid_argument);
    CHECK(read_text(victim) == "OLD");
}

TEST_CASE("persistence refuses to read original data through a symbolic link") {
    epic::test::synthetic::TempDirectory temporary;
    const auto data = temporary.path() / "data";
    const auto saves = temporary.path() / "saves";
    const auto original = data / "HISCORE.PIN";
    fs::create_directories(data);
    write_text(original, epic::core::settings_to_json(custom_settings()));
    create_test_symlink(original, saves / "settings.json");
    CHECK_THROWS_AS(Persistence(saves, data), std::invalid_argument);
    CHECK(read_text(original) == epic::core::settings_to_json(custom_settings()));
}

TEST_CASE("quarantine never replaces a dangling symbolic link") {
    epic::test::synthetic::TempDirectory temporary;
    const auto data = temporary.path() / "data";
    const auto saves = temporary.path() / "saves";
    fs::create_directories(data);
    write_text(saves / "settings.json", "{not valid json");
    create_test_symlink(saves / "missing-target", saves / "settings.json.bad");
    Persistence store(saves, data);
    CHECK(store.settings() == Settings{});
    CHECK(fs::is_symlink(fs::symlink_status(saves / "settings.json.bad")));
    CHECK(read_text(saves / "settings.json.bad.1") == "{not valid json");
}
