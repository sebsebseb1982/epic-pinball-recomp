// EP10, Pangaea.
#pragma once

#include "game/panel_rules.h"

#include <span>

namespace epic::game {

class Ep10Rules final : public PanelRules {
public:
    Ep10Rules(const engine::PhysicsData& data, const core::MzImage& executable);

    bool dispatch_sensor(SensorContext& ball) override;
    void kicker(ClassicPhysics& physics, std::size_t ball_index, std::uint8_t contact) override;
    void tilted_kicker() override;
    void frame_start(ClassicPhysics& physics) override;
    void frame_timers(ClassicPhysics& physics) override;
    void mode_timer(ClassicPhysics& physics) override;
    void slot_drained(ClassicPhysics& physics, std::size_t slot) override;
    void serve_drained(ClassicPhysics& physics) override;

protected:
    void memory_reset() override;
    bool shoot_again() override;
    void ball_ended(ClassicPhysics& physics) override;
    void ball_started(ClassicPhysics& physics) override;
    void left_lane(ClassicPhysics& physics) override;
    void flippers_pressed() override {} // No lane to turn.
    void before_scan(ClassicPhysics& physics) override;
    unsigned bonus_factor() const noexcept override;
    void own_bonus_line(std::uint16_t clock, std::uint16_t& due) override;

private:
    enum Mode : std::uint16_t { none, ice_age, stampede, earthquake };

    void start_mode(Mode mode, std::uint16_t seconds);
    void set_gate(ClassicPhysics& physics, bool closed);
    void animate();
    // During the multiball, most of what the balls hit pays this instead.
    bool multi_play();
    void next_age();
    void all_dinosaurs();
    void show_number(std::uint32_t value, std::uint16_t di);
    void targets(SensorContext& ball);
    bool bank_down(SensorContext& ball, std::uint32_t bank, std::uint8_t first_lamp, std::int16_t first_edge);
    void dinosaur_hole(SensorContext& ball);
    void cavern(SensorContext& ball);
    void cavern_visit(SensorContext& ball);
    void lock(SensorContext& ball);
    void release_balls(SensorContext& ball);
    void egg_hole(SensorContext& ball);
    void raise_jackpot();
    void ramp(SensorContext& ball);
    void left_ramp(SensorContext& ball);
    void trex_ramp(SensorContext& ball);
    void bullseye(SensorContext& ball);
    void volcano(SensorContext& ball);

    std::uint8_t picture_ = 0; // Of the moving animal, zero to twelve.
};

} // namespace epic::game
