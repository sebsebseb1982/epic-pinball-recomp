// EP11, Space Journey.
#pragma once

#include "game/panel_rules.h"

namespace epic::game {

class Ep11Rules final : public PanelRules {
public:
    Ep11Rules(const engine::PhysicsData& data, const core::MzImage& executable);

    bool dispatch_sensor(SensorContext& ball) override;
    void kicker(ClassicPhysics& physics, std::size_t ball_index, std::uint8_t contact) override;
    void frame_timers(ClassicPhysics& physics) override;

protected:
    bool shoot_again() override;
    void left_lane(ClassicPhysics& physics) override;
    unsigned bonus_factor() const noexcept override;
    unsigned bonus_factor_shown() const noexcept override;
    void bonus_over() override;

private:
    void set_gate(ClassicPhysics& physics);
    void release_balls(SensorContext& ball);
    void clear_targets();
    void abyss(SensorContext& ball);
    void galaxy_hole(SensorContext& ball);
    void gate_hole(SensorContext& ball);
    void gate_hole_visit(SensorContext& ball);
    void asteroid_ramp(SensorContext& ball);
    void reach_planet(SensorContext& ball);
    void take_jackpot(SensorContext& ball);
    void hyperspace(SensorContext& ball);
    void flyby(SensorContext& ball);
    void target(SensorContext& ball, std::uint8_t which);
    void outlane(SensorContext& ball);
    void top_lane(SensorContext& ball);

    std::array<std::uint16_t, 22> gate_pixels_{};
};

} // namespace epic::game
