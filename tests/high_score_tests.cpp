#include "test_framework.h"

#include "core/persistence.h"
#include "platform/launcher.h"
#include "synthetic.h"

#include <array>
#include <cstdint>
#include <filesystem>
#include <string>

namespace {

class FakeRules final : public epic::game::RulesRuntime {
public:
    std::uint32_t score(const std::size_t player) const noexcept override {
        return players_ == 1 ? score_ : player_scores_.at(player);
    }
    std::size_t player_count() const noexcept override { return players_; }
    bool game_over() const noexcept override { return over_; }

    std::uint32_t score_ = 0;
    std::size_t players_ = 1;
    std::array<std::uint32_t, 4> player_scores_{};
    bool over_ = false;
};

epic::platform::ViewerOptions interactive_game() {
    epic::platform::ViewerOptions options;
    options.game = true;
    options.data_explicit = true;
    options.table_explicit = true;
    options.table = 1;
    return options;
}

} // namespace

TEST_CASE("high score controller saves keyboard entry rank and reloads after restart") {
    epic::test::synthetic::TempDirectory temporary;
    const auto data = temporary.path() / "data";
    const auto saves = temporary.path() / "saves";
    std::filesystem::create_directories(data);
    epic::core::Persistence store(saves, data);
    FakeRules rules;
    rules.score_ = 123456U;
    rules.over_ = true;
    epic::platform::HighScoreController controller;
    controller.update(interactive_game(), &rules, 1, &store);
    CHECK(controller.entering());
    CHECK(!controller.result());
    CHECK(controller.score() == 123456U);
    controller.type('a');
    controller.type('b');
    controller.type('c');
    CHECK(controller.result());
    CHECK(controller.saved_entry().has_value());
    CHECK(controller.saved_entry()->initials == "ABC");
    CHECK(controller.rank() == 0U);
    CHECK(store.highscores().entries(1).size() == 1U);
    controller.handle(epic::platform::LauncherAction::accept);
    CHECK(controller.acknowledged());

    epic::core::Persistence restarted(saves, data);
    CHECK(restarted.highscores().entries(1).size() == 1U);
    CHECK(restarted.highscores().entries(1)[0].initials == "ABC");
    CHECK(restarted.highscores().entries(1)[0].score == 123456U);
    CHECK(restarted.highscores().entries(1)[0].timestamp <= epic::core::maximum_persistence_timestamp);
}

TEST_CASE("high score controller accepts gamepad initials and cancel does not write") {
    epic::test::synthetic::TempDirectory temporary;
    const auto data = temporary.path() / "data";
    std::filesystem::create_directories(data);
    FakeRules rules;
    rules.score_ = 50U;
    rules.over_ = true;
    {
        epic::core::Persistence store(temporary.path() / "pad", data);
        epic::platform::HighScoreController controller;
        controller.update(interactive_game(), &rules, 1, &store);
        controller.handle(epic::platform::LauncherAction::up); // B
        controller.handle(epic::platform::LauncherAction::accept);
        controller.handle(epic::platform::LauncherAction::down); // Z
        controller.handle(epic::platform::LauncherAction::accept);
        controller.handle(epic::platform::LauncherAction::up); // B
        controller.handle(epic::platform::LauncherAction::start);
        CHECK(controller.result());
        CHECK(controller.saved_entry()->initials == "BZB");
        controller.handle(epic::platform::LauncherAction::back);
        CHECK(controller.acknowledged());
    }
    {
        epic::core::Persistence store(temporary.path() / "cancel", data);
        epic::platform::HighScoreController controller;
        controller.update(interactive_game(), &rules, 1, &store);
        CHECK(controller.entering());
        controller.cancel();
        CHECK(!controller.entering() && !controller.result());
        CHECK(store.highscores().entries(1).empty());
        CHECK(!std::filesystem::exists(store.highscores_path()));
    }
}

TEST_CASE("S6a each qualifying player is asked in turn") {
    epic::test::synthetic::TempDirectory temporary;
    const auto data = temporary.path() / "data";
    std::filesystem::create_directories(data);
    epic::core::Persistence store(temporary.path() / "saves", data);
    FakeRules rules;
    rules.players_ = 4;
    rules.player_scores_ = {500, 0, 900, 700}; // Zero never qualifies.
    epic::platform::HighScoreController controller;
    controller.update(interactive_game(), &rules, 1, &store);
    CHECK(!controller.entering());
    rules.over_ = true;
    controller.update(interactive_game(), &rules, 1, &store);
    CHECK(controller.entering() && controller.player() == 0 && controller.score() == 500U);
    for (const char letter : {'A', 'A', 'A'}) {
        controller.type(letter);
    }
    CHECK(controller.result() && controller.rank() == 0);
    controller.handle(epic::platform::LauncherAction::accept);
    CHECK(!controller.acknowledged() && !controller.result() && controller.entering());
    CHECK(controller.player() == 2 && controller.score() == 900U && controller.initials().position() == 0);
    controller.cancel(); // Only this player gives up.
    CHECK(controller.entering() && controller.player() == 3 && controller.score() == 700U);
    for (const char letter : {'D', 'D', 'D'}) {
        controller.type(letter);
    }
    CHECK(controller.result() && controller.rank() == 0);
    controller.handle(epic::platform::LauncherAction::accept);
    CHECK(controller.acknowledged() && !controller.entering());
    CHECK(store.highscores().entries(1).size() == 2U && store.highscores().entries(1)[0].score == 700U &&
          store.highscores().entries(1)[1].score == 500U);
}

TEST_CASE("high score controller is exclusive to interactive game and rejects zero") {
    epic::test::synthetic::TempDirectory temporary;
    const auto data = temporary.path() / "data";
    std::filesystem::create_directories(data);
    epic::core::Persistence store(temporary.path() / "saves", data);
    FakeRules rules;
    rules.score_ = 100U;
    rules.over_ = true;
    auto options = interactive_game();
    CHECK(epic::platform::high_score_entry_enabled(options));
    options.play = true;
    CHECK(!epic::platform::high_score_entry_enabled(options));
    options = interactive_game();
    options.viewer = true;
    CHECK(!epic::platform::high_score_entry_enabled(options));
    options = interactive_game();
    options.launcher = true;
    CHECK(!epic::platform::high_score_entry_enabled(options));
    options = interactive_game();
    options.table = 2;
    CHECK(epic::platform::high_score_entry_enabled(options));
    options = interactive_game();
    options.headless = true;
    CHECK(!epic::platform::high_score_entry_enabled(options));
    options = interactive_game();
    options.smoke_test = true;
    CHECK(!epic::platform::high_score_entry_enabled(options));
    options = interactive_game();
    options.scenario = "scenario.json";
    CHECK(!epic::platform::high_score_entry_enabled(options));

    epic::platform::HighScoreController controller;
    controller.update(interactive_game(), &rules, 1, &store);
    CHECK(controller.entering());
    controller.reset();
    rules.score_ = 0;
    controller.update(interactive_game(), &rules, 1, &store);
    CHECK(!controller.entering());
    CHECK(store.highscores().entries(1).empty());

    options = interactive_game();
    options.play = true;
    controller.update(options, &rules, 1, &store);
    CHECK(!controller.entering());
}
