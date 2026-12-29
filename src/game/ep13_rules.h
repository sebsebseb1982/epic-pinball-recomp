// EP13, African Safari.
#pragma once

#include "game/bumper_value_rules.h"

namespace epic::game {

class Ep13Rules final : public BumperValueRules {
public:
    Ep13Rules(const engine::PhysicsData& data, const core::MzImage& executable);

    void frame_counters(ClassicPhysics& physics) override;

protected:
    bool own_sensor(SensorContext& ball) override;
    void bumper_hit() override;
    void lanes_done(bool multiplier_grew) override;
    void ramp_side() override;
    void left_lane(ClassicPhysics& physics) override;

private:
    void base_camp_sign(SensorContext& ball);
    void zebra_target(SensorContext& ball);
    void base_camp_hole(SensorContext& ball);
    void lion_hole(SensorContext& ball);
    void zebra_ramp(SensorContext& ball);
    void water_hole(SensorContext& ball);
};

} // namespace epic::game
