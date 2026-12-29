// What EP9 to EP13 share on top of TableRules: a 30-row dot panel that also holds the score,
// a bonus that scrolls by while the next ball already waits in its lane, and their own
// introduction and end of game. The addresses below are EP11's.
#pragma once

#include "game/panel_dmd.h"
#include "game/table_rules.h"

namespace epic::game {

struct PanelLayout : TableLayout {
    std::uint16_t font4_code = 0;
    std::uint16_t dot_color = 0;      // Of the next text.
    std::uint16_t marquee_frames = 0; // How long the lights of effect 7 last.
    std::uint16_t panel_age = 0;      // Zero while a message runs, then frames since the panel is back.
    std::uint8_t first_row = 0x10;
    std::uint8_t ground = 0;

    // The panel between two messages: ball and player, the score, the other players' scores.
    MessageAt ball_line;
    std::uint8_t ball_line_color = 0;
    std::uint16_t score_text = 0;
    std::uint16_t score_di = 0;
    std::uint8_t others_color = 0;
    std::uint16_t others_di = 0;
    std::uint16_t others_step = 0;

    std::uint8_t prompt_color = 0xff;
    MessageAt table_name;
    MessageAt pause;

    std::uint16_t bonus_running = 0;
    std::uint16_t bonus_clock = 0;
    std::uint16_t bonus_due = 0; // The clock's value that shows the next line.
    std::uint16_t bonus_line_di = 0;
    std::uint16_t no_bonus_clock = 0; // The only frame that shows it. Zero for all of them.
    std::uint16_t shoot_again_clock = 5; // Where the bonus starts then, after its title.
    bool two_digit_multiplier = false;
    std::uint16_t last_ball_over = 0;
    std::uint16_t grace = 0; // A ball lost before it ends is played again. Zero when absent.
    std::uint16_t grace_frames = 0;

    std::uint16_t final_name_ax = 0;
    std::uint16_t final_name_di = 0;
    std::uint16_t final_score_di = 0;
    std::uint8_t final_score_color = 0xff;

    // What most of these tables have. Zero when absent.
    std::uint16_t extra_balls = 0; // Of the multiball, still on the table (byte).
    std::uint16_t jackpot = 0;     // Lit with lamp 0 during the multiball.
    std::uint16_t extra_ball = 0;  // SHOOT AGAIN (byte).
    std::uint16_t lanes = 0;       // Four bytes, two while unlit; lamps 2 to 5.
    std::array<std::int16_t, 3> lane_edges{};
    std::uint16_t lane_sound = 0;
    std::uint16_t bumper_lamps = 0; // Three bytes, one-based, then their frames (+4).
};

// The values that never change from EP9 to EP13.
template <class Layout> constexpr Layout panel_layout(const int table, const char* const name) {
    Layout at;
    at.table = table;
    at.name = name;
    at.hint_limit = 32;
    at.hint_frames = 225;
    at.hint_ax = 0x000b;
    at.hint_di = 0x0280;
    at.hint_second_di = 0x1540;
    at.split_shown = 0x01a5;
    at.lowest_row_full = 273;
    at.tracking_keys_di = 0x1427;
    at.option_di = 0x0640;
    at.final_name_ax = 0x0101;
    at.final_name_di = 0x09a0;
    at.final_score_di = 0x0a90;
    at.score_di = 0x0447;
    at.others_di = 0x18f6;
    at.others_step = 0x006e;
    at.bonus_line_di = 0x0640;
    at.bonus_total_di = 0x0ac3;
    return at;
}

class PanelRules : public TableRules {
public:
    static constexpr std::uint16_t font4 = 0x4db5;

    void frame_start(ClassicPhysics& physics) override;
    void before_plunger(ClassicPhysics& physics) override;
    void plunger_released(ClassicPhysics& physics) override;
    void tilt_started() override;
    void paused_frame(ClassicPhysics& physics) override;
    void frame_keys(ClassicPhysics& physics, FramePoint point) override;
    void slot_drained(ClassicPhysics& physics, std::size_t slot) override;
    int always_fires_value() const noexcept override { return -1; }
    void tilted_kicker() override { b(0x0036) = 0; }

protected:
    // The layouts list their sweeps in this order.
    enum Sweep : std::size_t { up, up_slow, down, down_echo };

    PanelRules(const PanelLayout& layout, const engine::PhysicsData& data, const core::MzImage& executable);

    // What each table adds.
    virtual unsigned bonus_factor() const noexcept = 0;
    virtual unsigned bonus_factor_shown() const noexcept { return bonus_factor(); }
    virtual void bonus_over() {} // Its counters are zero again.
    virtual void bonus_skipped() {} // The next ball left before the end.
    // One more line after the counted ones, with its turn on the bonus clock.
    virtual void own_bonus_line(std::uint16_t clock, std::uint16_t& due) {
        static_cast<void>(clock);
        static_cast<void>(due);
    }

    static constexpr int no_lamp = -1;
    // Pieces of rules that come back from one table to the next.
    static void hold(SensorContext& ball) noexcept;
    static void send(SensorContext& ball, std::int16_t x, std::int16_t y, std::int16_t vx, std::int16_t vy) noexcept;
    // A hole keeps the ball 90 frames. The first call answers true once, when it is time to
    // give something; the second one true when the ball is out again.
    bool hole_gives(SensorContext& ball, std::uint16_t timer, int lit, bool to_lower_layer = true);
    bool hole_empties(SensorContext& ball, std::uint16_t timer);
    static void one_way_wall(SensorContext& ball) noexcept;       // One on each side of the table.
    static void climb(SensorContext& ball) noexcept;              // Onto a ramp,
    static void come_down(SensorContext& ball) noexcept;          // and off it.
    bool lane_completes(SensorContext& ball);                     // True when the four are lit.
    void flash_bumper(std::uint8_t bumper);
    void release_ball(ClassicPhysics& physics, std::size_t slot, std::int16_t x, std::int16_t y, std::int16_t vy);
    void echo_sweep(std::uint16_t rate, std::uint16_t sound, std::uint16_t echo) noexcept;
    bool count_down(std::uint16_t timer) noexcept;                // True when it reaches zero.

    void ball_ended(ClassicPhysics& physics) override;
    void tilt_penalty() override;
    void ball_started(ClassicPhysics& physics) override { static_cast<void>(physics); } // Or played again.
    void flippers_pressed() override;
    void before_scan(ClassicPhysics& physics) override;

    using TableRules::line;
    using TableRules::message;
    using TableRules::refresh_score;
    void message(std::uint16_t text, std::uint16_t ax, std::uint16_t di) override;
    // The same with the text in another colour, white again afterwards.
    void message(std::uint8_t color, std::uint16_t text, std::uint16_t ax, std::uint16_t di);
    void line(std::uint16_t text, std::uint16_t routine, std::uint16_t di) override;
    void refresh_score(std::uint32_t value) override;
    void redraw_panel(bool tilted) override;
    void start_ball(ClassicPhysics& physics) override;
    void ball_end(ClassicPhysics& physics) override;

    void memory_reset() override;
    void begin_play() override;
    void render_message(const ClassicPhysics& physics) override;
    void intro_frame(ClassicPhysics& physics) override;
    void publish_dmd() override;
    void dim_text() override;
    void hint_due() override { b(panel_.dot_color) = 0xff; }
    void open_pause() override;
    void close_question(const ClassicPhysics& physics, unsigned frame) override;
    void publish_view() override;
    void score_text(std::uint32_t value, std::uint8_t player); // In the layout's own buffer.

    const PanelLayout& panel_;

private:
    bool start_text(std::uint16_t text, std::uint16_t ax, std::uint16_t di);
    void append_text(std::uint16_t text, std::uint16_t routine, std::uint16_t di);
    void bonus_step();
    void end_bonus();
    void end_game();
    void show_final_score();

    PanelDmd dots_;
    PanelDmdData dots_data_;
    bool drawn_ = false;
    bool tilted_ = false;
    bool question_ = false; // The panel shows even when the player hid it.
    enum class End : std::uint8_t {
        none, over_held, over, over_key, scores, scores_key, scatter, fade,
    };
    End end_ = End::none;
    std::uint16_t end_frames_ = 0;
};

} // namespace epic::game
