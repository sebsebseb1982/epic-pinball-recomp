#include "game/ep6_rules.h"

#include "game/classic_physics.h"

#include <algorithm>

namespace epic::game {
namespace {

// Per-game bonus counters, cleared when the next ball leaves the lane.
constexpr std::uint16_t words_spelled = 0x5742; // Also multiplies the value of the next word.
constexpr std::uint16_t serpents = 0x5744;
constexpr std::uint16_t sword_holes = 0x5746;
constexpr std::uint16_t blade_holes = 0x5748;
constexpr std::uint16_t trove_total = 0x5782;
constexpr std::uint16_t hunt_total = 0x5786;

constexpr std::array<BonusLine, 3> bonus_lines{{
    {sword_holes, 250000, 0x56ec, 0x5704, 0x4b0a},
    {blade_holes, 250000, 0x5707, 0x571f, 0x5f0a},
    {serpents, 60000, 0x5722, 0x573a, 0x730a},
}};

enum Sweep : std::size_t { up, down };

constexpr TableLayout ep6_layout = [] {
    TableLayout at;
    at.table = 6;
    at.name = "EP6";
    at.ds_size = 27776;
    at.lamp_order_code = 0x4416;
    at.font_segment_code = 0x4e7c;
    at.font8_code = 0x4ea6;
    at.font5_code = 0x4f1c;
    at.effect = 0x074c;
    at.scratch = 0x0752;
    at.velocity = 0x46a4;
    at.wave = 0x475a;
    at.shake = 0x470a;
    at.sway = 0x47c0;
    at.palette = 0x4928;
    at.score = 0x5973;
    at.player_block = 0x5972;
    at.player_block_size = 136;
    at.player_block_pointers = 0x59fb;
    at.player = 0x5c31;
    at.ball = 0x5c30;
    at.balls = 0x56e5;
    at.last_player = 0x0316;
    at.scores_clock = 0x0307;
    at.between_balls = 0x4924;
    at.ball_start_score = 0x001c;
    at.score_dirty = 0x00dd;
    at.lamps = 0x5977;
    at.attract_lamps = 0x591d;
    at.flash_slot = 0x5c33;
    at.queue = 0x0012;
    at.rate = 0x02f9;
    at.now = 0x02fc;
    at.now_drops_queue = false;
    at.sweeps[up] = {0x02fb, 7, 1, 2000, 20000, 0x02fe, 0x0300, true};
    at.sweeps[down] = {0x0302, 15, 1, -1000, 8000, 0x0303, 0x0305, true};
    at.hint = 0x03ee;
    at.hint_limit = 32;
    at.mode = 0x5780;
    at.mode_seconds = 0x5778;
    at.scroll = 0x6995;
    at.view_speed = 0x5764;
    at.manual_scroll = 0x5774;
    at.lowest_row = 0x0016;
    at.number = 0x5766;
    at.bonus_total = 0x577c;
    at.bonus_multiplier = 0x59f2;
    at.prompt = {0x004a, 6, 0x7d00};
    at.prompt_counter = 1;
    at.try_again = {0x0022, 0x0108, 0x7d00};
    at.shoot_again = {0x02a1, 0, 0xe154};
    at.press_enter = {0x02e1, 0, 0xf564};
    at.game_over = {0x0701, 0x0105, 0x7080};
    at.tilt = {0x034f, 0x0102, 0xc800};
    at.quit = {0x0391, 0x0103, 0xc800};
    at.tracking = {0x039d, 0x0100, 0xc800};
    at.tracking_keys = 0x03b1;
    at.music_on = 0x0724;
    at.music_off = 0x072d;
    at.no_music = 0x0737;
    at.sound_on = 0x070b;
    at.sound_off = 0x0717;
    at.scores_title = 0x06d4;
    at.player_names = {0x06db, 0x06e4, 0x06ed, 0x06f6};
    at.score_di = 0x5e54;
    at.go_player = 0x02ed;
    at.go_player_digit = 0x02f7;
    at.go_player_di = 0xdb1c;
    at.large_score_di = 0x5b9e;
    at.demo_text = {0x6bb8, 0x0100, 0xe100};
    at.demo_holds_plunger = true;
    at.demo_hides_messages = true;
    at.panel_ball = 0x031d;
    at.panel_ball_digit = 0x0323;
    at.panel_player = 0x0327;
    at.panel_player_digit = 0x032f;
    at.bonus_title = {0x0317, 0x0064, 0x257a};
    at.no_bonus = {0x030d, 0x0100, 0x7076};
    at.multiplier_line = {0x03c8, 0, 0xcff0};
    at.multiplier_digit = 0x03cf;
    at.bonus_total_di = 0xe3ca;
    at.bonus_lines = bonus_lines;
    return at;
}();

// Per player.
constexpr std::uint16_t serpent_award = 0x59cf;  // One beehive, two jellyfish.
constexpr std::uint16_t sword_lit = 0x59d0;
constexpr std::uint16_t letters = 0x59d1;        // FROG up to four, then ANT.
constexpr std::uint16_t left_lit = 0x59d3;
constexpr std::uint16_t right_lit = 0x59d4;
constexpr std::uint16_t right_step = 0x59d5;
constexpr std::uint16_t left_step = 0x59d7;
constexpr std::uint16_t blade_lit = 0x59d9;
constexpr std::uint16_t blade_bank = 0x59da;     // Two.
constexpr std::uint16_t sword_bank = 0x59e0;     // Three.
constexpr std::uint16_t apple_bank = 0x59e6;     // Four.
constexpr std::uint16_t blade_banks = 0x59ec;
constexpr std::uint16_t sword_banks = 0x59ee;
constexpr std::uint16_t apple_count = 0x59f0;    // Ten light the jackpot.
constexpr std::uint16_t multiplier = 0x59f2;     // It lasts the whole game.
constexpr std::uint16_t jackpot_lit = 0x59f4;
constexpr std::uint16_t jackpot = 0x59f6;

// Per game.
constexpr std::uint16_t blade_timer = 0x4925;    // Frames left in the hole.
constexpr std::uint16_t sword_timer = 0x4926;
constexpr std::uint16_t well_timer = 0x4927;
constexpr std::uint16_t color_order = 0x56ea;    // Four: the serpent's greys; one: back again.
constexpr std::uint16_t bonus_doubled = 0x56eb;
constexpr std::uint16_t bumpers_hit = 0x573d;
constexpr std::uint16_t lanes = 0x574c;          // Four.
constexpr std::uint16_t turning_apple = 0x5750;
constexpr std::uint16_t targets_in_order = 0x5752;
constexpr std::uint16_t jellyfish_hits = 0x5754;
constexpr std::uint16_t adventure_step = 0x5756;
constexpr std::uint16_t shoot_again_lit = 0x5777;
constexpr std::uint16_t color_clock = 0x5c27;
constexpr std::uint16_t ring_blue = 0x5c28;
constexpr std::uint16_t ring_blue_limit = 0x5c29;
constexpr std::uint16_t ring_start = 0x5c2a;
constexpr std::uint16_t ring_step = 0x5c2b;
constexpr std::uint16_t left_pulse = 0x5c2c;     // The red of the left ramp's arrow, 100 when still.
constexpr std::uint16_t right_pulse = 0x5c2d;    // The green of the other one.
constexpr std::uint16_t left_direction = 0x5c2e; // Three up, one down.
constexpr std::uint16_t right_direction = 0x5c2f;
constexpr std::uint16_t exit_closed = 0x6bcb;
constexpr std::uint16_t exit_pixels = 0x6bcc;    // Their number, then where they are.
constexpr std::uint16_t still = 100;

// Timed modes.
constexpr std::uint16_t jill_adventure = 1;
constexpr std::uint16_t jungle_hunt = 2;
constexpr std::uint16_t treasure_hunt = 3;
constexpr std::uint16_t beehive = 4;
constexpr std::uint16_t jellyfish = 5;

constexpr std::uint8_t blade_lamp = 4;
constexpr std::uint8_t sword_lamp = 5;
constexpr std::uint8_t serpent_lamp = 6;
constexpr std::uint8_t beehive_lamp = 18;
constexpr std::uint8_t jellyfish_lamp = 19;
constexpr std::uint8_t first_letter_lamp = 20;
constexpr std::uint8_t shoot_again_lamp = 29;
constexpr std::uint8_t first_apple_lamp = 30;
constexpr std::uint8_t exit_lamp = 48;
constexpr std::uint8_t hole_lamp = 52;

// Pictures of the wooden sign, from one: what the left ramp gives, what the right one gives.
constexpr std::uint16_t jackpot_picture = 14;
constexpr std::uint16_t blank_picture = 15;

constexpr std::uint16_t text_row = 0x0c80;

void hold(SensorContext& ball) noexcept {
    ball.writeback = 1;
    ball.vx = 0;
    ball.vy = 0;
}

} // namespace

Ep6Rules::Ep6Rules(const engine::PhysicsData& data, const core::MzImage& executable)
    : TableRules(ep6_layout, data, executable) {}

// cs:1658. Any message, even one that does not fit, holds the clock back.
void Ep6Rules::message_called() { w(at_.mode_seconds + 2U) = 0xffd8; }

// cs:3BD4. The ball leaves the lane once.
void Ep6Rules::lane_exit(ClassicPhysics& physics, const bool closed) {
    b(exit_closed) = closed ? 1 : 0;
    lamp(exit_lamp, closed ? 1 : 2);
    for (std::uint32_t index = 1; index <= w(exit_pixels); ++index) {
        physics.write_collision_pixel(w(exit_pixels + 2U * index), closed ? 0xec : 0x01);
    }
}

// cs:0979.
void Ep6Rules::frame_counters(ClassicPhysics& physics) {
    TableRules::frame_counters(physics);
    if (running() && b(exit_closed) != 1 && bits16(physics.balls()[0].x) <= 230) {
        lane_exit(physics, true);
    }
}

// cs:099B, cs:3255.
void Ep6Rules::mode_timer(ClassicPhysics& physics) {
    static_cast<void>(physics);
    if (!running()) {
        return;
    }
    if (++b(color_clock) == 5) {
        b(color_clock) = 0;
        pulse_colors();
    }
    switch (mode_second()) {
        case ModeTick::none:
            break;
        case ModeTick::second:
            w(at_.mode_seconds) = std::min<std::uint16_t>(w(at_.mode_seconds), 99);
            digits(0x03d1, w(at_.mode_seconds));
            b(0x03d3) = 0;
            message(w(0x00deU + 2U * w(at_.mode)), 1, 0x0140);
            line(0x03d1, font8, 0x1683);
            w(at_.mode_seconds + 2U) = 0;
            break;
        case ModeTick::over:
            w(at_.mode) = 0;
            break;
    }
}

// cs:34E7.
void Ep6Rules::pulse_colors() {
    const auto pulse = [&](const std::uint16_t value, const std::uint16_t direction) {
        b(value) = static_cast<std::uint8_t>(b(value) + b(direction) - 2U);
        if (b(value) == 0 || b(value) == 20) {
            b(direction) ^= 2U;
        }
    };
    if (b(left_pulse) != still) {
        set_color(0xb0, b(left_pulse) & 0x3fU, 0, 0);
        pulse(left_pulse, left_direction);
    }
    if (b(right_pulse) != still) {
        set_color(0xb1, 0, b(right_pulse) & 0x3fU, 0);
        pulse(right_pulse, right_direction);
    }

    // Eleven colours: lighter and lighter blues, then darker again, and they turn.
    for (std::uint8_t index = 0; index < 11; ++index) {
        const auto light = static_cast<std::uint8_t>(index < 6 ? index : 12 - index);
        const auto color = static_cast<std::uint8_t>(0xb2U + (b(ring_start) + index) % 11U);
        set_color(color, light, light, (b(ring_blue) + light) & 0x3fU);
    }
    b(ring_blue) = static_cast<std::uint8_t>(b(ring_blue) + b(ring_step));
    const auto blue = static_cast<std::int8_t>(b(ring_blue));
    if (blue <= 5 || blue > static_cast<std::int8_t>(b(ring_blue_limit))) {
        b(ring_step) ^= 0xfeU;
    }
    if (++b(ring_start) >= 11) {
        b(ring_start) = 0;
    }
}

// cs:0B8C. A ball waiting in the lane ends the mode, unless the plunger is held.
bool Ep6Rules::moves_view(ClassicPhysics& physics) {
    if (TableRules::moves_view(physics)) {
        return true;
    }
    const auto input = physics.input();
    if (!input.contains(InputBit::plunger) && !input.contains(InputBit::space)) {
        clear_mode();
    }
    return false;
}

// cs:0BDE, on every launch.
void Ep6Rules::left_lane(ClassicPhysics& physics) {
    static_cast<void>(physics);
    message(0x06c5, 1, text_row);
    if (b(at_.between_balls) == 1) {
        d(hunt_total) = 0;
        d(trove_total) = 0;
        w(words_spelled) = 0;
        shown().palette_colors.clear();
    }
}

void Ep6Rules::serve_drained(ClassicPhysics& physics) {
    if (running()) {
        TableRules::serve_drained(physics);
        sound(5);
    }
}

void Ep6Rules::serve_delay(ClassicPhysics& physics, const std::uint8_t remaining) {
    if (remaining == 1) {
        clear_mode();
        ball_end(physics);
    }
}

// cs:0F97. No skill lane here.
void Ep6Rules::flippers_pressed() {
    std::rotate(ds().begin() + lanes, ds().begin() + lanes + 1, ds().begin() + lanes + 4);
    for (std::uint8_t index = 0; index < 4; ++index) {
        lamp(index, b(lanes + std::uint32_t{index}));
    }
}

// cs:0325, cs:1120.
void Ep6Rules::serpent_colors(const bool grey) {
    for (std::uint32_t color = 1; color < 200; ++color) {
        const auto part = [&](const std::uint32_t index) {
            return static_cast<std::uint8_t>(b(at_.palette + 3U * color + index) >> 2U);
        };
        const auto light = std::max({part(0), part(1), part(2)});
        set_color(static_cast<std::uint8_t>(color), grey ? light : part(0), grey ? light : part(1),
                  grey ? light : part(2));
    }
}

// cs:1114..11A5.
void Ep6Rules::before_scan(ClassicPhysics& physics) {
    static_cast<void>(physics);
    if (b(color_order) == 4 || b(color_order) == 1) {
        serpent_colors(b(color_order) == 4);
        b(color_order) = 0;
    }
    // Four apples, one a frame.
    w(turning_apple) += 1;
    if (w(turning_apple) == 5) {
        w(turning_apple) = 1;
    }
    auto& frames = shown().animations;
    const std::size_t apple = w(turning_apple);
    const auto previous = apple < frames.size() && frames[apple] ? unsigned{*frames[apple]}
                                                                 : static_cast<unsigned>(3U * (apple - 1U));
    set_animation(apple, static_cast<std::uint8_t>((previous + 1U) % 12U));
    if (b(bumpers_hit) != 0) {
        b(bumpers_hit) = 0;
        for (unsigned color = 0xb2; color < 0xbe; ++color) {
            set_color(static_cast<std::uint8_t>(color), 63, 63, 63);
        }
    }
}

void Ep6Rules::picture(const std::uint16_t number) { set_animation(0, static_cast<std::uint8_t>(number - 1U)); }

// cs:3FED..40C3.
void Ep6Rules::more_bonus() {
    const auto hunt_line = [&](const std::uint16_t total, const std::uint16_t name, const std::uint16_t name_di,
                               const std::uint16_t di) {
        if (d(total) == 0) {
            return;
        }
        line(name, font5, name_di);
        number(d(total));
        line(at_.number, font5, di);
        d(at_.bonus_total) += d(total);
    };
    hunt_line(hunt_total, 0x02ad, 0x7a94, 0x87b4);
    hunt_line(trove_total, 0x02b9, 0x9b14, 0xa834);
    if (b(bonus_doubled) != 0) {
        line(0x0086, font5, 0xbbce);
        d(at_.bonus_total) += d(at_.bonus_total);
    }
}

// cs:2F16..31E0. The score that a ball has to beat is taken before the bonus.
void Ep6Rules::ball_end(ClassicPhysics& physics) {
    if (!running()) {
        return;
    }
    darken(3);
    b(at_.between_balls) = 1;
    w(at_.scores_clock) = 150;
    for (const std::size_t slot : {0U, 1U}) {
        auto ball = physics.balls()[slot];
        ball.layer = 0;
        physics.set_ball(slot, ball);
    }
    if (!physics.tilted() && d(at_.score) == d(at_.ball_start_score)) {
        message(at_.try_again);
        ready(physics);
        return;
    }
    d(at_.ball_start_score) = d(at_.score);
    b(left_pulse) = still;
    b(right_pulse) = still;
    picture(blank_picture);
    if (options().demo) { // Its ball never counts.
        ready(physics);
        return;
    }
    if (physics.tilted()) {
        b(shoot_again_lit) = 0;
        physics.set_tilted(false);
        clear_bonus_counts();
        d(hunt_total) = 0;
        d(trove_total) = 0;
        w(words_spelled) = 0;
    }
    const auto times = static_cast<std::uint8_t>(w(multiplier) - 1U) + 1U;
    award(bonus_screen() * times);
    if (b(shoot_again_lit) == 1) {
        b(shoot_again_lit) = 0;
        lamp(shoot_again_lamp, 1);
        line(at_.shoot_again.text, font5, at_.shoot_again.di);
        b(at_.last_player) = b(at_.player);
        ready(physics);
        return;
    }
    redraw_panel(false);
    if (next_player()) {
        ready(physics);
    } else {
        end_screens();
    }
}

void Ep6Rules::ready(ClassicPhysics& physics) {
    redraw_panel(physics.tilted());
    lane_exit(physics, false);
    b(bonus_doubled) = 0;
}

// cs:1982.
void Ep6Rules::kicker(ClassicPhysics& physics, const std::size_t ball_index, const std::uint8_t contact) {
    static_cast<void>(contact);
    const auto& ball = physics.balls()[ball_index];
    sound(0);
    if (bits16(ball.y) > 200) {
        flash(bits16(ball.x) < 140 ? 27 : 28, 4);
        b(color_order) = 5; // The serpent's colours may stay as they are for that.
    } else {
        b(bumpers_hit) = 1;
        b(at_.score_dirty) = 1;
        if (w(at_.mode) == jellyfish) {
            w(jellyfish_hits) += 1;
        } else {
            add_score(5000);
        }
    }
    if (w(at_.mode) == jungle_hunt) {
        d(hunt_total) += 100000;
    }
    if (w(at_.mode) == treasure_hunt) {
        d(trove_total) += 180000;
    }
}

// cs:2C3C. The panel then shows the hunt's total instead of the score.
void Ep6Rules::hunt() {
    if (w(at_.mode) == jungle_hunt) {
        d(hunt_total) += 100000;
        refresh_score(d(hunt_total));
    }
    treasure_trove();
}

void Ep6Rules::treasure_trove() {
    if (w(at_.mode) == treasure_hunt) {
        d(trove_total) += 180000;
        refresh_score(d(trove_total));
    }
}

// cs:1DFA.
bool Ep6Rules::dispatch_sensor(SensorContext& ball) {
    const auto value = ball.value;
    const bool live = ball.layer == 1 ? value == 0xca || value == 0xcb || value == 0xf1
                                      : value == 0xf0 || value == 0xf2 || value == 0xfc || !ball.tilted;
    if (!live) {
        return true;
    }
    switch (value) {
        case 0xc8: // cs:1EEC.
            sweep(down, 13000, 10);
            ball.lockout = 15;
            hunt();
            break;
        case 0xc9: // cs:1F0B.
            award(100000);
            ball.lockout = 15;
            sweep(down, 11000, 17);
            hunt();
            break;
        case 0xca: vines(ball, true); break;
        case 0xcb: vines(ball, false); break;
        case 0xcc:
        case 0xcd:
        case 0xce:
        case 0xcf: lane(ball); break;
        case 0xf0: // cs:2445. Into the serpent.
            ball.layer = 1;
            ball.lockout = 1;
            b(color_order) = 4;
            break;
        case 0xf1: level_down(ball); break;
        case 0xf2: blade_hole(ball); break;
        case 0xf3:
        case 0xf4:
        case 0xf5: sword_targets(ball); break;
        case 0xf6:
        case 0xf7:
        case 0xf8:
        case 0xf9: targets(ball); break;
        case 0xfa:
        case 0xfb: blade_targets(ball); break;
        case 0xfc: sword_hole(ball); break;
        case 0xfd: well(ball); break;
        case 0xfe: serpent(ball); break;
        default: break;
    }
    return true;
}

// cs:2457.
void Ep6Rules::level_down(SensorContext& ball) {
    if (ball.layer != 1) {
        return;
    }
    b(color_order) = 1;
    ball.layer = 0;
    ball.lockout = 1;
    if (bits16(ball.y) >= 200) {
        hold(ball);
    }
}

// cs:1F3F and cs:213C, the two ramps. Each has its own lit award, but either one takes the
// jackpot, and the next step of the adventure.
void Ep6Rules::vines(SensorContext& ball, const bool left) {
    sweep(up, 9000, 10);
    if (w(jackpot_lit) != 0) {
        b(at_.sweeps[down].counter) = 1;
        w(at_.sweeps[down].step_sound) = 13;
        w(at_.sweeps[down].end_sound) = 0;
        award(d(jackpot));
        message(0x007b, 0x0103, text_row);
        w(jackpot_lit) = 0;
        w(apple_count) = 0;
        for (std::uint8_t apple = 0; apple < 10; ++apple) {
            lamp(static_cast<std::size_t>(first_apple_lamp + apple), 1);
        }
        b(right_pulse) = still;
        b(right_lit) = 0;
        ball.lockout = 15;
        picture(blank_picture);
        hunt();
        return;
    }
    ball.lockout = 15;
    if (w(at_.mode) == jill_adventure) {
        const auto step = w(adventure_step);
        award(5000000U * static_cast<std::uint32_t>(std::max<int>(from_bits16(step), 1)));
        message(w(0x016eU + 2U * (step - 1U)), 1, text_row);
        w(adventure_step) += 1;
        if (w(adventure_step) == 4) {
            w(adventure_step) = 0;
            clear_mode();
        }
    } else if (w(at_.mode) == beehive) { // cs:21D8. It pays for the seconds left, then ends.
        add_score(1000000U * (w(at_.mode_seconds) + 1U));
        w(at_.mode_seconds + 2U) = 59;
        w(at_.mode_seconds) = 1;
        lamp(first_apple_lamp + 9U, 2);
        refresh_score();
    } else if (b(left ? right_lit : left_lit) == 0) {
        plain_vines(ball);
    } else if (left) {
        right_award();
    } else {
        left_award();
    }
    hunt();
}

void Ep6Rules::plain_vines(SensorContext& ball) {
    award(100000);
    ball.lockout = 15;
    message(0x02c8, 8, text_row);
}

// cs:2018.
void Ep6Rules::right_award() {
    if (w(right_step) != 0) {
        sweep(down, 13000, 9);
        switch (w(right_step)) {
            case 1:
                w(at_.mode) = jungle_hunt;
                w(at_.mode_seconds) = 40;
                w(at_.mode_seconds + 2U) = 59;
                redraw_panel(false);
                break;
            case 2: award(3000000); break;
            case 3:
                w(at_.mode) = treasure_hunt;
                w(at_.mode_seconds) = 40;
                w(at_.mode_seconds + 2U) = 59;
                break;
            case 4:
                w(letters) = 4;
                lamps({20, 21, 22, 23}, 1);
                lamp(24, 3);
                break;
            case 5: award(6000000); break;
            case 6:
                d(jackpot) = 80000000;
                message(0x00c3, 10, text_row);
                break;
            default: award(10000000); break;
        }
    }
    b(right_pulse) = still;
    b(right_lit) = 0;
    picture(blank_picture);
}

// cs:2256.
void Ep6Rules::left_award() {
    if (w(left_step) != 0) {
        sweep(down, 14000, 14);
        switch (w(left_step)) {
            case 1:
                lamp(beehive_lamp, 3);
                lamp(serpent_lamp, 1);
                b(serpent_award) = 1;
                break;
            case 2:
                b(bonus_doubled) = 1;
                message(0x0093, 11, text_row);
                break;
            case 3:
                w(adventure_step) = 1;
                w(at_.mode) = jill_adventure;
                w(at_.mode_seconds) = 30;
                w(at_.mode_seconds + 2U) = 58;
                break;
            case 4:
                apples(3);
                if (w(jackpot_lit) != 0) {
                    b(left_lit) = 0;
                    b(left_pulse) = still;
                    return;
                }
                award(10000000); // cs:2314. The original runs into the last award.
                break;
            case 5:
                b(serpent_award) = 2;
                lamp(jellyfish_lamp, 3);
                lamp(serpent_lamp, 1);
                w(at_.mode) = jellyfish;
                w(at_.mode_seconds) = 50;
                w(at_.mode_seconds + 2U) = 58;
                w(jellyfish_hits) = 1;
                break;
            case 6:
                b(shoot_again_lit) = 1;
                lamp(shoot_again_lamp, 3);
                break;
            default: award(10000000); break;
        }
    }
    b(left_pulse) = still;
    b(left_lit) = 0;
    picture(blank_picture);
}

void Ep6Rules::apples(const unsigned count) {
    for (unsigned index = 0; index < count; ++index) {
        w(apple_count) += 1;
        if (w(apple_count) >= 10) {
            jackpot_ready();
            return;
        }
        lamp(first_apple_lamp - 1U + w(apple_count), 2);
    }
}

void Ep6Rules::jackpot_ready() {
    w(jackpot_lit) = 1;
    picture(jackpot_picture);
    lamp(first_apple_lamp + 9U, 2);
}

// cs:238C. The four lanes raise the bonus multiplier.
void Ep6Rules::lane(SensorContext& ball) {
    const auto index = static_cast<std::uint8_t>(0xcfU - ball.value);
    lamp(index, 2);
    b(lanes + std::uint32_t{index}) = 2;
    sweep(up, 9000, 12);
    const auto first = ds().begin() + lanes;
    if (*first != 3 && std::none_of(first + 1, first + 4, [](const std::uint8_t state) { return state == 1; })) {
        std::fill_n(first, 4, std::uint8_t{1});
        lamps({0, 1, 2, 3}, 1);
        sweep(down, 9000, 17);
        if (w(multiplier) != 5) {
            w(multiplier) += 1;
            lamp(42U + w(multiplier), 1);
            b(0x0263) = static_cast<std::uint8_t>('0' + (w(multiplier) & 0xffU));
            message(0x0263, 11, text_row);
        }
    }
    hunt();
}

// cs:25C5. Three targets light the sword hole; in order, they pay more.
void Ep6Rules::sword_targets(SensorContext& ball) {
    const auto index = static_cast<std::uint8_t>(ball.value - 0xf3U);
    if (b(sword_bank + std::uint32_t{index}) == 1) {
        return;
    }
    if (index == b(targets_in_order)) {
        ++b(targets_in_order);
    }
    lamp(7U + index, 2);
    b(sword_bank + std::uint32_t{index}) = 1;
    sound(7);
    const auto first = ds().begin() + sword_bank;
    if (std::any_of(first, first + 3, [](const std::uint8_t state) { return state == 0; })) {
        award(10000);
        ball.lockout = 2;
        hunt();
        return;
    }
    std::fill_n(first, 3, std::uint8_t{0});
    lamps({7, 8, 9}, 1);
    add_score(1000000);
    sweep(up, 13000, 7);
    w(sword_banks) += 1;
    ball.lockout = 10;
    lamp(sword_lamp, 3);
    b(sword_lit) = 1;
    if (b(targets_in_order) == 3) {
        award(5000000);
        message(0x00a9, 8, text_row);
        sweep(up, 13000, 13);
    } else {
        message(0x01f2, 9, text_row);
    }
    b(targets_in_order) = 0;
    hunt();
}

// cs:26C9. Four targets drop an apple.
void Ep6Rules::targets(SensorContext& ball) {
    const auto index = static_cast<std::uint8_t>(ball.value - 0xf6U);
    if (b(apple_bank + std::uint32_t{index}) == 1) {
        ball.lockout = 10;
        return;
    }
    lamp(10U + index, 2);
    lamp(14U + index, 2);
    b(apple_bank + std::uint32_t{index}) = 1;
    sound(8);
    ball.lockout = 15;
    const auto first = ds().begin() + apple_bank;
    if (std::any_of(first, first + 4, [](const std::uint8_t state) { return state == 0; })) {
        award(10000);
        hunt();
        return;
    }
    std::fill_n(first, 4, std::uint8_t{0});
    lamps({10, 11, 12, 13}, 1);
    lamps({14, 15, 16, 17}, 3);
    sweep(up, 13000, 8);
    add_score(1000000);
    apples(1);
    if (w(apple_count) < 10) {
        message(0x0233, 9, text_row);
        sweep(down, 17000, 15, 17);
    } else {
        message(0x0224, 8, text_row);
        sweep(up, 8000, 13);
    }
    hunt();
}

// cs:27DD. Two targets light the death blade hole.
void Ep6Rules::blade_targets(SensorContext& ball) {
    const auto index = static_cast<std::uint8_t>(ball.value - 0xfaU);
    ball.lockout = 15;
    if (b(blade_bank + std::uint32_t{index}) == 1) {
        return;
    }
    lamp(40U + index, 2);
    sound_now(1, 8000);
    b(blade_bank + std::uint32_t{index}) = 1;
    if (b(blade_bank) == 0 || b(blade_bank + 1U) == 0) {
        award(10000);
        hunt();
        return;
    }
    b(blade_bank) = 0;
    b(blade_bank + 1U) = 0;
    lamps({40, 41}, 1);
    sweep(down, 13000, 1);
    add_score(1000000);
    w(blade_banks) += 1;
    lamp(blade_lamp, 3);
    b(blade_lit) = 1;
    message(0x0208, 1, text_row);
    hunt();
}

void Ep6Rules::leave_hole(SensorContext& ball) {
    ball.writeback = 1;
    ball.x = 265;
    ball.y = 73;
    ball.vx = -60;
    ball.vy = 80;
    sound(11);
    lamp(hole_lamp, 2);
    ball.lockout = 15;
}

// cs:2489.
void Ep6Rules::blade_hole(SensorContext& ball) {
    if (b(blade_timer) == 0) {
        sweep(up, 9000, 17);
        sound(11);
        b(blade_timer) = 70;
        lamp(50, 1);
    }
    for (;;) {
        --b(blade_timer);
        if (b(blade_timer) == 35) {
            lamp(50, 2);
            lamp(hole_lamp, 1);
            sound(11);
        }
        if (b(blade_timer) != 65) {
            break;
        }
        if (ball.tilted) {
            continue;
        }
        w(blade_holes) += 1;
        message(0x0242, 11, text_row); // Too long for the original: it never shows.
        if (b(blade_lit) != 0) {
            b(blade_lit) = 0;
            sweep(up, 4000, 17);
            lamp(blade_lamp, 1);
            b(right_pulse) = 5;
            message(0x03db, 6, text_row);
            b(right_lit) = 1;
            w(right_step) += 1;
            b(left_lit) = 0;
            b(left_pulse) = still;
            picture(static_cast<std::uint16_t>(std::min(w(right_step) + 6U, 13U)));
        }
        award(50000);
    }
    if (b(blade_timer) == 0) {
        leave_hole(ball);
        return;
    }
    hold(ball);
    ball.lockout = 1;
}

// cs:2885.
void Ep6Rules::sword_hole(SensorContext& ball) {
    if (b(sword_timer) == 0) {
        sound(11);
        b(sword_timer) = 70;
        sweep(up, 8000, 16);
        lamp(51, 1);
    }
    for (;;) {
        --b(sword_timer);
        if (b(sword_timer) == 35) {
            lamp(51, 2);
            lamp(hole_lamp, 1);
            sound(11);
        }
        if (b(sword_timer) != 65) {
            break;
        }
        if (ball.tilted) {
            continue;
        }
        w(sword_holes) += 1;
        if (b(sword_lit) != 0) {
            b(sword_lit) = 0;
            lamp(sword_lamp, 1);
            b(left_pulse) = 5;
            b(left_lit) = 1;
            w(left_step) += 1;
            b(right_lit) = 0;
            b(right_pulse) = still;
            picture(w(left_step) <= 6 ? static_cast<std::uint16_t>(w(left_step)) : std::uint16_t{13});
            message(0x03db, 6, text_row);
            sweep(up, 4000, 16, 17);
        }
        award(60000);
    }
    if (b(sword_timer) == 0) {
        leave_hole(ball);
        return;
    }
    hold(ball);
    ball.lockout = 1;
}

// cs:29A9.
void Ep6Rules::well(SensorContext& ball) {
    if (b(well_timer) == 0) {
        b(well_timer) = 50;
        lamp(hole_lamp, 1);
        sound(19);
    }
    while (--b(well_timer) == 45) {
        if (w(letters) >= 4) {
            message(w(letters) == 6 ? 0x0294 : 0x01db, w(letters) == 6 ? 8 : 10, text_row);
        } else {
            message(w(letters) == 3 ? 0x0286 : 0x01c3, w(letters) == 3 ? 8 : 9, text_row);
        }
        spell();
    }
    if (b(well_timer) == 0) {
        leave_hole(ball);
        return;
    }
    hold(ball);
    ball.lockout = 1;
}

// cs:2A73. The value is added without a carry between its two words, a bug that is kept.
void Ep6Rules::spell() {
    const bool frog = w(letters) < 4;
    w(letters) += 1;
    if (w(letters) != (frog ? 4 : 7)) {
        lamp(first_letter_lamp + w(letters), 3);
        lamp(first_letter_lamp - 1U + w(letters), 2);
        return;
    }
    if (frog) {
        lamp(20, 3);
        lamps({21, 22, 23}, 1);
    } else {
        lamp(24, 3);
        lamps({25, 26}, 1);
    }
    w(words_spelled) += 1;
    w(letters) = frog ? 0 : 4;
    const auto more = static_cast<std::uint32_t>(std::max<int>(from_bits16(w(words_spelled)), 1) - 1);
    const std::uint32_t value = frog ? 2000000U + 2000000U * more : 3000000U + 150000U * more;
    w(at_.score) += static_cast<std::uint16_t>(value);
    w(at_.score + 2U) += static_cast<std::uint16_t>(value >> 16U);
    refresh_score();
    sweep(up, frog ? 7000 : 5000, 18);
}

// cs:2B79.
void Ep6Rules::serpent(SensorContext& ball) {
    w(serpents) += 1;
    sound_now(9, 7000);
    ball.lockout = 15;
    if (b(serpent_award) == 0) {
        add_score(100000);
        message(0x026b, 9, text_row);
        refresh_score();
    } else if (b(serpent_award) == 1) {
        lamp(beehive_lamp, 1);
        lamp(serpent_lamp, 3);
        w(at_.mode) = beehive;
        w(at_.mode_seconds) = 25;
        w(at_.mode_seconds + 2U) = 58;
        b(serpent_award) = 0;
    } else {
        lamp(jellyfish_lamp, 1);
        lamp(serpent_lamp, 3);
        b(serpent_award) = 0;
        add_score(1000000U * static_cast<std::uint32_t>(std::max<int>(from_bits16(w(jellyfish_hits)), 1)));
        w(jellyfish_hits) = 0;
        clear_mode();
    }
    hunt();
}

} // namespace epic::game
