// EP5, Magic.
#pragma once

#include "game/table_rules.h"

namespace epic::game {

class Ep5Rules final : public TableRules {
public:
    Ep5Rules(const engine::PhysicsData& data, const core::MzImage& executable);

    int always_fires_value() const noexcept override { return -1; }
    bool dispatch_sensor(SensorContext& ball) override;
    void kicker(ClassicPhysics& physics, std::size_t ball_index, std::uint8_t contact) override;
    void tilted_kicker() override { sound(0); } // cs:1424, after the call.
    void serve_delay(ClassicPhysics& physics, std::uint8_t remaining) override;

protected:
    void ball_ended(ClassicPhysics& physics) override { static_cast<void>(physics); }
    void ball_started(ClassicPhysics& physics) override { static_cast<void>(physics); }
    void play_began() override { next_target_value(); }
    void ball_end(ClassicPhysics& physics) override;

private:
    void add_low(std::uint16_t points) noexcept;
    void next_target_value();
    void show_target_value();
    void saucer(SensorContext& ball);
    void top_lane(SensorContext& ball);
    void loop(SensorContext& ball);
};

} // namespace epic::game
