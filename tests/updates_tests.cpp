// The dialogs of the updates, from the first question to the new executable, without network.
#include "platform/updates.h"

#include "core/sha256.h"
#include "platform/viewer_options.h"
#include "synthetic.h"
#include "test_framework.h"
#include "update_fixtures.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <span>
#include <string>
#include <thread>
#include <vector>

namespace {

namespace fs = std::filesystem;
using epic::platform::Updates;

std::string contents(const fs::path& path) {
    std::ifstream input(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
}

class Program {
public:
    Program() { std::ofstream(executable(), std::ios::binary) << "old"; }

    fs::path executable() const { return directory_.path() / "epic-pinball.exe"; }
    fs::path settings() const { return directory_.path() / "updates.cfg"; }
    Updates& updates() { return *updates_; }

    // As the menu does.
    void start(const std::string& version) {
        const std::string name = "epic-pinball-9.8.7-windows-x64.zip";
        const std::string base = std::string(epic::update::release_download_prefix) + "v9.8.7/";
        Updates::Setup setup;
        setup.hooks.fetch = [=, this](const std::string& url) -> std::optional<std::string> {
            ++requests;
            if (offline) {
                return std::nullopt;
            }
            if (url == epic::update::latest_release_url) {
                return "{\"tag_name\": \"v9.8.7\", \"html_url\": \"page\", \"assets\": [{\"name\": \"" + name +
                       "\", \"browser_download_url\": \"" + base + name +
                       "\"}, {\"name\": \"SHA256SUMS\", \"browser_download_url\": \"" + base + "SHA256SUMS\"}]}";
            }
            const auto digest = epic::core::sha256(std::as_bytes(std::span(zip_archive)));
            return (damaged ? std::string(64, '0') : digest) + "  " + name + "\n";
        };
        setup.hooks.download = [this](const std::string&, const fs::path& file, std::uint64_t,
                                      const std::function<bool(std::uint64_t)>& progress) {
            while (waits) {
                if (!progress(1)) {
                    return false;
                }
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
            std::ofstream(file, std::ios::binary)
                .write(reinterpret_cast<const char*>(zip_archive), static_cast<std::streamsize>(sizeof zip_archive));
            return progress(sizeof zip_archive);
        };
        setup.version = version;
        setup.executable = executable();
        setup.suffix = "-windows-x64.zip";
        setup.settings = settings();
        setup.open_page = [this](const std::string& url) { page = url; };
        updates_.emplace(std::move(setup));
    }

    // Until a dialog holds this text, or until the program must start again.
    bool waits_for(const std::string& text) {
        for (int attempt = 0; attempt < 1000; ++attempt) {
            updates_->update(true);
            const auto& dialog = updates_->dialog();
            if (text.empty() ? updates_->restarts()
                             : dialog && (dialog->title + ": " + dialog->text).find(text) != std::string::npos) {
                return true;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
        return false;
    }
    bool stays_silent() {
        for (int attempt = 0; attempt < 20; ++attempt) {
            updates_->update(true);
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
        return !updates_->dialog();
    }

    std::atomic<int> requests{0};
    std::atomic<bool> damaged{false};
    std::atomic<bool> offline{false};
    std::atomic<bool> waits{false};
    std::string page;

private:
    epic::test::synthetic::TempDirectory directory_;
    std::optional<Updates> updates_;
};

} // namespace

TEST_CASE("updates: nothing goes online without the player's agreement") {
    Program program;
    program.start("dev");
    CHECK(program.stays_silent()); // Not a release.
    program.updates().show();
    CHECK(!program.updates().dialog());

    program.start("1.0.0");
    program.updates().update(false); // The menu is busy.
    CHECK(!program.updates().dialog());
    CHECK(program.waits_for("Ask GitHub"));
    program.updates().answer(false);
    CHECK(contents(program.settings()) == "check_updates=no\n");
    program.start("1.0.0");
    CHECK(program.stays_silent()); // No is remembered.
    CHECK(program.requests == 0);
}

TEST_CASE("updates: a new release is offered once, then stays in the notice") {
    Program program;
    program.start("1.0.0");
    CHECK(program.waits_for("Ask GitHub"));
    program.updates().answer(true);
    CHECK(contents(program.settings()) == "check_updates=yes\n");
    CHECK(program.waits_for("Version 9.8.7 is available."));
    CHECK(program.updates().dialog()->yes == "INSTALL");
    program.updates().answer(false);
    CHECK(program.stays_silent());
    CHECK(program.updates().notice() == "VERSION 9.8.7 IS AVAILABLE: PRESS U");
    program.updates().show();
    CHECK(program.waits_for("NEW VERSION"));
    program.updates().answer(false);
    CHECK(contents(program.executable()) == "old");
}

TEST_CASE("updates: a damaged file changes nothing, a good one is installed") {
    Program program;
    std::ofstream(program.settings(), std::ios::binary) << "check_updates=yes\n";
    program.damaged = true;
    program.start("1.0.0");
    CHECK(program.waits_for("NEW VERSION"));
    program.updates().answer(true);
    CHECK(program.waits_for("UPDATE FAILED: The downloaded file is damaged."));
    CHECK(contents(program.executable()) == "old");
    program.updates().answer(true);
    CHECK(program.page == "page");

    program.damaged = false;
    program.updates().show();
    CHECK(program.waits_for("NEW VERSION"));
    program.updates().answer(true);
    CHECK(program.waits_for(""));
    CHECK(!program.updates().dialog());
    CHECK(contents(program.executable()).starts_with("NEWEXE"));
    CHECK(epic::update::clean_after_update(program.executable().parent_path()) == 0);
    CHECK(!fs::exists(program.executable().string() + ".old"));
}

TEST_CASE("updates: a download can be cancelled") {
    Program program;
    std::ofstream(program.settings(), std::ios::binary) << "check_updates=yes\n";
    program.waits = true;
    program.start("1.0.0");
    CHECK(program.waits_for("NEW VERSION"));
    program.updates().answer(true);
    CHECK(program.waits_for("Downloading version 9.8.7"));
    program.updates().answer(false);
    CHECK(program.stays_silent());
    CHECK(!program.updates().restarts());
    CHECK(contents(program.executable()) == "old");
}

TEST_CASE("updates: only the player's own question tells that nothing is new") {
    Program program;
    std::ofstream(program.settings(), std::ios::binary) << "check_updates=yes\n";
    program.start("9.8.7");
    CHECK(program.stays_silent());
    program.updates().show();
    program.updates().answer(true);
    CHECK(program.waits_for("Version 9.8.7 is the latest one."));
    program.updates().answer(false);

    program.offline = true;
    program.updates().show();
    program.updates().answer(true);
    CHECK(program.waits_for("GitHub did not answer."));
    program.updates().answer(false);
    CHECK(program.stays_silent());
}

TEST_CASE("updates: the dialogs fit on the menu's picture") {
    epic::platform::AbgrFrame frame{320, 200, std::vector<std::uint32_t>(320U * 200U, 0xff000000U)};
    const auto empty = frame.pixels;
    epic::platform::draw_update_notice(frame, "VERSION 9.8.7 IS AVAILABLE: PRESS U");
    CHECK(std::equal(frame.pixels.begin(), frame.pixels.begin() + 320 * 189, empty.begin()));
    CHECK(frame.pixels != empty);

    frame.pixels = empty;
    const epic::platform::UpdateDialog dialog{"UPDATE FAILED",
                                              "The files of the game could not be replaced. "
                                              "The installed version was not changed.",
                                              "WEB PAGE", "CLOSE"};
    epic::platform::draw_update_dialog(frame, dialog, false);
    auto other = frame;
    other.pixels = empty;
    epic::platform::draw_update_dialog(other, dialog, true);
    CHECK(frame.pixels != other.pixels); // The selected button shows.
    for (std::size_t y = 0; y < 200; ++y) {
        CHECK(frame.pixels[y * 320] == 0xff000000U && frame.pixels[y * 320 + 319] == 0xff000000U);
    }
}

TEST_CASE("updates: --offline is accepted once") {
    std::string arguments[] = {"epic-pinball", "--offline", "--offline"};
    char* argv[] = {arguments[0].data(), arguments[1].data(), arguments[2].data()};
    CHECK(epic::platform::parse_viewer_arguments(2, argv).offline);
    CHECK(!epic::platform::parse_viewer_arguments(1, argv).offline);
    CHECK_THROWS(epic::platform::parse_viewer_arguments(3, argv));
}
