// What EP12 and EP13 have in common: bumpers whose value grows, a path taken both ways, a ramp
// that pays millions, a hole that locks three balls, and the jackpot that follows.
#pragma once

#include "game/panel_rules.h"

#include <array>
#include <span>

namespace epic::game {

struct BumperValueLayout : PanelLayout {
    std::uint16_t bumper_value = 0;
    std::uint16_t bumper_value_shown = 0;
    MessageAt bumper_text;

    // Its two ends, whose clocks each wait for the other one.
    std::uint8_t path_in_color = 0; // The other end is the next one.
    std::uint16_t path_in = 0;
    std::uint16_t path_out = 0;
    std::uint16_t path_text = 0;
    std::uint16_t path_count = 0;

    std::uint16_t ramp_timer = 0; // For the superball or the water hole.
    std::uint16_t ramp_frames = 0;
    std::span<const std::uint8_t> ramp_lamps;
    std::uint16_t ramp_count = 0;
    std::uint16_t ramp_text = 0;
    std::uint16_t ramp_millions_text = 0;
    std::uint8_t ramp_color = 0;
    std::uint16_t millions_timer = 0; // Lamp 1.

    std::uint16_t jackpot_value = 0;
    std::uint16_t second_jackpot = 0;
    MessageAt jackpot_text;

    std::uint16_t heap_timer = 0; // Shared by two holes.
    std::uint16_t heap_level = 0;
    std::uint16_t heap_texts = 0;

    std::uint16_t lock_timer = 0;
    int lock_lamp = -1;
    std::uint16_t lock_lit = 0;   // Lamp 15.
    std::uint16_t lock_ready = 0; // Lamp 16.
    std::uint16_t locked = 0;
    std::uint16_t super_jackpot = 0;
    std::uint16_t super_text = 0;
    std::uint16_t locked_text = 0;
    std::uint16_t freed_text = 0;
    std::uint16_t release_text = 0;
    int release_lamp = -1;
    std::array<std::int16_t, 4> lock_exit{}; // Place and speed.
    std::array<std::int16_t, 3> release_rows{};

    std::uint16_t outlane_text = 0;
    std::uint16_t outlane_sound = 0;
    std::uint16_t multiplier_text = 0;
};

class BumperValueRules : public PanelRules {
public:
    bool dispatch_sensor(SensorContext& ball) override;
    void kicker(ClassicPhysics& physics, std::size_t ball_index, std::uint8_t contact) override;
    void frame_timers(ClassicPhysics& physics) override;

protected:
    BumperValueRules(const BumperValueLayout& layout, const engine::PhysicsData& data, const core::MzImage& executable);

    virtual bool own_sensor(SensorContext& ball) = 0; // False when the colour does nothing.
    virtual std::uint16_t level() const noexcept { return 1; } // Multiplies some awards.
    virtual void bumper_hit() {}
    virtual void ball_locked() {}
    virtual void lanes_done(bool multiplier_grew) = 0; // Makes the noise.
    virtual void ramp_side() {}

    bool shoot_again() override;
    unsigned bonus_factor() const noexcept override;

    void ramp(SensorContext& ball);
    void take_jackpot(SensorContext& ball);
    void give(std::uint32_t points, std::uint16_t times) noexcept; // Without showing the score.

    const BumperValueLayout& table_;

private:
    void path(SensorContext& ball, std::uint16_t mine, std::uint16_t other);
    void heap(SensorContext& ball);
    void lock(SensorContext& ball);
    void lock_visit();
    void release_balls(SensorContext& ball);
    void outlane(SensorContext& ball);
    void top_lane(SensorContext& ball);
};

} // namespace epic::game
