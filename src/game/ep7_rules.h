// EP7, Deep Sea.
#pragma once

#include "game/table_rules.h"

namespace epic::game {

class Ep7Rules final : public TableRules {
public:
    Ep7Rules(const engine::PhysicsData& data, const core::MzImage& executable);

    int always_fires_value() const noexcept override { return 0xdb; }
    bool dispatch_sensor(SensorContext& ball) override;
    void kicker(ClassicPhysics& physics, std::size_t ball_index, std::uint8_t contact) override;
    void frame_timers(ClassicPhysics& physics) override;
    void mode_timer(ClassicPhysics& physics) override;
    void slot_drained(ClassicPhysics& physics, std::size_t slot) override;

protected:
    void ball_ended(ClassicPhysics& physics) override;
    void tilt_penalty() override;
    bool shoot_again() override;
    void ball_started(ClassicPhysics& physics) override;
    void left_lane(ClassicPhysics& physics) override;
    void flippers_pressed() override;
    void message_accepted() override;

private:
    void start_next_mode();
    void start_mode(std::uint16_t mode, std::uint16_t seconds, std::uint16_t frames = 0) noexcept;
    void top_lane(SensorContext& ball);
    void target(SensorContext& ball);
    void upper_holes(SensorContext& ball);
    void quest_hole(SensorContext& ball);
    void eel_hole(SensorContext& ball);
    void reef(SensorContext& ball);
    void take_air(SensorContext& ball);
    void air_pocket(SensorContext& ball);
    void air_award();
    void bouncer(SensorContext& ball);
    void ramps(SensorContext& ball);
    void ramp_award(SensorContext& ball);
    void treasure_ramp();
    void side_lanes(SensorContext& ball);
    void jackpot();
    void check_goals();
    void show_number(std::uint32_t value, std::uint16_t routine, std::uint16_t di);
};

} // namespace epic::game
