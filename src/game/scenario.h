#pragma once

#include "game/classic_physics.h"
#include "game/json.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string_view>
#include <vector>

namespace epic::game {

inline constexpr std::uint32_t maximum_scenario_frames = 1000000;

enum class DrainMode { continue_, stop };

struct RuleVariableOverride {
    std::uint16_t address = 0;
    std::uint16_t value = 0;
};

struct ScenarioPokes {
    std::optional<std::uint8_t> kicker_cooldown;
    std::optional<std::uint8_t> sensor_lockout;
    std::optional<std::uint8_t> sensor_cooldown;
    std::optional<std::int16_t> extra_gravity;
    std::optional<bool> tilted;
    std::vector<RuleVariableOverride> rule_variables;
};

struct Scenario {
    int table = 1;
    std::uint32_t frames = 0;
    bool frames_present = false;
    std::array<BallState, engine::physics_ball_slot_count> balls{};
    std::array<bool, engine::physics_ball_slot_count> ball_present{};
    std::vector<FrameInput> inputs;
    std::array<std::optional<std::int16_t>, 10> parameter_overrides{};
    std::optional<std::uint32_t> response_limit;
    DrainMode drain_mode = DrainMode::stop; // tools/emu/trace_schema.json default.
    bool serve_on_empty = true;
    ScenarioPokes pokes;

    FrameInput input(std::uint64_t frame) const noexcept {
        return frame < inputs.size() ? inputs[static_cast<std::size_t>(frame)] : FrameInput{};
    }
};

// Scenario limits are deliberately smaller than the general oracle JSON limits.
json::Limits scenario_json_limits() noexcept;
Scenario parse_scenario(std::string_view text);
Scenario parse_scenario_file(const std::filesystem::path& path);
void apply_scenario_pokes(ClassicPhysics& physics, const ScenarioPokes& pokes);

} // namespace epic::game
