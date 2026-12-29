// EP8, Enigma. No launch lane: a ball appears when the player lets the key go.
#pragma once

#include "game/table_rules.h"

namespace epic::game {

class Ep8Rules final : public TableRules {
public:
    Ep8Rules(const engine::PhysicsData& data, const core::MzImage& executable);

    int always_fires_value() const noexcept override { return -1; }
    bool dispatch_sensor(SensorContext& ball) override;
    void kicker(ClassicPhysics& physics, std::size_t ball_index, std::uint8_t contact) override;
    void frame_timers(ClassicPhysics& physics) override;
    void mode_timer(ClassicPhysics& physics) override;
    void before_gravity(ClassicPhysics& physics) override;
    void slot_drained(ClassicPhysics& physics, std::size_t slot) override;
    void serve_delay(ClassicPhysics& physics, std::uint8_t remaining) override;

protected:
    void ball_ended(ClassicPhysics& physics) override { static_cast<void>(physics); }
    void ball_started(ClassicPhysics& physics) override { static_cast<void>(physics); }
    void left_lane(ClassicPhysics& physics) override;
    void ball_end(ClassicPhysics& physics) override;
    void screen_refreshed() override;
    void palette_raised(std::uint8_t pass) override;
    void palette_dimmed() override;

private:
    void memory_reset() override;
    void show_ring();
    struct LampChange {
        std::uint8_t slot;
        std::uint8_t state;
    };
    using LampChanges = std::initializer_list<LampChange>;
    void set_lamps(LampChanges changes);
    void load_ring();
    void repel(ClassicPhysics& physics);
    void travel(ClassicPhysics& physics);
    void draw_targets(ClassicPhysics& physics);
    void tubes(bool open) noexcept;
    void target_bank(std::uint8_t target);
    void path(SensorContext& ball);
    void first_level(SensorContext& ball);
    void third_level(SensorContext& ball);
    void fourth_level(SensorContext& ball);
    void fifth_level(SensorContext& ball);
    void ramp(SensorContext& ball);
    void mine(SensorContext& ball);
    void lollipop(SensorContext& ball);
    void second_gem(SensorContext& ball);
    void spiked_pit(SensorContext& ball);
    void spring(SensorContext& ball);
    void hands(SensorContext& ball);
    void enigma(SensorContext& ball);
    void gem(SensorContext& ball, std::uint8_t bit, std::uint8_t slot);
};

} // namespace epic::game
