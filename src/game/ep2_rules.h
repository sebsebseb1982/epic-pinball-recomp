// EP2, Pot of Gold.
#pragma once

#include "game/table_rules.h"

namespace epic::game {

class Ep2Rules final : public TableRules {
public:
    Ep2Rules(const engine::PhysicsData& data, const core::MzImage& executable);

    bool dispatch_sensor(SensorContext& ball) override;
    void kicker(ClassicPhysics& physics, std::size_t ball_index, std::uint8_t contact) override;
    void frame_start(ClassicPhysics& physics) override;
    void frame_timers(ClassicPhysics& physics) override;
    void frame_counters(ClassicPhysics& physics) override;
    void mode_timer(ClassicPhysics& physics) override;

protected:
    void ball_ended(ClassicPhysics& physics) override;
    void tilt_penalty() override;
    bool shoot_again() override;
    void ball_started(ClassicPhysics& physics) override;
    void flippers_pressed() override;
    void before_scan(ClassicPhysics& physics) override;

private:
    void sky_ramp(SensorContext& ball);
    void upper_holes(SensorContext& ball); // B1: lanes, treasure hole and cave.
    void top_lane(SensorContext& ball);
    void treasure_hole(SensorContext& ball);
    void treasure_award();
    void random_award();
    void cave(SensorContext& ball);
    bool lock_ball(SensorContext& ball);
    void bullseyes(SensorContext& ball);
    void green_bullseye(SensorContext& ball);
    void leprechaun(SensorContext& ball, std::uint8_t which);
    void rainbow_lane(SensorContext& ball, std::uint8_t side);
    void ramp_exits(SensorContext& ball);
    void drop_target(SensorContext& ball, std::uint8_t row);
    void outlanes(SensorContext& ball);
    void color_mode(SensorContext& ball);
    void ready_for_next_color();
    void light_lock();
    void grow_jackpot(std::uint32_t points) noexcept;
    void show_jackpot();
    void show_lanes();
    void turn_spinner();
    void spinner_award();

    std::uint8_t spinner_frame_ = 0; // cs:A3F9 and cs:A3FB.
    bool spinner_second_half_ = false;
};

} // namespace epic::game
