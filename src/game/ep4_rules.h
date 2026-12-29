// EP4, Crash and Burn.
#pragma once

#include "game/table_rules.h"

namespace epic::game {

class Ep4Rules final : public TableRules {
public:
    Ep4Rules(const engine::PhysicsData& data, const core::MzImage& executable);

    int always_fires_value() const noexcept override { return 0xc8; }
    bool dispatch_sensor(SensorContext& ball) override;
    void kicker(ClassicPhysics& physics, std::size_t ball_index, std::uint8_t contact) override;
    void frame_counters(ClassicPhysics& physics) override;
    void mode_timer(ClassicPhysics& physics) override;
    void slot_drained(ClassicPhysics& physics, std::size_t slot) override;

protected:
    void ball_ended(ClassicPhysics& physics) override;
    void tilt_penalty() override;
    bool shoot_again() override;
    void ball_started(ClassicPhysics& physics) override;
    void left_lane(ClassicPhysics& physics) override;

private:
    void ramp_entrance(SensorContext& ball);
    void light(SensorContext& ball);
    void upper_holes(SensorContext& ball);
    void finish_line();
    void place_in_race();
    void side_holes(SensorContext& ball);
    void pit_stop();
    bool curves(SensorContext& ball); // True when the ball was taken away.
    void blowout_hole(SensorContext& ball);
    void green_light(SensorContext& ball);
    void straights(SensorContext& ball);
    void race_track(SensorContext& ball);
    void check_goals();
    void show_award(std::uint32_t value, std::size_t blanks, std::uint16_t routine, std::uint16_t di);
};

} // namespace epic::game
