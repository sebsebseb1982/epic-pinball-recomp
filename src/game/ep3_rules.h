// EP3, Excalibur.
#pragma once

#include "game/table_rules.h"

namespace epic::game {

class Ep3Rules final : public TableRules {
public:
    Ep3Rules(const engine::PhysicsData& data, const core::MzImage& executable);

    int always_fires_value() const noexcept override { return 0xfe; }
    bool dispatch_sensor(SensorContext& ball) override;
    void kicker(ClassicPhysics& physics, std::size_t ball_index, std::uint8_t contact) override;
    void frame_counters(ClassicPhysics& physics) override;
    void balls_touched() override { sound(12); }

protected:
    void ball_ended(ClassicPhysics& physics) override;
    void tilt_penalty() override;
    bool shoot_again() override;
    void ball_started(ClassicPhysics& physics) override;
    void left_lane(ClassicPhysics& physics) override;
    void flippers_pressed() override;
    void before_scan(ClassicPhysics& physics) override;
    void plain_bonus() override;

private:
    void top_lane(SensorContext& ball);
    void show_top_lanes();
    void side_lane(SensorContext& ball);
    void right_ramp(SensorContext& ball);
    void left_ramp(SensorContext& ball);
    void saucer(SensorContext& ball);
    void outlane(SensorContext& ball);
    void check_goals();
    void count_shot();
    void ramp_light(std::uint8_t& position, std::uint8_t first);
    void rest_color(std::uint8_t index);
    void spinner_award();

    std::uint8_t spinner_frame_ = 0;
    bool spinner_second_half_ = false;
};

} // namespace epic::game
