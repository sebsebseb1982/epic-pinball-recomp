// EP12, Toy Factory.
#pragma once

#include "game/bumper_value_rules.h"

namespace epic::game {

class Ep12Rules final : public BumperValueRules {
public:
    Ep12Rules(const engine::PhysicsData& data, const core::MzImage& executable);

    void frame_timers(ClassicPhysics& physics) override;

protected:
    bool own_sensor(SensorContext& ball) override;
    std::uint16_t level() const noexcept override;
    void ball_locked() override { raise_level(); }
    void lanes_done(bool multiplier_grew) override;
    void ramp_side() override { ramp_seen(2); }
    void left_lane(ClassicPhysics& physics) override;
    void bonus_over() override;
    void bonus_skipped() override;

private:
    void raise_level();
    void ramp_seen(std::uint8_t bit);
    void set_chests(ClassicPhysics& physics);
    void advance_factory();
    void target(SensorContext& ball, std::uint8_t which);
    void chest(SensorContext& ball, std::uint8_t which);
    void display_case(SensorContext& ball);
    void junk_hole(SensorContext& ball);
    void toy_hole(SensorContext& ball);
    void paint_shop(SensorContext& ball);
    void superball(SensorContext& ball);

    std::array<std::uint16_t, 4> chest_pixels_{};
};

} // namespace epic::game
