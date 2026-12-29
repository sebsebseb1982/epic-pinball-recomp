#pragma once

#include "core/data_locator.h"
#include "engine/table_assets.h"
#include "game/classic_physics.h"
#include "game/scenario.h"
#include "platform/framebuffer.h"
#include "platform/game_presentation.h"
#include "platform/viewer_options.h"

#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>

namespace epic::platform {

// Exact rational 59.94 Hz scheduling when constructed with 2997/50.
// One tick is 1/(numerator*1e9) second, so an integer nanosecond adds exactly
// `numerator` ticks and one frame costs `denominator*1e9` ticks. Elapsed time
// is capped to 100 ms before being added; the stored accumulator is capped to
// the same 100 ms. At 59.94 Hz this permits at most five catch-up frames.
class FrameAccumulator {
public:
    static constexpr std::int64_t maximum_catch_up_nanoseconds = 100000000;

    explicit FrameAccumulator(std::uint32_t numerator = 2997, std::uint32_t denominator = 50);

    unsigned advance(std::int64_t elapsed_nanoseconds);
    void reset() noexcept { accumulator_ticks_ = 0; }

    std::uint64_t accumulator_ticks() const noexcept { return accumulator_ticks_; }
    std::uint64_t frame_ticks() const noexcept { return frame_ticks_; }
    std::uint64_t maximum_accumulator_ticks() const noexcept { return maximum_accumulator_ticks_; }

private:
    std::uint32_t numerator_;
    std::uint64_t frame_ticks_;
    std::uint64_t maximum_accumulator_ticks_;
    std::uint64_t accumulator_ticks_ = 0;
};

// EP1 cs:308D..30AE: the largest y among active slots, so the view stays with the
// ball nearest the flippers. Empty when no ball is active: the camera then rests.
std::optional<int> play_camera_ball_y(std::span<const game::BallState> balls) noexcept;
int play_camera_target(int ball_y) noexcept;

class PlayCamera {
public:
    // Follow targets clamp(ball_y-120, 0, 160). Once per simulated frame the
    // camera moves one quarter of the remaining distance (integer division),
    // with a minimum one-pixel step so it cannot stall short of its target.
    void follow(int ball_y) noexcept;
    void move_manual(int delta) noexcept;
    void reset() noexcept;

    int y() const noexcept { return y_; }
    bool following() const noexcept { return following_; }

private:
    int y_ = 0;
    bool following_ = true;
};

void reset_interactive_play(game::ClassicPhysics& physics);
void apply_play_scenario(game::ClassicPhysics& physics, const game::Scenario& scenario);
IndexedFrame make_play_frame(const engine::TableAssets& assets, const game::ClassicPhysics& physics);
// Draw the current score with EP1's existing 12x17 big-digit sprites. The
// overlay is used only with attached rules; physics-only frames are untouched.
void draw_game_score(IndexedFrame& frame, const engine::SpriteSet& sprites,
                     const game::ClassicPhysics& physics, int overlay_y = 2);
IndexedFrame make_play_selector_frame(const engine::TableAssets& ep1, const engine::TableAssets& ep2,
                                      const engine::TableAssets& ep13, int selected_table);
int cycle_play_selector_table(int selected_table, int direction) noexcept;

class PlaySession {
public:
    // strict_dmd is ignored without presentation. Both executables pass their ball
    // cycle and DMD choices explicitly; the defaults here are the legacy paths.
    // Options other than the defaults need the original ball cycle, else construction throws.
    PlaySession(const core::DataDirectory& data, int table, bool game = false,
                bool presentation_enabled = true, bool flipper_lane_rotation_enabled = false,
                bool original_ball_cycle = false, bool strict_dmd = false,
                const game::GameOptions& options = {});

    const engine::TableAssets& assets() const noexcept { return assets_; }
    int table() const noexcept { return assets_.table; }
    bool game() const noexcept { return game_; }
    bool presentation_enabled() const noexcept { return presentation_enabled_; }
    bool original_ball_cycle() const noexcept { return original_ball_cycle_; }
    game::ClassicPhysics& physics() noexcept { return physics_; }
    const game::ClassicPhysics& physics() const noexcept { return physics_; }
    game::RulesRuntime* rules() noexcept { return rules_.get(); }
    const game::RulesRuntime* rules() const noexcept { return rules_.get(); }

    void reset_interactive();
    IndexedFrame render(bool full, int camera_y) const;
    IndexedFrame selector() const { return selector(table()); }
    IndexedFrame selector(int selected_table) const;

private:
    core::DataDirectory data_;
    engine::TableAssets assets_;
    game::ClassicPhysics physics_;
    bool game_ = false;
    bool presentation_enabled_ = true;
    bool original_ball_cycle_ = false;
    std::unique_ptr<game::RulesRuntime> rules_;
    std::unique_ptr<GamePresentationRenderer> game_renderer_;
    mutable std::array<std::optional<engine::TableAssets>, 3> selector_assets_;
};

// Deterministic scripted mode. This function contains no SDL calls and is
// entered before any SdlDisplay/SDL_Init in the executable.
int run_play_headless(const ViewerOptions& options);

} // namespace epic::platform
