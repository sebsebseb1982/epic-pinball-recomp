// EP6, Jungle Pinball.
#pragma once

#include "game/table_rules.h"

namespace epic::game {

class Ep6Rules final : public TableRules {
public:
    Ep6Rules(const engine::PhysicsData& data, const core::MzImage& executable);

    int always_fires_value() const noexcept override { return -1; }
    bool dispatch_sensor(SensorContext& ball) override;
    void kicker(ClassicPhysics& physics, std::size_t ball_index, std::uint8_t contact) override;
    void frame_counters(ClassicPhysics& physics) override;
    void mode_timer(ClassicPhysics& physics) override;
    bool moves_view(ClassicPhysics& physics) override;
    void serve_drained(ClassicPhysics& physics) override;
    void serve_delay(ClassicPhysics& physics, std::uint8_t remaining) override;

protected:
    void ball_ended(ClassicPhysics& physics) override { static_cast<void>(physics); }
    void ball_started(ClassicPhysics& physics) override { static_cast<void>(physics); }
    void left_lane(ClassicPhysics& physics) override;
    void flippers_pressed() override;
    void before_scan(ClassicPhysics& physics) override;
    void message_called() override;
    void more_bonus() override;
    void ball_end(ClassicPhysics& physics) override;

private:
    void ready(ClassicPhysics& physics);
    void lane_exit(ClassicPhysics& physics, bool closed);
    void show_hunt(std::uint16_t total);
    void hunt();
    void treasure_trove();
    void picture(std::uint16_t number);
    void pulse_colors();
    void serpent_colors(bool grey);
    void vines(SensorContext& ball, bool left);
    void left_award();
    void right_award();
    void apples(unsigned count);
    void jackpot_ready();
    void plain_vines(SensorContext& ball);
    void lane(SensorContext& ball);
    void level_down(SensorContext& ball);
    void targets(SensorContext& ball);
    void sword_targets(SensorContext& ball);
    void blade_targets(SensorContext& ball);
    void blade_hole(SensorContext& ball);
    void sword_hole(SensorContext& ball);
    void well(SensorContext& ball);
    void spell();
    void serpent(SensorContext& ball);
    void leave_hole(SensorContext& ball);
};

} // namespace epic::game
