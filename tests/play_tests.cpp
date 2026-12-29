#include "game/table_rules.h"
#include "test_framework.h"

#include "engine/physics_data.h"
#include "platform/play_input.h"
#include "platform/play_sandbox.h"
#include "platform/viewer_options.h"
#include "synthetic.h"

#ifdef EPIC_PLAY_HAS_SDL
#include "platform/play_sdl_input.h"
#endif

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

using epic::game::BallState;
using epic::game::ClassicPhysics;
using epic::game::FrameInput;
using epic::game::InputBit;
using epic::platform::FrameAccumulator;
using epic::platform::PlayCamera;
using epic::platform::PlayControl;
using epic::platform::PlayDevice;
using epic::platform::PlayInputState;
using epic::platform::PlaySource;
using epic::platform::ViewerOptions;

ViewerOptions parse_arguments(const std::vector<std::string>& arguments) {
    std::vector<std::string> storage;
    storage.reserve(arguments.size() + 1U);
    storage.emplace_back("epic-pinball");
    storage.insert(storage.end(), arguments.begin(), arguments.end());
    std::vector<char*> argv;
    argv.reserve(storage.size());
    for (auto& argument : storage) {
        argv.push_back(argument.data());
    }
    return epic::platform::parse_viewer_arguments(static_cast<int>(argv.size()), argv.data());
}

epic::engine::PhysicsData minimal_physics_data() {
    epic::engine::PhysicsData data;
    data.initial_collision_buffer.assign(epic::engine::physics_playfield_size, 0);
    data.ball.width = 1;
    data.ball.height = 1;
    data.ball.pixels = {7};
    data.flipper_groups.resize(1);
    data.flipper_groups[0].left = true;
    data.flipper_groups[0].rest_angle = 9;
    data.flipper_groups[0].initial_angle = 2;
    data.flipper_groups[0].initial_drawn = 2;
    data.flippers.resize(1);
    data.flippers[0].group = 0;
    epic::engine::validate_physics_data(data);
    return data;
}

class FixedScoreRules final : public epic::game::RulesRuntime {
public:
    explicit FixedScoreRules(const std::uint32_t value) : value_(value) {}
    std::uint32_t score(const std::size_t player) const noexcept override {
        return player == 0 ? value_ : 0;
    }
    void set_score(const std::uint32_t value) noexcept { value_ = value; }

private:
    std::uint32_t value_;
};

} // namespace

TEST_CASE("play options preserve viewer mode and validate EP1/EP2/EP13 scripted mode") {
    const auto viewer = parse_arguments({"--viewer"});
    CHECK(viewer.viewer && !viewer.play);
    const auto smoke = parse_arguments({"--smoke-test", "--frames", "2"});
    CHECK(smoke.smoke_test && smoke.frames == 2U && !smoke.play);
    CHECK_THROWS(parse_arguments({"--data", "data", "--table", "1"}));
    CHECK_THROWS(parse_arguments({"--viewer", "--frames", "1"}));

    const auto play = parse_arguments(
        {"--data", "data", "--table", "1", "--play", "--fullscreen", "--scale", "2"});
    CHECK(play.play && play.fullscreen && play.scale == 2U && play.scale_explicit);
    const auto ep2 = parse_arguments({"--data", "data", "--table", "2", "--play"});
    CHECK(ep2.play && ep2.table == 2);
    const auto ep13 = parse_arguments({"--data", "data", "--table", "13", "--play"});
    CHECK(ep13.play && ep13.table == 13);
    for (int table = 3; table <= 12; ++table) {
        CHECK_THROWS(parse_arguments(
            {"--data", "data", "--table", std::to_string(table), "--play"}));
    }
    CHECK_THROWS(parse_arguments(
        {"--data", "data", "--table", "1", "--play", "--smoke-test"}));
    CHECK_THROWS(parse_arguments({"--play"}));
    CHECK_THROWS(parse_arguments({"--data", "data", "--table", "1", "--play", "--viewer"}));

    const auto headless = parse_arguments(
        {"--data", "data", "--table", "1", "--play", "--headless",
         "--scenario", "scenario.json", "--frames", "0",
         "--trace", "out.jsonl", "--snapshot", "out.bmp"});
    CHECK(headless.play && headless.headless && headless.frames == 0U);
    CHECK(headless.scenario == "scenario.json" && headless.trace == "out.jsonl");
    const auto ep2_headless = parse_arguments(
        {"--data", "data", "--table", "2", "--play", "--headless", "--frames", "0"});
    CHECK(ep2_headless.play && ep2_headless.headless && ep2_headless.table == 2);
    const auto ep13_headless = parse_arguments(
        {"--data", "data", "--table", "13", "--play", "--headless", "--frames", "0"});
    CHECK(ep13_headless.play && ep13_headless.headless && ep13_headless.table == 13);
    const auto arbitrary_snapshot = parse_arguments(
        {"--data", "data", "--table", "1", "--play", "--headless", "--frames", "1",
         "--snapshot", "snapshot.bin"});
    CHECK(arbitrary_snapshot.snapshot == "snapshot.bin"); // Same acceptance as epic-physics.
    CHECK_THROWS(parse_arguments(
        {"--data", "data", "--table", "1", "--play", "--scenario", "scenario.json"}));
    CHECK_THROWS(parse_arguments(
        {"--data", "data", "--table", "1", "--play", "--headless", "--frames", "1", "--scale", "2"}));
    CHECK_THROWS(parse_arguments(
        {"--data", "data", "--table", "1", "--play", "--headless", "--fullscreen", "--frames", "1"}));
    CHECK_THROWS(parse_arguments({"--headless", "--frames", "1", "--trace", "out.jsonl"}));
    const std::string help = epic::platform::viewer_help();
    CHECK(help.find("sandbox_validated") != std::string::npos);
    CHECK(help.find("validated_table=13") != std::string::npos);
    CHECK(help.find("EP3..EP6/EP8..EP12=data_only/refused") != std::string::npos);
    CHECK(help.find("EP7=M2f headless flat-wall only") != std::string::npos);
    CHECK(help.find("sensors.sprite_mask") != std::string::npos);
    CHECK(help.find("sensors.lockout_per_ball") != std::string::npos);
    CHECK(help.find("NOT dynamically validated") != std::string::npos);
    CHECK(help.find("--game") != std::string::npos);
    CHECK(help.find("PARTIAL, NOT COMPLETE OR FAITHFUL EP1") != std::string::npos);
}

TEST_CASE("play selector cycles through exactly EP1 EP2 and EP13") {
    CHECK(epic::platform::cycle_play_selector_table(1, 1) == 2);
    CHECK(epic::platform::cycle_play_selector_table(2, 1) == 13);
    CHECK(epic::platform::cycle_play_selector_table(13, 1) == 1);
    CHECK(epic::platform::cycle_play_selector_table(1, -1) == 13);
    CHECK(epic::platform::cycle_play_selector_table(13, -1) == 2);
    CHECK(epic::platform::cycle_play_selector_table(2, -1) == 1);
    CHECK(epic::platform::cycle_play_selector_table(3, 1) == 1);
}

TEST_CASE("play output guards refuse data writes and aliased outputs") {
    epic::test::synthetic::TempDirectory temporary;
    const auto data = temporary.path() / "data";
    const auto outside = temporary.path() / "outside";
    std::filesystem::create_directories(data);
    std::filesystem::create_directories(outside);
    const auto data_text = data.string();
    const auto outside_text = outside.string();

    CHECK_THROWS(parse_arguments(
        {"--data", data_text, "--table", "1", "--play", "--headless", "--frames", "1",
         "--trace", (data / "trace.jsonl").string()}));
    CHECK_THROWS(parse_arguments(
        {"--data", data_text, "--table", "1", "--play", "--headless", "--frames", "1",
         "--snapshot", (data / "snapshot.bmp").string()}));
    CHECK_THROWS(parse_arguments(
        {"--data", data_text, "--table", "1", "--play", "--headless", "--frames", "1",
         "--trace", (outside / "same.bmp").string(),
         "--snapshot", (outside / "same.bmp").string()}));
    const auto valid = parse_arguments(
        {"--data", data_text, "--table", "1", "--play", "--headless", "--frames", "1",
         "--trace", (outside / "trace.jsonl").string(),
         "--snapshot", (outside / "snapshot.bmp").string()});
    CHECK(valid.trace != valid.snapshot);
}

TEST_CASE("play input aliases releases device clearing and focus reset") {
    PlayInputState inputs;
    const PlaySource left_shift{PlayDevice::keyboard, 1};
    const PlaySource left_arrow{PlayDevice::keyboard, 2};
    inputs.set(left_shift, PlayControl::left, true);
    inputs.set(left_arrow, PlayControl::left, true);
    inputs.set(left_shift, PlayControl::left, false);
    CHECK(inputs.contains(PlayControl::left));
    CHECK(inputs.frame_input().contains(InputBit::left));
    inputs.set(left_arrow, PlayControl::left, false);
    CHECK(!inputs.contains(PlayControl::left));
    CHECK(inputs.frame_input().bits == 0);

    const PlaySource control{PlayDevice::keyboard, 3};
    const PlaySource controller_a{PlayDevice::controller, 4};
    inputs.set(control, PlayControl::plunger, true);
    inputs.set(controller_a, PlayControl::plunger, true);
    inputs.set(control, PlayControl::plunger, false);
    CHECK(inputs.frame_input().contains(InputBit::plunger));
    inputs.set(PlaySource{PlayDevice::keyboard, 5}, PlayControl::space, true);
    inputs.set(PlaySource{PlayDevice::keyboard, 6}, PlayControl::nudge_a, true);
    inputs.set(PlaySource{PlayDevice::controller, 7}, PlayControl::nudge_b, true);
    const auto bits = inputs.frame_input();
    CHECK(bits.contains(InputBit::plunger) && bits.contains(InputBit::space));
    CHECK(bits.contains(InputBit::nudge_a) && bits.contains(InputBit::nudge_b));
    inputs.clear(PlayDevice::controller);
    CHECK(!inputs.frame_input().contains(InputBit::plunger));
    CHECK(!inputs.frame_input().contains(InputBit::nudge_b));
    CHECK(inputs.frame_input().contains(InputBit::space));
    inputs.clear(); // Focus loss/R uses the same all-source clear.
    CHECK(inputs.held_count() == 0U && inputs.frame_input().bits == 0);
}

#ifdef EPIC_PLAY_HAS_SDL
TEST_CASE("SDL keyboard and controller mapping matches the play contract") {
    using epic::platform::play_control_for_button;
    using epic::platform::play_control_for_key;
    CHECK(play_control_for_key(SDLK_LSHIFT) == PlayControl::left);
    CHECK(play_control_for_key(SDLK_LEFT) == PlayControl::left);
    CHECK(play_control_for_key(SDLK_RSHIFT) == PlayControl::right);
    CHECK(play_control_for_key(SDLK_RIGHT) == PlayControl::right);
    CHECK(play_control_for_key(SDLK_LCTRL) == PlayControl::plunger);
    CHECK(play_control_for_key(SDLK_RCTRL) == PlayControl::plunger);
    CHECK(play_control_for_key(SDLK_SPACE) == PlayControl::space);
    CHECK(play_control_for_key(SDLK_z) == PlayControl::nudge_a);
    CHECK(play_control_for_key(SDLK_COMMA) == PlayControl::nudge_a);
    CHECK(play_control_for_key(SDLK_SLASH) == PlayControl::nudge_b);
    CHECK(play_control_for_key(SDLK_UP) == PlayControl::camera_up);
    CHECK(play_control_for_key(SDLK_DOWN) == PlayControl::camera_down);
    CHECK(play_control_for_key(SDLK_r) == PlayControl::reset);
    CHECK(play_control_for_key(SDLK_ESCAPE) == PlayControl::back);
    CHECK(play_control_for_key(SDLK_TAB) == PlayControl::full);
    CHECK(play_control_for_key(SDLK_F7) == PlayControl::full);
    CHECK(play_control_for_key(SDLK_F11) == PlayControl::fullscreen);
    CHECK(play_control_for_key(SDLK_RETURN) == PlayControl::accept);
    CHECK(play_control_for_key(SDLK_a) == PlayControl::none);

    CHECK(play_control_for_button(SDL_CONTROLLER_BUTTON_LEFTSHOULDER) == PlayControl::left);
    CHECK(play_control_for_button(SDL_CONTROLLER_BUTTON_RIGHTSHOULDER) == PlayControl::right);
    CHECK(play_control_for_button(SDL_CONTROLLER_BUTTON_A) == PlayControl::plunger);
    CHECK(play_control_for_button(SDL_CONTROLLER_BUTTON_X) == PlayControl::nudge_a);
    CHECK(play_control_for_button(SDL_CONTROLLER_BUTTON_Y) == PlayControl::nudge_b);
    CHECK(play_control_for_button(SDL_CONTROLLER_BUTTON_START) == PlayControl::back);
    CHECK(play_control_for_button(SDL_CONTROLLER_BUTTON_DPAD_UP) == PlayControl::camera_up);
    CHECK(play_control_for_button(SDL_CONTROLLER_BUTTON_DPAD_DOWN) == PlayControl::camera_down);
    CHECK(play_control_for_button(SDL_CONTROLLER_BUTTON_B) == PlayControl::none);
}
#endif

TEST_CASE("S6b the last key event is the key while it goes down, none after any release") {
    using epic::game::InputKey;
    PlayInputState inputs;
    inputs.set(PlaySource{PlayDevice::keyboard, 1}, PlayControl::left, true);
    CHECK(inputs.frame_input().key == InputKey::none);
    inputs.set_key(InputKey::pause);
    CHECK(inputs.frame_input().key == InputKey::pause && inputs.frame_input().contains(InputBit::left));
    inputs.set_key(InputKey::none);
    CHECK(inputs.frame_input() == epic::game::FrameInput{InputBit::left});
    inputs.set_key(InputKey::yes);
    inputs.clear();
    CHECK(inputs.frame_input() == epic::game::FrameInput{});
    inputs.set_key(InputKey::yes);
    inputs.clear(PlayDevice::controller);
    CHECK(inputs.frame_input().key == InputKey::none);
#ifdef EPIC_PLAY_HAS_SDL
    using epic::platform::input_key_for_button;
    using epic::platform::input_key_for_key;
    CHECK(input_key_for_key(SDLK_p) == InputKey::pause && input_key_for_button(SDL_CONTROLLER_BUTTON_BACK) == InputKey::pause);
    CHECK(input_key_for_key(SDLK_ESCAPE) == InputKey::quit && input_key_for_key(SDLK_q) == InputKey::quit &&
          input_key_for_button(SDL_CONTROLLER_BUTTON_START) == InputKey::quit);
    CHECK(input_key_for_key(SDLK_y) == InputKey::yes && input_key_for_key(SDLK_z) == InputKey::yes &&
          input_key_for_button(SDL_CONTROLLER_BUTTON_A) == InputKey::yes);
    CHECK(input_key_for_key(SDLK_n) == InputKey::no && input_key_for_key(SDLK_j) == InputKey::no &&
          input_key_for_button(SDL_CONTROLLER_BUTTON_B) == InputKey::no);
    CHECK(input_key_for_key(SDLK_b) == InputKey::add_ball && input_key_for_key(SDLK_LSHIFT) == InputKey::other &&
          input_key_for_button(SDL_CONTROLLER_BUTTON_X) == InputKey::other);
#endif
}

TEST_CASE("S5c Enter is a held control with its own input bit") {
    PlayInputState inputs;
    const PlaySource enter{PlayDevice::keyboard, 40};
    inputs.set(enter, PlayControl::accept, true);
    CHECK(inputs.frame_input().bits == static_cast<std::uint8_t>(InputBit::enter));
    inputs.set(enter, PlayControl::accept, false);
    CHECK(inputs.frame_input().bits == 0);
}

TEST_CASE("play FrameInput reaches all three steps and interactive reset clears state") {
    ClassicPhysics physics(minimal_physics_data());
    epic::platform::reset_interactive_play(physics);
    CHECK(physics.flippers()[0].angle == 9);
    CHECK(physics.balls()[0].active == 1);
    CHECK(physics.balls()[0].x == physics.data().serve.x);
    CHECK(physics.balls()[0].y == physics.data().serve.y);

    PlayInputState inputs;
    const PlaySource left{PlayDevice::keyboard, 10};
    inputs.set(left, PlayControl::left, true);
    physics.set_input(inputs.frame_input());
    physics.run_frame();
    CHECK(physics.frame_count() == 1U && physics.step_count() == 3U);
    CHECK(physics.input().contains(InputBit::left));
    CHECK(physics.flippers()[0].angle == 6); // One update in each of the 3 steps.

    inputs.set(left, PlayControl::left, false);
    physics.set_input(inputs.frame_input());
    physics.run_frame();
    CHECK(physics.flippers()[0].angle == 9); // Three release updates: 6 -> 7 -> 8 -> 9.
    CHECK(physics.step_count() == 6U);

    inputs.set(left, PlayControl::left, true);
    epic::platform::reset_interactive_play(physics);
    inputs.clear();
    CHECK(physics.frame_count() == 0U && physics.step_count() == 0U);
    CHECK(physics.input().bits == 0 && inputs.frame_input().bits == 0);
    CHECK(physics.flippers()[0].angle == 9);
    CHECK(physics.plunger_charge() == 0U && physics.serve_delay() == physics.data().serve.delay);
    CHECK(physics.balls()[0].active == 1);
    for (std::size_t index = 1; index < physics.balls().size(); ++index) {
        CHECK(physics.balls()[index].active == 0);
    }
}

TEST_CASE("play accumulator is rational and caps catch-up to 100 ms") {
    FrameAccumulator accumulator;
    CHECK(accumulator.advance(16683350) == 0U);
    CHECK(accumulator.advance(1) == 1U);
    CHECK(accumulator.accumulator_ticks() == 2947U);
    CHECK_THROWS(accumulator.advance(-1));

    accumulator.reset();
    CHECK(accumulator.advance(1000000000) == 5U);
    CHECK(accumulator.accumulator_ticks() == 49700000000U);
    CHECK(accumulator.accumulator_ticks() <= accumulator.maximum_accumulator_ticks());
    CHECK(accumulator.advance(0) == 0U);

    accumulator.reset();
    CHECK(accumulator.advance(16683351) == 1U);
    CHECK(accumulator.accumulator_ticks() == 2947U);
    CHECK(accumulator.frame_ticks() == 50000000000U);
    CHECK(accumulator.maximum_accumulator_ticks() == 299700000000U);
}

TEST_CASE("play camera target clamps eases and supports manual override") {
    CHECK(epic::platform::play_camera_target(-100) == 0);
    CHECK(epic::platform::play_camera_target(120) == 0);
    CHECK(epic::platform::play_camera_target(121) == 1);
    CHECK(epic::platform::play_camera_target(279) == 159);
    CHECK(epic::platform::play_camera_target(280) == 160);
    CHECK(epic::platform::play_camera_target(1000) == 160);

    // The view follows the active ball nearest the flippers, whatever its slot.
    std::array<epic::game::BallState, 5> balls{};
    CHECK(!epic::platform::play_camera_ball_y(balls).has_value());
    balls[3] = epic::game::BallState{10, 90};
    CHECK(epic::platform::play_camera_ball_y(balls) == 90);
    balls[1] = epic::game::BallState{10, 300};
    balls[0] = epic::game::BallState{10, 200};
    CHECK(epic::platform::play_camera_ball_y(balls) == 300);
    balls[1].active = 0;
    CHECK(epic::platform::play_camera_ball_y(balls) == 200);

    PlayCamera camera;
    camera.follow(280);
    CHECK(camera.y() == 40);
    camera.follow(280);
    CHECK(camera.y() == 70);
    camera.move_manual(1000);
    CHECK(camera.y() == 160 && !camera.following());
    camera.follow(0);
    CHECK(camera.y() == 160);
    camera.move_manual(-1000);
    CHECK(camera.y() == 0);
    camera.reset();
    CHECK(camera.y() == 0 && camera.following());
    camera.follow(121);
    CHECK(camera.y() == 1); // Minimum one-pixel easing step cannot stall.
    camera.follow(121);
    CHECK(camera.y() == 1);
}

TEST_CASE("game options select only the tables with rules and allow scenario-driven headless frames") {
    const auto game = parse_arguments({"--data", "data", "--table", "1", "--game"});
    CHECK(game.game && !game.play && !game.viewer && game.table == 1);
    CHECK(game.presentation_enabled);
    const auto m3a = parse_arguments(
        {"--data", "data", "--table", "1", "--game", "--no-presentation"});
    CHECK(m3a.game && !m3a.presentation_enabled);
    CHECK_THROWS(parse_arguments(
        {"--data", "data", "--table", "1", "--play", "--no-presentation"}));
    CHECK_THROWS(parse_arguments(
        {"--data", "data", "--table", "1", "--game", "--no-presentation", "--no-presentation"}));
    for (int table = 1; table <= 13; ++table) {
        const auto number = std::to_string(table);
        if (epic::game::game_rules_available(table)) {
            CHECK(parse_arguments({"--data", "data", "--table", number, "--game"}).table == table);
        } else {
            CHECK_THROWS(parse_arguments({"--data", "data", "--table", number, "--game"}));
        }
    }
    CHECK_THROWS(parse_arguments({"--data", "data", "--table", "2", "--game", "--legacy-dmd"}));
    CHECK_THROWS(parse_arguments({"--data", "data", "--table", "2", "--game", "--legacy-ball-cycle"}));
    CHECK_THROWS(parse_arguments({"--data", "data", "--table", "2", "--game", "--no-presentation"}));
    CHECK_THROWS(parse_arguments({"--data", "data", "--table", "2", "--game", "--flipper-lane-rotation"}));
    CHECK_THROWS(parse_arguments({"--data", "data", "--table", "1", "--play", "--game"}));
    CHECK_THROWS(parse_arguments({"--data", "data", "--table", "1", "--game", "--frames", "1"}));
    CHECK_THROWS(parse_arguments({"--data", "data", "--table", "1", "--game", "--headless"}));

    const auto scripted = parse_arguments(
        {"--data", "data", "--table", "1", "--game", "--scenario", "scenario.json",
         "--trace", "out.jsonl", "--snapshot", "out.bmp"});
    CHECK(scripted.game && !scripted.headless && !scripted.frames_explicit);
    CHECK(scripted.scenario == "scenario.json" && scripted.trace == "out.jsonl");
    const auto explicit_frames = parse_arguments(
        {"--data", "data", "--table", "1", "--game", "--headless", "--frames", "0"});
    CHECK(explicit_frames.game && explicit_frames.headless && explicit_frames.frames == 0U);
    const auto smoke = parse_arguments(
        {"--data", "data", "--table", "1", "--game", "--smoke-test", "--frames", "2"});
    CHECK(smoke.game && smoke.smoke_test && smoke.frames == 2U);

    const auto play = parse_arguments({"--data", "data", "--table", "2", "--play"});
    CHECK(play.play && !play.game); // Existing --play remains physics-only.
}

TEST_CASE("game score uses EP1 big digits leading blanks and leaves physics frames untouched") {
    epic::engine::SpriteSet assets;
    for (std::size_t index = 0; index < 11; ++index) {
        epic::engine::Sprite sprite;
        sprite.name = index < 10 ? "digit_" + std::to_string(index) : "digit_blank";
        sprite.kind = epic::engine::SpriteKind::digit;
        sprite.width = 12;
        sprite.height = 17;
        sprite.pixels.assign(12U * 17U, index < 10 ? static_cast<std::uint8_t>(index + 1U) : 0);
        assets.sprites.push_back(std::move(sprite));
    }

    ClassicPhysics physics(minimal_physics_data());
    FixedScoreRules rules(12345);
    physics.attach_rules(&rules);
    epic::platform::IndexedFrame frame{320, 400,
                                       std::vector<std::uint8_t>(320U * 400U, 0), {}};
    epic::platform::draw_game_score(frame, assets, physics);
    const std::string_view score = "12345";
    for (std::size_t cell = 0; cell < 10; ++cell) {
        const int x = 196 + static_cast<int>(cell) * 12;
        if (cell < 5) {
            CHECK(frame.pixels[2U * 320U + x] == 0);
        } else {
            const auto digit = static_cast<std::uint8_t>(score[cell - 5] - '0' + 1);
            CHECK(frame.pixels[2U * 320U + x] == digit);
            CHECK(frame.pixels[18U * 320U + x + 11U] == digit);
        }
    }

    rules.set_score(0);
    epic::platform::draw_game_score(frame, assets, physics);
    for (std::size_t cell = 5; cell < 9; ++cell) {
        const int x = 196 + static_cast<int>(cell) * 12;
        CHECK(frame.pixels[2U * 320U + x] == 0); // Blank sprites erase old digits.
    }
    CHECK(frame.pixels[2U * 320U + 304U] == 1); // Zero is always drawn in the last cell.

    ClassicPhysics physics_only(minimal_physics_data());
    epic::platform::IndexedFrame untouched{320, 400,
                                           std::vector<std::uint8_t>(320U * 400U, 37), {}};
    const auto before = untouched.pixels;
    epic::platform::draw_game_score(untouched, epic::engine::SpriteSet{}, physics_only);
    CHECK(untouched.pixels == before);
}
