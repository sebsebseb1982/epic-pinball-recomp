#include "game/ep1_sound.h"
#include "test_framework.h"

#include <array>
#include <cstdint>
#include <vector>

using epic::game::Ep1SoundCall;
using epic::game::Ep1SoundDriver;

namespace {

struct Timed {
    unsigned frame = 0;
    Ep1SoundCall call{};
    bool operator==(const Timed&) const = default;
};

std::vector<Timed> run(Ep1SoundDriver& driver, const unsigned frames) {
    std::vector<Timed> result;
    for (unsigned frame = 1; frame <= frames; ++frame) {
        for (const auto& call : driver.tick()) {
            result.push_back({frame, call});
        }
    }
    return result;
}

} // namespace

TEST_CASE("EP1 sound queue plays at 11000 and delays only waiting sounds") {
    Ep1SoundDriver driver;
    CHECK(driver.rate() == 11000 && driver.queue_empty() && run(driver, 10).empty());
    driver.queue(11);
    CHECK(!driver.queue_empty());
    CHECK(run(driver, 1) == (std::vector<Timed>{{1, {11, 11000}}}) && driver.queue_empty());
    // However long the silence, the next sound still waits out the four frames left.
    CHECK(run(driver, 100).empty());
    driver.queue(1);
    driver.queue(2); // Replaces the waiting sound.
    CHECK(run(driver, 20) == (std::vector<Timed>{{5, {2, 11000}}}));
    // A flipper clears that delay.
    driver.queue_without_delay(0x1004);
    CHECK(run(driver, 20) == (std::vector<Timed>{{1, {0x1004, 11000}}}));
}

TEST_CASE("EP1 one-shot rate applies once and stays live") {
    Ep1SoundDriver driver;
    driver.play_once(17, 6400);
    CHECK(run(driver, 10) == (std::vector<Timed>{{1, {17, 6400}}}));
    CHECK(driver.rate() == 6400);
    driver.queue(3); // The queue always uses 11000 and restores the live rate.
    CHECK(run(driver, 1) == (std::vector<Timed>{{1, {3, 11000}}}) && driver.rate() == 6400);
}

TEST_CASE("EP1 upward sweeps step every eight frames then play the end sound") {
    for (const std::uint16_t start : std::array<std::uint16_t, 5>{4000, 5000, 14000, 16000, 18000}) {
        for (const std::uint16_t end : std::array<std::uint16_t, 2>{0, 10}) {
            Ep1SoundDriver driver;
            driver.sweep_up(13, end, start);
            std::vector<Timed> expected;
            unsigned step = 1;
            for (; start + 2000U * step < 24000U; ++step) {
                expected.push_back({8U * step, {13, static_cast<std::uint16_t>(start + 2000U * step)}});
            }
            if (end != 0) {
                expected.push_back({8U * step, {end, 11000}});
            }
            CHECK(run(driver, 400) == expected);
            CHECK(driver.rate() == 11000);
        }
    }
}

TEST_CASE("EP1 downward sweeps step every sixteen frames and overrun their byte counter") {
    for (unsigned start = 3000; start <= 33000; start += 1000) {
        Ep1SoundDriver driver;
        driver.sweep_down(9, static_cast<std::uint16_t>(start));
        std::vector<Timed> expected;
        for (unsigned step = 1; step <= 15 && start - 1000U * step > 3000U && start > 1000U * step; ++step) {
            expected.push_back({16U * step, {9, static_cast<std::uint16_t>(start - 1000U * step)}});
        }
        CHECK(run(driver, 600) == expected);
        // The 255-frame byte limit strands the rate for long sweeps.
        CHECK(driver.rate() == (start <= 18000U ? 11000U : start - 15000U));
    }
}

TEST_CASE("EP1 android activation climbs every 32 frames and silences other sweeps") {
    Ep1SoundDriver driver;
    driver.sweep_up(9, 8, 6000);
    driver.sweep_down(7, 9000);
    driver.activation(8500);
    CHECK(run(driver, 400) == (std::vector<Timed>{{32, {18, 9000}}, {64, {18, 9500}}, {96, {18, 10000}}}));
    CHECK(driver.rate() == 11000);

    // A sweep started meanwhile never steps, but its rate ends the climb at once.
    driver.activation(8500);
    CHECK(run(driver, 40).size() == 1U);
    driver.sweep_up(13, 10, 16000);
    CHECK(run(driver, 400).empty() && driver.rate() == 11000);

    // Flippers still sound: only DS 0x0ADE and 0x0AE6 mute them.
    driver.activation(8500);
    static_cast<void>(run(driver, 1));
    driver.queue_without_delay(0x1004);
    CHECK(run(driver, 1) == (std::vector<Timed>{{1, {0x1004, 11000}}}));
}

TEST_CASE("EP1 sweeps drop flipper sounds and share the live rate with one-shots") {
    Ep1SoundDriver driver;
    driver.sweep_up(13, 0, 4000);
    driver.queue_without_delay(0xf004);
    CHECK(run(driver, 1).empty() && driver.queue_empty()); // Dropped, not deferred.
    driver.queue(11);
    CHECK(run(driver, 6) == (std::vector<Timed>{{5, {11, 11000}}})); // Others still play.
    // Frame 8: the sweep step comes first, so the one-shot takes its rate.
    driver.play_once(17, 9000);
    CHECK(run(driver, 1) == (std::vector<Timed>{{1, {13, 11000}}, {1, {17, 11000}}}));

    // Both sweeps at once move the same word.
    Ep1SoundDriver both;
    both.sweep_down(7, 9000);
    both.sweep_up(10, 0, 14000);
    CHECK(run(both, 16) == (std::vector<Timed>{{8, {10, 16000}}, {16, {10, 18000}}, {16, {7, 17000}}}));
}
