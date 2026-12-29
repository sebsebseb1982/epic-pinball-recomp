// Lets a table play by itself from the first ball to the end of the game, on the user's data:
// with the original's demo, or with the same moves here when that demo never starts. The expected totals are port regression baselines: they were
// never compared with a run of the original.
#include "game/table_rules.h"
#include "platform/play_sandbox.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>

namespace {

constexpr int skipped = 77;
constexpr unsigned frame_limit = 60000;

struct Expected {
    int table;
    unsigned frames;
    std::uint32_t score;
};

constexpr Expected expected_games[] = {
    {2, 6767, 12785000},
    {3, 5776, 74700},
    {4, 6976, 8450000},
    {5, 5176, 10500},
    {6, 7376, 4905000},
    {7, 35776, 164222815},
    {8, 20076, 54080000},
    {9, 13915, 1141450},
    {10, 5742, 10945000},
    {11, 5278, 2015000},
    {12, 2959, 980000},
    {13, 3415, 1070000},
};

// The demos of EP3, EP4, EP6, EP7 and EP8 hold their plunger for ever.
bool demo_starts(const int table) { return table < 3; }

// The demo's flipper windows, and a full plunger now and then.
// The later tables' longer lanes keep the ball in step with a regular pull, so theirs waits for
// the full charge, then taps to leave the final scores once nothing moves any more. A ball lost
// within the grace time comes back and would follow the same path for ever: every eighth pull is weaker.
class Hands {
public:
    explicit Hands(const bool waits) noexcept : waits_(waits) {}

    epic::game::FrameInput next(const epic::game::ClassicPhysics& physics) {
        using epic::game::InputBit;
        if (hold_ == 0) {
            flippers_ = epic::game::FrameInput{};
        } else {
            --hold_;
        }
        for (const auto& ball : physics.balls()) {
            const bool left = ball.x >= 0x58 && ball.x <= 0x8a;
            if (ball.active == 1 && ball.y >= 0x15e && (left || (ball.x >= 0x94 && ball.x <= 0xc1))) {
                flippers_ = flippers_ | epic::game::FrameInput(left ? InputBit::left : InputBit::right);
                hold_ = 10;
                break;
            }
        }
        const bool pull = waits_ ? charges(physics) : clock_++ % 100U < 75U;
        const auto moves = pull ? flippers_ | epic::game::FrameInput(InputBit::plunger) : flippers_;
        return balanced(physics.balls()[0]) ? moves | epic::game::FrameInput(InputBit::nudge_a) : moves;
    }

private:
    // A ball can balance on the tip of a post for ever (EP9, at 257,275): like a player, nudge the table.
    bool balanced(const epic::game::BallState& ball) {
        const bool near = std::abs(ball.x - rest_x_) < 3 && std::abs(ball.y - rest_y_) < 3;
        if (ball.active != 1 || !near) {
            rest_x_ = ball.x;
            rest_y_ = ball.y;
            still_ = 0;
            return false;
        }
        still_ = (still_ + 1U) % 604U;
        return still_ >= 600U;
    }

    bool charges(const epic::game::ClassicPhysics& physics) {
        const auto& ball = physics.balls()[0];
        const auto charge = physics.plunger_charge();
        pulls_ += charge < charge_ ? 1U : 0U;
        const bool moved = ball.x != x_ || ball.y != y_ || charge != charge_;
        x_ = ball.x;
        y_ = ball.y;
        charge_ = charge;
        clock_ = moved ? 0 : clock_ + 1U;
        return clock_ > 100 ? clock_ % 100U < 50U : charge + pulls_ / 8U * 20U < physics.data().plunger.maximum;
    }

    std::int16_t x_ = 0;
    std::int16_t y_ = 0;
    std::uint16_t charge_ = 0;
    unsigned pulls_ = 0;
    int rest_x_ = 0;
    int rest_y_ = 0;
    unsigned still_ = 0;
    epic::game::FrameInput flippers_;
    bool waits_;
    unsigned hold_ = 0;
    unsigned clock_ = 0;
};

void expect(const bool condition, const std::string& message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

// Presses each flipper key in turn: both flippers move on the picture, then look as they did at rest.
void check_flipper_pictures(const epic::core::DataDirectory& data, const int table) {
    using epic::game::InputBit;
    epic::platform::PlaySession session(data, table, true, true, true, true, true, epic::game::GameOptions{});
    session.reset_interactive();
    const auto run = [&](const epic::game::FrameInput input, const unsigned frames) {
        for (unsigned frame = 0; frame < frames; ++frame) {
            session.physics().set_input(input);
            session.physics().run_frame();
            static_cast<void>(session.render(true, 0));
        }
        return session.render(true, 0);
    };
    const auto changed = [](const epic::platform::IndexedFrame& before, const epic::platform::IndexedFrame& after) {
        unsigned count = 0;
        for (std::size_t y = 360; y < 400; ++y) {
            for (std::size_t x = 75; x < 222; ++x) {
                count += before.pixels[y * before.width + x] != after.pixels[y * after.width + x] ? 1U : 0U;
            }
        }
        return count;
    };
    const auto rest = run({}, 60);
    for (const auto key : {InputBit::left, InputBit::right}) {
        const std::string side = key == InputBit::left ? "left" : "right";
        expect(changed(rest, run(epic::game::FrameInput(key), 8)) > 100, "The " + side + " flipper does not move");
        const auto left_over = changed(rest, run({}, 15));
        // EP6's left pictures also cover the edge of the SHOOT AGAIN lamp: 24 pixels, not the flipper's.
        expect(left_over <= (table == 6 ? 24U : 0U), "The " + side + " flipper is not drawn at rest after a move: " +
                                   std::to_string(left_over) + " pixels");
    }
}

// Enigma's ring of 64 turning colours is a part of the palette the fades work on (cs:12EB, cs:1359):
// it turns with the table's own colours from the first picture on, and darkens with the rest.
void check_enigma_ring(const epic::core::DataDirectory& data) {
    using Ring = std::array<int, 192>; // From colour 0xa0 on, six bits per component.
    const auto ring = [](epic::platform::PlaySession& session) {
        const auto picture = session.render(true, 0);
        Ring result{};
        for (std::size_t index = 0; index < result.size(); ++index) {
            result[index] = picture.palette[0xa0U * 3U + index] >> 2U;
        }
        return result;
    };
    // The largest difference of a component, for the best turn of the ring.
    const auto distance = [](const Ring& expected, const Ring& actual) {
        int best = 64;
        for (std::size_t turn = 0; turn < 64; ++turn) {
            int worst = 0;
            for (std::size_t index = 0; index < actual.size(); ++index) {
                worst = std::max(worst, std::abs(actual[index] - expected[(index + turn * 3U) % expected.size()]));
            }
            best = std::min(best, worst);
        }
        return best;
    };
    for (const bool intro : {false, true}) {
        epic::game::GameOptions options;
        options.intro = intro;
        epic::platform::PlaySession session(data, 8, true, true, true, true, true, options);
        session.reset_interactive();
        auto& physics = session.physics();
        const auto run = [&](const epic::game::FrameInput input, const unsigned frames) {
            for (unsigned frame = 0; frame < frames; ++frame) {
                physics.set_input(input);
                physics.run_frame();
            }
        };
        epic::platform::PlaySession still(data, 8, true, true, true, true, true, epic::game::GameOptions{});
        still.reset_interactive();
        const Ring table = ring(still);
        for (const unsigned frames : {17U, 40U, 300U, 200U}) { // Fade, scroll, then play.
            run({}, frames);
            const int worst = distance(table, ring(session));
            // The seventeen passes of the fade stop just short of the full colours.
            expect(worst <= (intro ? 6 : 0), std::string("Enigma's ring has wrong colours ") +
                                                 (intro ? "after the introduction: " : "without the introduction: ") +
                                                 std::to_string(worst));
        }
        epic::game::FrameInput quit;
        quit.key = epic::game::InputKey::quit;
        run(quit, 1);
        run({}, 5);
        quit.key = epic::game::InputKey::yes;
        run(quit, 1);
        run({}, 30);
        expect(session.rules()->game_over(), "Q then Y does not leave Enigma");
        const Ring dark = ring(session);
        expect(*std::max_element(dark.begin(), dark.end()) <= 1, "Enigma's ring does not darken with the table");
    }
}

} // namespace

int main(const int argc, char** argv) {
    if (argc != 3) {
        std::cerr << "usage: epic-table-games-tests DATA_DIRECTORY TABLE\n";
        return 2;
    }
    const std::filesystem::path directory(argv[1]);
    const int table = std::stoi(argv[2]);
    std::error_code ignored;
    if (!std::filesystem::exists(directory / ("EP" + std::to_string(table) + ".EXE"), ignored)) {
        std::cout << "[SKIP] EP" << table << " commercial data is absent\n";
        return skipped;
    }
    try {
        const epic::core::DataDirectory data(directory);
        check_flipper_pictures(data, table);
        if (table == 8) {
            check_enigma_ring(data);
        }
        epic::game::GameOptions options;
        options.demo = demo_starts(table);
        Hands hands(table >= 9);
        epic::platform::PlaySession session(data, table, true, true, true, true, true, options);
        session.reset_interactive();
        auto& physics = session.physics();
        const auto* rules = session.rules();
        unsigned frames = 0;
        std::size_t messages = 0;
        std::uint64_t serial = 0;
        while (!rules->game_over() && frames < frame_limit) {
            physics.set_input(options.demo ? epic::game::FrameInput{} : hands.next(physics));
            physics.run_frame([&](std::uint64_t, unsigned, const epic::game::StepReport& report) {
                for (const auto& event : report.rule_events) {
                    expect(event.kind != epic::game::RuleEventKind::unsupported,
                           "Unsupported rule output at frame " + std::to_string(frames));
                }
            });
            if (rules->presentation()->message_serial != serial) {
                serial = rules->presentation()->message_serial;
                ++messages;
            }
            if (frames % 200U == 0) {
                const auto screen = session.render(false, 0);
                expect(screen.width == 320 && screen.height == 240, "The game window is not 320x240");
            }
            ++frames;
        }
        const auto score = rules->score(0);
        if (!rules->game_over()) {
            std::string state = "The game did not end: " + std::to_string(score) + " points, " +
                                std::to_string(messages) + " messages, balls";
            for (const auto& ball : physics.balls()) {
                state += " (" + std::to_string(ball.active) + " " + std::to_string(ball.x) + "," +
                         std::to_string(ball.y) + "," + std::to_string(ball.layer) + ")";
            }
            throw std::runtime_error(state);
        }
        expect(physics.divide_faults() == 0 && physics.loop_guard_trips() == 0, "Physics guard tripped");
        expect(score != 0 && messages > 2, "The game scored nothing or stayed silent: " + std::to_string(frames) + " frames, " +
                                                   std::to_string(score) + " points, " + std::to_string(messages) + " messages");
        std::cout << "EP" << table << " game: " << frames << " frames, " << score << " points, "
                  << messages << " messages\n";
        bool known = false;
        for (const auto& game : expected_games) {
            if (game.table == table) {
                known = true;
                expect(game.frames == frames && game.score == score, "The game changed: update the baseline "
                                                                     "only for an intended change");
            }
        }
        expect(known, "No baseline for this table");
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "[FAIL] EP" << table << ": " << error.what() << '\n';
        return 1;
    }
}
