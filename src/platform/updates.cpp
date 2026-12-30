// Adapted from GPL-3.0-or-later the-incredible-machine-recomp:
// https://github.com/sebsebseb1982/the-incredible-machine-recomp (src/platform/updates.cpp).
#include "platform/updates.h"

#include "core/persistence.h"
#include "platform/launcher.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <fstream>
#include <iostream>
#include <iterator>
#include <utility>
#include <vector>

namespace epic::platform {
namespace {

using update::UpdateChecker;
using update::UpdateFailure;
using update::UpdatePhase;

constexpr std::string_view setting = "check_updates=";
constexpr std::uint64_t maximum_settings_size = 256;

std::string failure_text(const UpdateFailure failure) {
    switch (failure) {
    case UpdateFailure::NoPackage: return "This release has no file for this system.";
    case UpdateFailure::Download: return "The download failed.";
    case UpdateFailure::Checksum: return "The downloaded file is damaged.";
    case UpdateFailure::Install: return "The files of the game could not be replaced.";
    case UpdateFailure::None: break;
    }
    return {};
}

} // namespace

Updates::Updates(Setup setup)
    : setup_(std::move(setup)), checker_(setup_.hooks.fetch, setup_.version),
      updater_(setup_.hooks, setup_.executable, setup_.suffix) {
    read_settings();
    if (consent_.value_or(false)) {
        checker_.start();
    }
}

void Updates::read_settings() {
    std::ifstream input(setup_.settings, std::ios::binary);
    std::string text(maximum_settings_size, '\0');
    input.read(text.data(), static_cast<std::streamsize>(text.size()));
    text.resize(static_cast<std::size_t>(input.gcount()));
    if (text.starts_with(setting)) {
        const auto value = std::string_view(text).substr(setting.size());
        if (value.starts_with("yes")) {
            consent_ = true;
        } else if (value.starts_with("no")) {
            consent_ = false;
        }
    }
}

void Updates::write_settings() const {
    try {
        core::atomic_write_text(setup_.settings, std::string(setting) + (*consent_ ? "yes\n" : "no\n"),
                                maximum_settings_size);
    } catch (const std::exception& error) {
        std::cerr << "The answer about updates was not saved: " << error.what() << '\n'; // Asked again.
    }
}

void Updates::ask(UpdateDialog dialog, Answer answer) {
    dialog_ = std::move(dialog);
    answer_ = std::move(answer);
}

void Updates::answer(const bool yes) {
    dialog_.reset();
    if (const auto given = std::exchange(answer_, {})) {
        given(yes);
    }
}

void Updates::update(const bool may_open) {
    if (installing_) {
        follow();
        return;
    }
    if (restarts_ || dialog_ || !may_open || !checker_.supported()) {
        return;
    }
    if (!consent_) {
        ask_consent(false);
    } else if (const auto release = checker_.release(); release && !offered_) {
        offer(*release);
    } else if (announces_) {
        announce();
    }
}

void Updates::show() {
    if (installing_ || restarts_ || dialog_ || !checker_.supported()) {
        return;
    }
    if (const auto release = checker_.release()) {
        offer(*release);
    } else {
        ask_consent(true);
    }
}

std::string Updates::notice() const {
    const auto release = checker_.release();
    return release && !installing_ ? "VERSION " + release->version.text() + " IS AVAILABLE: PRESS U" : "";
}

void Updates::ask_consent(const bool announces) {
    ask({"UPDATES",
         "Ask GitHub for a new version of this port at each start? Nothing is installed without your agreement.",
         "YES", "NO"},
        [this, announces](const bool yes) {
            consent_ = yes;
            write_settings();
            announces_ = yes && announces;
            if (yes) {
                checker_.start();
            }
        });
}

void Updates::announce() {
    switch (checker_.state()) {
    case UpdateChecker::State::UpToDate:
        ask({"UPDATES", "Version " + setup_.version + " is the latest one.", "CONTINUE", ""});
        break;
    case UpdateChecker::State::Failed: ask({"UPDATES", "GitHub did not answer.", "CONTINUE", ""}); break;
    default: return; // Not known yet.
    }
    announces_ = false;
}

void Updates::offer(const update::ReleaseInfo& release) {
    offered_ = true;
    announces_ = false;
    const auto text = "Version " + release.version.text() + " is available. ";
    if (updater_.can_install(release) && update::install_dir_writable(setup_.executable.parent_path())) {
        ask({"NEW VERSION", text + "Install it now? The game will start again.", "INSTALL", "LATER"},
            [this, release](const bool yes) {
                if (yes) {
                    release_ = release;
                    installing_ = true;
                    cancelled_ = false;
                    updater_.start(release_);
                }
            });
    } else {
        ask({"NEW VERSION", text + "It has to be installed from its web page.", "WEB PAGE", "LATER"},
            [this, url = release.url](const bool yes) {
                if (yes) {
                    setup_.open_page(url);
                }
            });
    }
}

void Updates::follow() {
    const auto status = updater_.status();
    switch (status.phase) {
    case UpdatePhase::Idle: return;
    case UpdatePhase::Done:
        installing_ = false;
        restarts_ = true;
        dialog_.reset();
        return;
    case UpdatePhase::Failed:
        installing_ = false;
        dialog_.reset();
        if (!cancelled_) {
            std::cerr << "Update failed: " << status.detail << '\n';
            ask({"UPDATE FAILED", failure_text(status.failure) + " The installed version was not changed.",
                 "WEB PAGE", "CLOSE"},
                [this](const bool yes) {
                    if (yes) {
                        setup_.open_page(release_.url);
                    }
                });
        }
        return;
    case UpdatePhase::Downloading: {
        if (cancelled_) {
            return; // The network may take a while to notice.
        }
        const auto total = std::max<std::uint64_t>(status.total, 1);
        const auto percentage = std::min<std::uint64_t>(status.done * 100 / total, 100);
        ask({"UPDATE", "Downloading version " + release_.version.text() + "... " + std::to_string(percentage) + "%",
             "CANCEL", ""},
            [this](bool) {
                updater_.cancel();
                cancelled_ = true;
            });
        return;
    }
    case UpdatePhase::Installing: // Too late to cancel, and soon over.
        cancelled_ = false;
        ask({"UPDATE", "Installing version " + release_.version.text() + "...", "PLEASE WAIT", ""});
        return;
    }
}

// ---- Drawing ----------------------------------------------------------------

namespace {

constexpr int letter_width = 6;
constexpr int line_height = 10;
constexpr int box_width = 272;
constexpr int margin = 12;

struct Colour {
    std::uint8_t red, green, blue;
};
constexpr Colour ground{8, 12, 20};
constexpr Colour edge{255, 210, 80};
constexpr Colour ink{220, 220, 220};

int text_width(const std::string_view text) {
    return static_cast<int>(text.size()) * letter_width - 1;
}

void fill(AbgrFrame& frame, const int x, const int y, const int width, const int height, const Colour colour) {
    const auto value = pack_abgr8888(colour.red, colour.green, colour.blue);
    for (int row = std::max(y, 0); row < std::min(y + height, static_cast<int>(frame.height)); ++row) {
        for (int column = std::max(x, 0); column < std::min(x + width, static_cast<int>(frame.width)); ++column) {
            frame.pixels[static_cast<std::size_t>(row) * frame.width + static_cast<std::size_t>(column)] = value;
        }
    }
}

// The launcher's font draws palette indices: here a mask of the letters.
void write(AbgrFrame& frame, const int x, const int y, const std::string_view text, const Colour colour) {
    IndexedFrame mask{frame.width, frame.height, std::vector<std::uint8_t>(frame.pixels.size()), {}};
    draw_launcher_text(mask, x, y, text, 1);
    const auto value = pack_abgr8888(colour.red, colour.green, colour.blue);
    for (std::size_t index = 0; index < mask.pixels.size(); ++index) {
        if (mask.pixels[index] != 0) {
            frame.pixels[index] = value;
        }
    }
}

std::vector<std::string> wrapped(const std::string_view text, const std::size_t length) {
    std::vector<std::string> lines(1);
    for (std::size_t start = 0; start < text.size();) {
        const auto end = std::min(text.find(' ', start), text.size());
        const auto word = text.substr(start, end - start);
        if (!lines.back().empty() && lines.back().size() + 1 + word.size() > length) {
            lines.emplace_back();
        }
        if (!lines.back().empty()) {
            lines.back() += ' ';
        }
        lines.back() += word;
        start = end + 1;
    }
    return lines;
}

} // namespace

void draw_update_dialog(AbgrFrame& frame, const UpdateDialog& dialog, const bool yes_selected) {
    validate_abgr_frame(frame);
    const auto lines = wrapped(dialog.text, (box_width - 2 * margin) / letter_width);
    const int height = 58 + static_cast<int>(lines.size()) * line_height;
    const int left = (static_cast<int>(frame.width) - box_width) / 2;
    const int top = (static_cast<int>(frame.height) - height) / 2;
    fill(frame, left - 1, top - 1, box_width + 2, height + 2, edge);
    fill(frame, left, top, box_width, height, ground);
    write(frame, left + (box_width - text_width(dialog.title)) / 2, top + 9, dialog.title, edge);
    int y = top + 26;
    for (const auto& line : lines) {
        write(frame, left + margin, y, line, ink);
        y += line_height;
    }

    const auto button = [&](const std::string& label, const int centre, const bool selected) {
        const int width = text_width(label) + 12;
        const int x = centre - width / 2;
        fill(frame, x, y + 7, width, 15, selected ? edge : ground);
        write(frame, x + 6, y + 11, label, selected ? ground : ink);
    };
    if (dialog.no.empty()) {
        button(dialog.yes, left + box_width / 2, true);
    } else {
        button(dialog.yes, left + box_width / 3, yes_selected);
        button(dialog.no, left + box_width * 2 / 3, !yes_selected);
    }
}

void draw_update_notice(AbgrFrame& frame, const std::string_view notice) {
    validate_abgr_frame(frame);
    constexpr int height = 11;
    const int top = static_cast<int>(frame.height) - height;
    fill(frame, 0, top, static_cast<int>(frame.width), height, ground);
    write(frame, (static_cast<int>(frame.width) - text_width(notice)) / 2, top + 2, notice, edge);
}

} // namespace epic::platform
