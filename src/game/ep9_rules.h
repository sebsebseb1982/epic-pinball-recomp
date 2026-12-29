// EP9, Cyborgirl.
#pragma once

#include "game/panel_rules.h"

namespace epic::game {

class Ep9Rules final : public PanelRules {
public:
    Ep9Rules(const engine::PhysicsData& data, const core::MzImage& executable);

    bool dispatch_sensor(SensorContext& ball) override;
    void kicker(ClassicPhysics& physics, std::size_t ball_index, std::uint8_t contact) override;
    void tilted_kicker() override;
    void frame_timers(ClassicPhysics& physics) override;
    void slot_drained(ClassicPhysics& physics, std::size_t slot) override;

protected:
    void play_began() override;
    bool shoot_again() override;
    void ball_ended(ClassicPhysics& physics) override;
    void ball_started(ClassicPhysics& physics) override;
    void left_lane(ClassicPhysics& physics) override;
    void flippers_pressed() override;
    void before_scan(ClassicPhysics& physics) override;
    unsigned bonus_factor() const noexcept override;
    void own_bonus_line(std::uint16_t clock, std::uint16_t& due) override;
    void bonus_over() override;

private:
    void set_gate(ClassicPhysics& physics, bool closed);
    void set_diverter(ClassicPhysics& physics, bool open);
    void set_ice(ClassicPhysics& physics, std::uint8_t pixel);
    void show_picture();
    void show_palette(std::uint32_t address, std::uint8_t colors);
    void table_palette();
    void implant_timers();
    void lit_implant(std::uint32_t side);
    void implant(SensorContext& ball, std::uint32_t side, std::uint32_t index);
    void implant_done(SensorContext& ball, std::uint32_t side);
    void top_lane(SensorContext& ball);
    void deck_switch(SensorContext& ball);
    void upper_pair(SensorContext& ball);
    void lower_pair(SensorContext& ball);
    void target_bank(SensorContext& ball, std::uint32_t target);
    void raise_multiplier();
    void kernel_panic();
    void deck_hole(SensorContext& ball);
    bool cpu_hole();
    bool tense_deck();
    void outlane(SensorContext& ball);
    void ice_breaker(SensorContext& ball);
};

} // namespace epic::game
