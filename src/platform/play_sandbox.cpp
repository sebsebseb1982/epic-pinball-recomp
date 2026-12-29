#include "platform/play_sandbox.h"

#include "game/table_rules.h"

#include "audio/offline.h"
#include "engine/physics_data.h"
#include "game/ep1_rules.h"
#include "game/trace.h"
#include "platform/game_audio.h"
#include "platform/game_presentation.h"
#include "platform/viewer.h"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <memory>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace epic::platform {
namespace {

using epic::engine::TableAssets;
using epic::game::ClassicPhysics;

int checked_play_table(const int table) {
    if (table != 1 && table != 2 && table != 13) {
        throw std::invalid_argument(
            "--play supports EP1/EP2 and limited EP13; EP7 is headless-only and EP3..EP6/EP8..EP12 are data_only");
    }
    return table;
}

int checked_game_table(const int table) {
    check_game_table(table);
    return table;
}

const engine::Sprite& ball_template(const TableAssets& assets, const engine::PhysicsData& data) {
    const std::size_t offset = assets.executable.image_off(assets.executable.data_segment(),
                                                           data.ball.sprite_variable);
    const auto found = std::find_if(assets.sprites.sprites.begin(), assets.sprites.sprites.end(),
                                    [&](const engine::Sprite& sprite) {
                                        return sprite.kind == engine::SpriteKind::ball &&
                                               sprite.file_offset == offset && sprite.width == data.ball.width &&
                                               sprite.height == data.ball.height;
                                    });
    if (found == assets.sprites.sprites.end()) {
        throw std::runtime_error("Could not find the EP" + std::to_string(data.table) +
                                 " ball sprite for the WIP renderer");
    }
    return *found;
}

void clear_balls_and_serve(ClassicPhysics& physics) {
    for (std::size_t index = 0; index < physics.balls().size(); ++index) {
        physics.set_ball(index, game::BallState{});
    }
    physics.serve_ball();
}

void put_pixel(IndexedFrame& frame, const int x, const int y, const std::uint8_t color) {
    if (x >= 0 && y >= 0 && static_cast<std::uint32_t>(x) < frame.width &&
        static_cast<std::uint32_t>(y) < frame.height) {
        frame.pixels[static_cast<std::size_t>(y) * frame.width + static_cast<std::size_t>(x)] = color;
    }
}

void fill_rect(IndexedFrame& frame, const int x, const int y, const int width, const int height,
               const std::uint8_t color) {
    for (int row = 0; row < height; ++row) {
        for (int column = 0; column < width; ++column) {
            put_pixel(frame, x + column, y + row, color);
        }
    }
}

const engine::Font* selector_font(const TableAssets& assets) noexcept {
    for (const auto& font : assets.sprites.fonts) {
        if (font.kind == engine::FontKind::font8) {
            return &font;
        }
    }
    return nullptr;
}

void draw_selector_text(IndexedFrame& frame, const engine::Font* font, int x, const int y,
                        const std::string_view text, const std::uint8_t color, const unsigned scale = 1) {
    if (font == nullptr || scale == 0 || scale > maximum_output_scale) {
        return;
    }
    const std::uint64_t expected = static_cast<std::uint64_t>(font->glyph_count) * font->width * font->height;
    if (font->width == 0 || font->height == 0 || font->glyph_count == 0 || expected > maximum_frame_pixels ||
        font->pixels.size() != static_cast<std::size_t>(expected)) {
        throw std::invalid_argument("Invalid font geometry in play selector");
    }
    for (const unsigned char raw : text) {
        std::uint32_t glyph = static_cast<unsigned char>(std::toupper(raw));
        if (glyph < font->first_character || glyph >= font->first_character + font->glyph_count) {
            glyph = static_cast<std::uint32_t>('?');
        }
        if (glyph < font->first_character || glyph >= font->first_character + font->glyph_count) {
            glyph = font->first_character;
        }
        const std::uint32_t glyph_index = glyph - font->first_character;
        for (std::uint32_t row = 0; row < font->height; ++row) {
            for (std::uint32_t column = 0; column < font->width; ++column) {
                const std::size_t source =
                    (static_cast<std::size_t>(glyph_index) * font->height + row) * font->width + column;
                if (font->pixels[source] == 0) {
                    continue;
                }
                for (unsigned sy = 0; sy < scale; ++sy) {
                    for (unsigned sx = 0; sx < scale; ++sx) {
                        put_pixel(frame, x + static_cast<int>(column * scale + sx),
                                  y + static_cast<int>(row * scale + sy), color);
                    }
                }
            }
        }
        x += static_cast<int>(font->width * scale);
    }
}

} // namespace

int cycle_play_selector_table(const int selected_table, const int direction) noexcept {
    if (direction < 0) {
        if (selected_table == 1) return 13;
        if (selected_table == 2) return 1;
        if (selected_table == 13) return 2;
    } else {
        if (selected_table == 1) return 2;
        if (selected_table == 2) return 13;
        if (selected_table == 13) return 1;
    }
    return 1;
}

FrameAccumulator::FrameAccumulator(const std::uint32_t numerator, const std::uint32_t denominator)
    : numerator_(numerator), frame_ticks_(static_cast<std::uint64_t>(denominator) * 1000000000U),
      maximum_accumulator_ticks_(static_cast<std::uint64_t>(numerator) *
                                 static_cast<std::uint64_t>(maximum_catch_up_nanoseconds)) {
    if (numerator == 0 || denominator == 0 || numerator > 1000000U || denominator > 1000000U) {
        throw std::invalid_argument("Invalid rational frame rate for the play accumulator");
    }
}

unsigned FrameAccumulator::advance(const std::int64_t elapsed_nanoseconds) {
    if (elapsed_nanoseconds < 0) {
        throw std::invalid_argument("The play accumulator cannot advance by negative time");
    }
    const auto elapsed = static_cast<std::uint64_t>(elapsed_nanoseconds);
    const std::uint64_t capped = std::min(elapsed,
                                          static_cast<std::uint64_t>(maximum_catch_up_nanoseconds));
    const std::uint64_t added = capped * numerator_;
    accumulator_ticks_ = std::min(maximum_accumulator_ticks_, accumulator_ticks_ + added);

    unsigned frames = 0;
    while (accumulator_ticks_ >= frame_ticks_) {
        accumulator_ticks_ -= frame_ticks_;
        ++frames;
    }
    return frames;
}

std::optional<int> play_camera_ball_y(const std::span<const game::BallState> balls) noexcept {
    std::optional<int> lowest;
    for (const auto& ball : balls) {
        if (ball.active != 0) {
            lowest = std::max(lowest.value_or(ball.y), static_cast<int>(ball.y));
        }
    }
    return lowest;
}

int play_camera_target(const int ball_y) noexcept {
    const std::int64_t target = static_cast<std::int64_t>(ball_y) - 120;
    return static_cast<int>(std::clamp<std::int64_t>(target, 0, Viewer::maximum_camera_y));
}

void PlayCamera::follow(const int ball_y) noexcept {
    if (!following_) {
        return;
    }
    const int target = play_camera_target(ball_y);
    const int difference = target - y_;
    int step = difference / 4;
    if (step == 0 && difference != 0) {
        step = difference > 0 ? 1 : -1;
    }
    y_ = static_cast<int>(std::clamp<std::int64_t>(static_cast<std::int64_t>(y_) + step,
                                                   0, Viewer::maximum_camera_y));
}

void PlayCamera::move_manual(const int delta) noexcept {
    following_ = false;
    y_ = static_cast<int>(std::clamp<std::int64_t>(static_cast<std::int64_t>(y_) + delta,
                                                   0, Viewer::maximum_camera_y));
}

void PlayCamera::reset() noexcept {
    y_ = 0;
    following_ = true;
}

void reset_interactive_play(ClassicPhysics& physics) {
    physics.reset_to_rest();
    // reset_to_rest deliberately preserves the input in the M2a API. Interactive
    // reset instead clears it so a held key cannot survive R or a focus loss.
    physics.set_input(game::FrameInput{});
    if (physics.rules() != nullptr) {
        physics.set_max_response_iterations(ClassicPhysics::maximum_response_iterations);
        physics.rules()->new_game(physics);
        return;
    }
    physics.set_serve_on_empty(true);
    physics.set_max_response_iterations(ClassicPhysics::maximum_response_iterations);
    clear_balls_and_serve(physics);
}

void apply_play_scenario(ClassicPhysics& physics, const game::Scenario& scenario) {
    // Keep this sequence identical to tools/native/epic_physics.cpp. In
    // particular, scripted mode starts from power-on, not interactive rest.
    for (std::size_t index = 0; index < physics.balls().size(); ++index) {
        physics.set_ball(index, game::BallState{});
    }
    for (std::size_t index = 0; index < scenario.balls.size(); ++index) {
        if (scenario.ball_present[index]) {
            physics.set_ball(index, scenario.balls[index]);
        }
    }
    auto parameters = physics.parameters();
    for (std::size_t index = 0; index < parameters.size(); ++index) {
        if (scenario.parameter_overrides[index]) {
            parameters[index] = *scenario.parameter_overrides[index];
        }
    }
    physics.set_parameters(parameters);
    if (scenario.response_limit) {
        physics.set_max_response_iterations(*scenario.response_limit);
    }
    physics.set_serve_on_empty(scenario.serve_on_empty);
    game::apply_scenario_pokes(physics, scenario.pokes);
    if (physics.rules() != nullptr) {
        // The M3a runtime, not the physics sandbox's infinite serve, owns balls.
        physics.set_serve_on_empty(false);
    }
}

IndexedFrame make_play_frame(const TableAssets& assets, const ClassicPhysics& physics) {
    // WIP rendering deliberately visualizes the CURRENT collision buffer, with
    // existing flipper/ball sprites over it. It is not the complete VGA renderer.
    // This is also the M2a snapshot representation, required for byte parity.
    IndexedFrame frame{engine::physics_playfield_width, engine::physics_playfield_height,
                       physics.collision_buffer(), assets.palette.colors};
    validate_indexed_frame(frame);

    for (std::size_t group = 0; group < physics.flippers().size(); ++group) {
        const std::string prefix = "flipper" + std::to_string(group) +
                                   (physics.data().flipper_groups[group].left ? "L_" : "R_");
        std::vector<std::pair<int, const engine::Sprite*>> frames;
        for (const auto& sprite : assets.sprites.sprites) {
            if (sprite.kind != engine::SpriteKind::flipper ||
                !std::string_view(sprite.name).starts_with(prefix)) {
                continue;
            }
            const std::string_view suffix(std::string_view(sprite.name).substr(prefix.size()));
            int number = -1;
            const auto parsed = std::from_chars(suffix.data(), suffix.data() + suffix.size(), number);
            if (parsed.ec != std::errc{} || parsed.ptr != suffix.data() + suffix.size() || number < 0 ||
                number > 9) {
                throw std::runtime_error("Invalid flipper sprite frame name: " + sprite.name);
            }
            frames.emplace_back(number, &sprite);
        }
        if (frames.empty()) {
            throw std::runtime_error("Missing flipper sprites for play group " + std::to_string(group));
        }
        std::sort(frames.begin(), frames.end(), [](const auto& left, const auto& right) {
            return left.first < right.first;
        });
        for (std::size_t index = 0; index < frames.size(); ++index) {
            if (frames[index].first != static_cast<int>(index) ||
                (index != 0 && frames[index].first == frames[index - 1U].first)) {
                throw std::runtime_error("Flipper sprite frames are not contiguous and unique");
            }
        }
        const int selected = ClassicPhysics::sprite_frame(physics.flippers()[group].angle,
                                                          static_cast<int>(frames.size()));
        const auto& sprite = *frames[static_cast<std::size_t>(selected)].second;
        blit_sprite(frame, sprite, sprite.x, sprite.y);
    }

    auto ball = ball_template(assets, physics.data());
    for (std::size_t index = 0; index < physics.balls().size(); ++index) {
        if (physics.balls()[index].active != 1) {
            continue;
        }
        ball.pixels = physics.composited_ball_pixels(index);
        blit_sprite(frame, ball, physics.balls()[index].x, physics.balls()[index].y);
    }
    return frame;
}

void draw_game_score(IndexedFrame& frame, const engine::SpriteSet& sprites, const ClassicPhysics& physics,
                     const int overlay_y) {
    const auto* rules = physics.rules();
    if (rules == nullptr) {
        return;
    }
    validate_indexed_frame(frame);
    std::array<const engine::Sprite*, 11> digits{};
    for (std::size_t index = 0; index < digits.size(); ++index) {
        const std::string expected = index < 10 ? "digit_" + std::to_string(index) : "digit_blank";
        const auto matches = std::count_if(sprites.sprites.begin(), sprites.sprites.end(),
                                           [&](const engine::Sprite& sprite) {
                                               return sprite.kind == engine::SpriteKind::digit &&
                                                      sprite.name == expected;
                                           });
        if (matches != 1) {
            throw std::runtime_error("EP1 game score requires exactly one " + expected + " sprite");
        }
        const auto found = std::find_if(sprites.sprites.begin(), sprites.sprites.end(),
                                        [&](const engine::Sprite& sprite) {
                                            return sprite.kind == engine::SpriteKind::digit &&
                                                   sprite.name == expected;
                                        });
        if (found->width != 12 || (found->height != 17 && found->height != 14)) {
            throw std::runtime_error("Big-digit geometry must be 12x17 or 12x14: " + expected);
        }
        digits[index] = &*found;
    }

    // Static provenance: PinballRender TableExe/ClassicComposer, EP1 digitX0=
    // 0x4C, digitY=2, scoreFirstPos=10, ten cells, leading zeroes blank.
    std::string text = std::to_string(rules->score(rules->current_player()));
    if (text.size() > digits.size() - 1U) {
        text = text.substr(text.size() - (digits.size() - 1U));
    }
    const std::size_t cells = digits.size() - 1U;
    const std::size_t leading = cells - text.size();
    for (std::size_t cell = 0; cell < cells; ++cell) {
        std::size_t digit = 10;
        if (cell >= leading) {
            const char value = text[cell - leading];
            if (value < '0' || value > '9') {
                throw std::logic_error("Invalid decimal score digit");
            }
            digit = static_cast<std::size_t>(value - '0');
        }
        const std::size_t position = std::min<std::size_t>(10U + cell, 20U);
        blit_sprite(frame, *digits[digit], static_cast<int>(0x4cU + 12U * position), overlay_y);
    }
}

IndexedFrame make_play_selector_frame(const TableAssets& ep1, const TableAssets& ep2,
                                      const TableAssets& ep13, const int selected_table) {
    if (ep1.table != 1 || ep2.table != 2 || ep13.table != 13 ||
        (selected_table != 1 && selected_table != 2 && selected_table != 13)) {
        throw std::invalid_argument("Play selector requires EP1/EP2/EP13 assets and a matching selection");
    }
    const auto& selected_assets = selected_table == 1 ? ep1 : (selected_table == 2 ? ep2 : ep13);
    const IndexedFrame preview = make_preview_frame(selected_assets);
    if (preview.width > 320 || preview.height > 200) {
        throw std::invalid_argument("Play selector preview exceeds its bounded 320x200 panel");
    }
    IndexedFrame frame{640, 480,
                       std::vector<std::uint8_t>(static_cast<std::size_t>(640U * 480U)), preview.palette};
    const auto background = nearest_color(frame.palette, 12, 16, 24);
    const auto panel = nearest_color(frame.palette, 28, 36, 52);
    const auto text = nearest_color(frame.palette, 240, 240, 240);
    const auto muted = nearest_color(frame.palette, 160, 170, 180);
    const auto accent = nearest_color(frame.palette, 255, 210, 80);
    std::fill(frame.pixels.begin(), frame.pixels.end(), background);
    fill_rect(frame, 0, 0, 640, 32, panel);
    fill_rect(frame, 320, 40, 320, 300, panel);
    fill_rect(frame, 0, 448, 640, 32, panel);

    const auto* font = selector_font(selected_assets);
    draw_selector_text(frame, font, 12, 8, "PLAY SANDBOX - EP1/EP2/EP13 - NO TABLE RULES", accent);
    const std::array<int, 3> tables{1, 2, 13};
    const std::array<const TableAssets*, 3> assets{&ep1, &ep2, &ep13};
    const std::array<std::string_view, 3> labels{
        "EP1 - EP1_VALIDATED", "EP2 - SANDBOX_VALIDATED", "EP13 - LIMITED SANDBOX_VALIDATED"};
    const std::array<std::string_view, 3> scopes{
        "LEGACY BOUNDED SCENARIO SCOPE",
        "BOUNDED PHYSICS SUBSET ONLY / NOT COMPLETE",
        "GRAVITY/PLUNGER/DRAIN/OUTLINES ONLY"};
    for (std::size_t index = 0; index < tables.size(); ++index) {
        const int y = 40 + static_cast<int>(index) * 100;
        fill_rect(frame, 0, y, 320, 100, panel);
        if (tables[index] == selected_table) {
            fill_rect(frame, 0, y, 8, 100, accent);
        }
        draw_selector_text(frame, font, 16, y + 8, labels[index], text);
        const std::string name = "EP" + std::to_string(tables[index]) + " " + assets[index]->name;
        draw_selector_text(frame, font, 16, y + 30, std::string_view(name).substr(0, 37), muted);
        draw_selector_text(frame, font, 16, y + 54, scopes[index], muted);
        if (tables[index] == 13) {
            draw_selector_text(frame, font, 16, y + 76, "validated_table=13 / NO SENSORS OR RULES", accent);
        }
    }

    const int preview_x = 320 + (320 - static_cast<int>(preview.width)) / 2;
    const int preview_y = 80 + (200 - static_cast<int>(preview.height)) / 2;
    for (std::uint32_t row = 0; row < preview.height; ++row) {
        for (std::uint32_t column = 0; column < preview.width; ++column) {
            put_pixel(frame, preview_x + static_cast<int>(column), preview_y + static_cast<int>(row),
                      preview.pixels[static_cast<std::size_t>(row) * preview.width + column]);
        }
    }
    const std::string selected_label = "SELECTED EP" + std::to_string(selected_table) + " - " +
                                       selected_assets.name;
    draw_selector_text(frame, font, 328, 48, std::string_view(selected_label).substr(0, 38), text);
    draw_selector_text(frame, font, 12, 360, "ARROWS SELECT   ENTER/A OPEN OR RESUME   ESC/START QUIT", text);
    draw_selector_text(frame, font, 12, 384, "NO SENSORS OR TABLE RULES - NOT COMPLETE PLAYABLE GAMES", accent);
    draw_selector_text(frame, font, 12, 408, "EP7 HEADLESS ONLY; EP3-6/EP8-12 DATA_ONLY", muted);
    draw_selector_text(frame, font, 12, 432, "EP13: LIMITED SCOPE; UNREACHABLE GATES NOT VALIDATED", muted);
    return frame;
}

PlaySession::PlaySession(const core::DataDirectory& data, const int table, const bool game,
                         const bool presentation_enabled, const bool flipper_lane_rotation_enabled,
                         const bool original_ball_cycle, const bool strict_dmd,
                         const game::GameOptions& options)
    : data_(data),
      assets_(engine::load_table_assets(data_, game ? checked_game_table(table) : checked_play_table(table))),
      physics_(engine::load_physics_data(assets_),
               game && table != 1 ? game::ClassicPhysics::ExecutionScope::table_rules
                                  : game::ClassicPhysics::ExecutionScope::validated_table),
      game_(game),
      presentation_enabled_(presentation_enabled), original_ball_cycle_(original_ball_cycle) {
    if (game_) {
        if (assets_.table == 1) {
            auto rules = std::make_unique<game::Ep1RulesRuntime>(physics_.data(), assets_.executable,
                                                             presentation_enabled_, flipper_lane_rotation_enabled,
                                                             original_ball_cycle_,
                                                             strict_dmd && presentation_enabled_);
            rules->set_options(options);
            rules_ = std::move(rules);
        } else {
            auto rules = game::make_table_rules(physics_.data(), assets_.executable);
            rules->set_options(options);
            rules_ = std::move(rules);
        }
        physics_.attach_rules(rules_.get());
        if (presentation_enabled_) {
            game_renderer_ = std::make_unique<GamePresentationRenderer>(
                assets_.sprites, assets_.playfield.pixels, assets_.palette.colors, physics_);
        }
    }
}

void PlaySession::reset_interactive() {
    reset_interactive_play(physics_);
    if (game_renderer_) {
        game_renderer_->reset();
    }
}

IndexedFrame PlaySession::selector(const int selected_table) const {
    if (game_) {
        throw std::logic_error("--game has no table selector");
    }
    if (selected_table != 1 && selected_table != 2 && selected_table != 13) {
        throw std::invalid_argument("Play selector table must be 1, 2 or 13");
    }
    static constexpr std::array<int, 3> tables{1, 2, 13};
    for (std::size_t index = 0; index < selector_assets_.size(); ++index) {
        if (!selector_assets_[index]) {
            selector_assets_[index].emplace(engine::load_table_assets(data_, tables[index]));
        }
    }
    return make_play_selector_frame(*selector_assets_[0], *selector_assets_[1], *selector_assets_[2],
                                    selected_table);
}

IndexedFrame PlaySession::render(const bool full, const int camera_y) const {
    if (game_renderer_) {
        return game_renderer_->render(physics_, full, camera_y);
    }
    IndexedFrame frame = make_play_frame(assets_, physics_);
    if (!full) {
        frame = extract_camera(frame, Viewer::camera_height, camera_y);
    }
    if (game_) {
        // Keep score visible in both the full table and a moving camera view.
        draw_game_score(frame, assets_.sprites, physics_, 2);
    }
    return frame;
}

int run_play_headless(const ViewerOptions& options) {
    const bool scripted_game = options.game_scripted();
    if ((!options.play && !options.game) || (!options.headless && !scripted_game)) {
        throw std::invalid_argument("run_play_headless requires play --headless or scripted --game");
    }
    if (options.scale != 1) {
        throw std::invalid_argument("Play sandbox snapshots must remain unscaled for epic-physics parity");
    }
    ensure_play_outputs_outside_data(options);

    const core::DataDirectory data(options.data);
    std::unique_ptr<engine::SfxBank> wav_bank;
    std::unique_ptr<audio::PsmMusic> wav_music;
    core::ByteBuffer wav_music_bytes;
    bool wav_music_requested = false;
    std::vector<audio::TimedAudioCommand> wav_events;
    GameAudioStats wav_stats;
    if (!options.wav.empty()) {
        if (!options.audio_enabled) {
            throw std::invalid_argument("--wav cannot be combined with --mute/--no-audio");
        }
        // Loading and signed-sample conversion happen outside rendering and do
        // not touch the rules runtime or its pending diagnostic events.
        wav_bank = std::make_unique<engine::SfxBank>(
            data.read("SFX" + std::to_string(options.table) + ".PIN"));
        if (options.game && options.music_enabled) {
            // Read the module early so a missing file fails before any output,
            // but defer libopenmpt initialization until after simulation and
            // snapshot generation.  This keeps the new library completely out
            // of the game/trace path.  --play never takes this automatic path.
            wav_music_bytes = data.read("SONG" + std::to_string(options.table) + ".PSM");
            wav_music_requested = true;
        }
    }
    PlaySession session(data, options.table, options.game, options.presentation_enabled,
                        options.lane_rotation(), options.original_ball_cycle(), options.strict_dmd,
                        options.game_options());
    auto& physics = session.physics();
    if (options.game) {
        session.reset_interactive();
    }
    std::optional<game::Scenario> scenario;
    std::uint32_t frames_to_run = options.frames;
    if (!options.scenario.empty()) {
        scenario = game::parse_scenario_file(options.scenario);
        if (scenario->table != options.table) {
            throw std::invalid_argument("Scenario table and --table differ");
        }
        if (scenario->frames_present) {
            if (options.frames_explicit && scenario->frames != options.frames) {
                throw std::invalid_argument("Scenario frames and --frames differ");
            }
            if (options.game && !options.frames_explicit) {
                frames_to_run = scenario->frames;
            } else if (scenario->frames != options.frames) {
                throw std::invalid_argument("Scenario frames and --frames differ");
            }
        } else if (options.game && !options.frames_explicit) {
            throw std::invalid_argument("Game scenario must contain frames when --frames is omitted");
        }
        apply_play_scenario(physics, *scenario);
    } else if (!options.game) {
        clear_balls_and_serve(physics);
    }

    std::ofstream trace;
    if (!options.trace.empty()) {
        // Text mode intentionally matches epic-physics byte-for-byte on Windows.
        trace.open(options.trace, std::ios::out | std::ios::trunc);
        if (!trace) {
            throw std::runtime_error("Cannot open trace for writing: " + options.trace.string());
        }
    }

    std::uint64_t executed_frames = 0;
    std::uint64_t executed_steps = 0;
    for (std::uint32_t frame = 0; frame < frames_to_run; ++frame) {
        if (scenario && scenario->drain_mode == game::DrainMode::stop &&
            physics.balls()[0].y >= game::from_bits16(physics.data().drain_y)) {
            break;
        }
        physics.set_input(scenario ? scenario->input(frame) : game::FrameInput{});
        physics.run_frame([&](const std::uint64_t trace_frame, const unsigned step,
                              const game::StepReport& report) {
            if (trace.is_open()) {
                game::write_trace_record(trace, trace_frame, step, physics, report);
            }
            if (wav_bank) {
                wav_stats.add(submit_sound_plays(
                    report.sound_plays,
                    [&](const audio::AudioCommand& command) {
                        wav_events.push_back({trace_frame, command});
                        return true;
                    }));
            }
            ++executed_steps;
        });
        ++executed_frames;
    }
    if (trace.is_open()) {
        trace.close();
        if (!trace) {
            throw std::runtime_error("Failed to finish trace: " + options.trace.string());
        }
    }

    if (!options.snapshot.empty()) {
        const IndexedFrame frame = session.render(!options.window, 0);
        write_bmp(options.snapshot, to_abgr(frame));
    }

    if (wav_bank) {
        if (wav_music_requested) {
            // Creation, metadata/string ownership and subsequent destruction
            // are all on the control thread, after simulation and snapshots.
            audio::PsmMusicOptions music_options;
            music_options.sample_rate = 48000;
            music_options.block_frames = 1024;
            wav_music = std::make_unique<audio::PsmMusic>(
                std::span<const std::byte>(wav_music_bytes), music_options);
        }
        constexpr std::uint32_t output_rate = 48000;
        auto rendered = wav_music
                            ? audio::render_offline_with_music(
                                  *wav_bank, output_rate, audio::MixerOptions{},
                                  std::span<const audio::TimedAudioCommand>(wav_events),
                                  executed_frames, wav_music.get())
                            : audio::render_offline(
                                  *wav_bank, output_rate, audio::MixerOptions{},
                                  std::span<const audio::TimedAudioCommand>(wav_events),
                                  executed_frames);
        if (wav_music) {
            const auto& metadata = wav_music->metadata();
            std::cout << "music=" << ("SONG" + std::to_string(options.table) + ".PSM")
                      << " channels=" << metadata.channels << " orders=" << metadata.orders
                      << " subsongs=" << metadata.subsongs << " duration_seconds="
                      << metadata.duration_seconds << " repeat=-1 interpolation=0\n";
            // Offline rendering is finished; destruction is therefore after
            // the last read and remains on the control thread.
            wav_music->stop();
        }
        audio::write_wav(options.wav, rendered);
        wav_music.reset();
    }

    if (options.game) {
        if (options.table != 1) {
            std::cout << "EP" << options.table << " GAME/WIP - NOT COMPLETE; offline PSM only\n";
        } else if (options.presentation_enabled) {
            std::cout << "EP1 GAME M3B/M3C/M3D/M3E/M3F/M3H/M3I/M3J/M3K/WIP - partial sensors/ramps/score, handler lamps and "
                      << (options.strict_dmd ? "DMD messages; " : "static-only DMD messages; ")
                      << (options.original_ball_cycle() ? "original ball cycle and bonus"
                                                        : "simplified 3-ball loop without bonus")
                      << "; offline PSM only\n";
        } else {
            std::cout << "EP1 GAME M3A/WIP - partial sensors/ramps/score; simplified 3-ball loop; "
                         "NO full bonus, modes, lamps/messages; diagnostic SFX and offline PSM remain available\n";
        }
    } else if (physics.data().table == 1) {
        std::cout << "EP1 PHYSICS SANDBOX/WIP - NO RULES; not a playable game\n";
    } else if (physics.data().table == 2) {
        std::cout << "EP2 PHYSICS SANDBOX/WIP - sandbox_validated bounded physics only; "
                     "NO TABLE RULES; not complete or playable\n";
    } else if (physics.data().table == 13) {
        std::cout << "EP13 LIMITED PHYSICS SANDBOX/WIP - sandbox_validated validated_table=13; "
                     "gravity/plunger/collision/drain/two-row outlines only; sensors.lockout_per_ball, "
                     "table rules and unreachable gates NOT VALIDATED; not complete or playable\n";
    } else {
        throw std::logic_error("Play output has no reviewed label for this table");
    }
    std::cout << "frames=" << executed_frames << " steps=" << executed_steps
              << " divide_faults=" << physics.divide_faults()
              << " loop_guard_trips=" << physics.loop_guard_trips() << '\n';
    if (options.game) {
        const auto* rules = session.rules();
        std::cout << "score=" << rules->score(rules->current_player())
                  << " balls_remaining=" << static_cast<unsigned>(rules->balls_remaining())
                  << " game_over=" << (rules->game_over() ? "true" : "false")
                  << " score_refreshes=" << rules->score_refreshes()
                  << " sensor_candidates=" << physics.sensor_candidates_total()
                  << " sensor_dispatched=" << physics.sensor_dispatched_total()
                  << " sensor_handled=" << physics.sensor_handled_total() << '\n';
        if (const auto* presentation = rules->presentation(); presentation != nullptr) {
            std::cout << "presentation=lamp_draws_" << presentation->lamp_draws.size()
                      << " message_serial=" << presentation->message_serial
                      << " message_counter=" << presentation->message_counter
                      << " message_active=" << (presentation->message ? "true" : "false") << '\n';
        }
    }
    if (!options.trace.empty()) {
        std::cout << "trace=" << options.trace.string() << '\n';
    }
    if (!options.snapshot.empty()) {
        std::cout << "snapshot=" << options.snapshot.string() << '\n';
    }
    if (wav_bank) {
        std::cout << "wav=" << options.wav.string() << " sample_rate=48000 channels=2 pcm=16"
                  << " sample_frames=" << audio::game_frames_to_samples(executed_frames, 48000)
                  << " sounds=" << wav_stats.received << " submitted=" << wav_stats.submitted << '\n';
    }
    return 0;
}

} // namespace epic::platform
