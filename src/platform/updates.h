#pragma once

#include "platform/framebuffer.h"
#include "update/self_update.h"
#include "update/update_checker.h"

#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <string_view>

namespace epic::platform {

// A question, or a message when `no` is empty.
struct UpdateDialog {
    std::string title;
    std::string text;
    std::string yes;
    std::string no;

    bool operator==(const UpdateDialog&) const = default;
};

// Addition of the port: tells the player about a newer release and installs it. Nothing goes
// online before the player agrees, nothing is installed without another agreement. No SDL
// here: the menu's host shows the dialogs and gives the answers.
class Updates {
public:
    struct Setup {
        update::UpdateHooks hooks;
        std::string version;              // Of this program.
        std::filesystem::path executable; // Replaced by an update; empty when unknown.
        std::string suffix;               // platform_archive_suffix().
        std::filesystem::path settings;   // Keeps the answer to the first question.
        std::function<void(const std::string& url)> open_page;
    };

    explicit Updates(Setup setup);

    // At each picture. A new dialog only opens when `may_open`.
    void update(bool may_open);
    // When the player asks for it: the new release, or the first question again.
    void show();

    const std::optional<UpdateDialog>& dialog() const noexcept { return dialog_; }
    void answer(bool yes);
    // One line for the main menu, empty when there is nothing new.
    std::string notice() const;
    // The new version is in place: the program must start again.
    bool restarts() const noexcept { return restarts_; }

private:
    using Answer = std::function<void(bool)>;

    void read_settings();
    void write_settings() const;
    void ask(UpdateDialog dialog, Answer answer = {});
    void ask_consent(bool announces);
    void announce();
    void offer(const update::ReleaseInfo& release);
    void follow();

    Setup setup_;
    update::UpdateChecker checker_;
    update::SelfUpdater updater_;
    std::optional<UpdateDialog> dialog_;
    Answer answer_;
    std::optional<bool> consent_; // Unknown before the first answer.
    bool announces_ = false;      // Tells the result of the search, even when nothing is new.
    bool offered_ = false;
    bool installing_ = false;
    bool cancelled_ = false;
    bool restarts_ = false;
    update::ReleaseInfo release_; // Being installed.
};

// Over a picture at least 320 pixels wide, with the font of the port.
void draw_update_dialog(AbgrFrame& frame, const UpdateDialog& dialog, bool yes_selected);
void draw_update_notice(AbgrFrame& frame, std::string_view notice);

} // namespace epic::platform
