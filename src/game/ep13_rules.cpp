#include "game/ep13_rules.h"

#include "game/classic_physics.h"

#include <algorithm>

namespace epic::game {
namespace {

constexpr std::array<BonusLine, 4> bonus_lines{{
    {0x0601, 50000, 0x0615, 0x062b, 0x0640}, // Water holes.
    {0x0607, 50000, 0x0660, 0x0676, 0x0640}, // Zebra ramps.
    {0x0603, 250000, 0x062e, 0x0644, 0x0640}, // Snake pits.
    {0x0605, 300000, 0x0647, 0x065d, 0x0640}, // Mountain paths.
}};

constexpr std::array<std::uint8_t, 1> ramp_lamps{47};

constexpr BumperValueLayout ep13_layout = [] {
    auto at = panel_layout<BumperValueLayout>(13, "EP13");
    at.ds_size = 20368;
    at.lamp_order_code = 0x42c3;
    at.font_segment_code = 0x4909;
    at.font8_code = 0x493f;
    at.font5_code = 0x49d7;
    at.font4_code = 0x4a6f;
    at.effect = 0x0e4d;
    at.scratch = 0x0e53;
    at.velocity = 0x2a75;
    at.wave = 0x2b2b;
    at.shake = 0x2adb;
    at.sway = 0x2b81;
    at.palette = 0x0679;
    at.dot_color = 0x0039;
    at.marquee_frames = 0x0037;
    at.panel_age = 0x05fd;
    at.ground = 0x00;
    at.score = 0x3462;
    at.player_block = 0x3461;
    at.player_block_size = 143;
    at.player_block_pointers = 0x34f1;
    at.player = 0x373a;
    at.ball = 0x3739;
    at.balls = 0x3780;
    at.last_player = 0x05fc;
    at.ball_start_score = 0x0e47;
    at.score_dirty = 0x0035;
    at.lamps = 0x3466;
    at.attract_lamps = 0x342d;
    at.queue = 0x0012;
    at.rate = 0x05cd;
    at.now = 0x05d2;
    at.sweeps[0] = {0x05cf, 7, 1, 2000, 26000, 0x05d4, 0x05d6, false, true};
    at.sweeps[1] = {0x05d1, 15, 3, 1500, 17000, 0x05d6, 0x05d8, false, false, 0, 0x05d6};
    at.sweeps[2] = {0x05de, 15, 3, -1000, 6000, 0x05df, 0x05e1, true};
    at.sweeps[3] = {0x05d0, 15, 3, -1000, 5000, 0x05da, 0, false, true, 0x05dc};
    at.hint = 0x003a;
    at.lane_rng = 0x0e46;
    at.mode = 0x3296;
    at.mode_seconds = 0x328c;
    at.mode_frames = 0x3290;
    at.scroll = 0x4cf2;
    at.view_speed = 0x3279;
    at.manual_scroll = 0x3289;
    at.lowest_row = 0x044c;
    at.number = 0x327b;
    at.bonus_total = 0x3292;
    at.bonus_multiplier = 0x34ba;
    at.prompt = {0x0c7b, 0x0007, 0x0640};
    at.prompt_color = 0x34;
    at.table_name = {0x04ac, 0x0001, 0x0640};
    at.pause = {0x0388, 0x0100, 0x0780};
    at.try_again = {0x0d45, 0x0101, 0x0a00};
    at.shoot_again = {0x0d39, 0, 0x0a00};
    at.game_over = {0x0cac, 0x0105, 0x0b40};
    at.tilt = {0x0d6e, 0x0102, 0x0640};
    at.quit = {0x0db0, 0x0103, 0x0140};
    at.tracking = {0x0dbc, 0x0000, 0x03c0};
    at.tracking_keys = 0x0dd0;
    at.music_on = 0x0e20;
    at.music_off = 0x0e29;
    at.no_music = 0x0e33;
    at.sound_on = 0x0e07;
    at.sound_off = 0x0e13;
    at.player_names = {0x0290, 0x0299, 0x02a2, 0x02ab};
    at.demo_text = {0x4f11, 0x0100, 0x0140};
    at.demo_holds_plunger = true;
    at.ball_line = {0x0d4f, 0x0200, 0x0222};
    at.ball_line_color = 0x24;
    at.panel_ball_digit = 0x0d54;
    at.panel_player_digit = 0x0d5e;
    at.score_text = 0x2d0d;
    at.others_color = 0x2a;
    at.bonus_running = 0x05ee;
    at.bonus_clock = 0x060d;
    at.bonus_due = 0x060b;
    at.last_ball_over = 0x0e01;
    at.grace = 0x0420;
    at.grace_frames = 180;
    at.bonus_title = {0x0446, 0x0103, 0x0144};
    at.no_bonus = {0x05e3, 0x0101, 0x0640};
    at.multiplier_line = {0x0de7, 0x0101, 0x074e};
    at.multiplier_digit = 0x0df4;
    at.extra_balls = 0x0377;
    at.jackpot = 0x34d8;
    at.extra_ball = 0x328b;
    at.lanes = 0x34b4;
    at.bumper_lamps = 0x373c;
    at.final_score_color = 0x2b;
    at.lane_edges = {121, 144, 171};
    at.lane_sound = 2;
    at.bonus_lines = bonus_lines;
    at.bumper_value = 0x34c2;
    at.bumper_value_shown = 0x34cb;
    at.bumper_text = {0x02b4, 0x0001, 0x0280};
    at.path_in = 0x0524;
    at.path_out = 0x0526;
    at.path_in_color = 0xba;
    at.path_text = 0x0513;
    at.path_count = 0x0605;
    at.ramp_timer = 0x34d4;
    at.ramp_frames = 1200;
    at.ramp_lamps = ramp_lamps;
    at.ramp_count = 0x0603;
    at.ramp_text = 0x02f7;
    at.ramp_millions_text = 0x0478;
    at.ramp_color = 0xa0;
    at.millions_timer = 0x34d6;
    at.jackpot_value = 0x34c7;
    at.second_jackpot = 0x34da;
    at.jackpot_text = {0x048c, 0x0101, 0x03c0};
    at.heap_timer = 0x0e02;
    at.heap_level = 0x34e8;
    at.heap_texts = 0x03c6;
    at.lock_timer = 0x0e04;
    at.lock_lamp = 18;
    at.lock_lit = 0x34a9;
    at.lock_ready = 0x34ab;
    at.locked = 0x34d1;
    at.super_jackpot = 0x34dc;
    at.super_text = 0x0333;
    at.locked_text = 0x02e9;
    at.freed_text = 0x038e;
    at.release_text = 0x0368;
    at.lock_exit = {151, 82, 40, 70};
    at.release_rows = {325, 290, 256};
    at.outlane_text = 0x043a;
    at.outlane_sound = 19;
    at.multiplier_text = 0x0cb6;
    return at;
}();

constexpr std::uint16_t ramps_seen = 0x02f6; // Written, never read.
constexpr std::uint16_t zebras = 0x34bc;     // Three.
constexpr std::uint16_t adventure = 0x34e2;  // One to seven.
constexpr std::uint16_t adventure_texts = 0x0528;
constexpr std::uint16_t adventure_points = 0x059c;
constexpr std::uint16_t camp_ready = 0x34d2;
constexpr std::uint16_t camp_visits = 0x34c6;
constexpr std::uint16_t lion_ready = 0x34e6; // For an extra ball.
constexpr std::uint16_t lion_timer = 0x0e03;
constexpr std::uint16_t water_timer = 0x0e05;
constexpr std::uint16_t water_holes = 0x0601;
constexpr std::uint16_t zebra_ramps = 0x0607;

} // namespace

Ep13Rules::Ep13Rules(const engine::PhysicsData& data, const core::MzImage& executable)
    : BumperValueRules(ep13_layout, data, executable) {}

// cs:07DF: a ball back in the lane during the multiball leaves again by itself.
void Ep13Rules::frame_counters(ClassicPhysics& physics) {
    if (physics.balls()[0].active == 0 || b(panel_.extra_balls) != 0) {
        for (std::size_t slot = 0; slot < 4; ++slot) {
            auto ball = physics.balls()[slot];
            if (ball.active == 1 && ball.x >= 280 && ball.y >= 332) {
                ball.vy = -600;
                physics.set_ball(slot, ball);
                w(lion_ready) = 1;
                message(0x045f, 0x0001, 0x0640);
            }
        }
    }
    BumperValueRules::frame_counters(physics);
}

void Ep13Rules::left_lane(ClassicPhysics& physics) {
    static_cast<void>(physics);
    b(ramps_seen - 1U) = 0;
    b(ramps_seen) = 0;
}

void Ep13Rules::bumper_hit() {
    lamp(1, 3);
    w(table_.millions_timer) = 480;
}

void Ep13Rules::lanes_done(const bool multiplier_grew) {
    static_cast<void>(multiplier_grew); // No lamp shows it.
    sweep(down, 10000, 2);
    b(at_.sweeps[down].counter) = 2;
}

void Ep13Rules::ramp_side() { b(ramps_seen) |= 2U; }

bool Ep13Rules::own_sensor(SensorContext& ball) {
    switch (ball.value) {
        case 0xb7:
        case 0xb8:
        case 0xb9:
        case 0xbd:
        case 0xbe: ball.lockout = 15; break;
        case 0xbc: water_hole(ball); break;
        case 0xbf: base_camp_hole(ball); break;
        case 0xc0: zebra_target(ball); break;
        case 0xc3: zebra_ramp(ball); break;
        case 0xc5: base_camp_sign(ball); break;
        case 0xc6: lion_hole(ball); break;
        default: return false;
    }
    return true;
}

// cs:1EC3.
void Ep13Rules::base_camp_sign(SensorContext& ball) {
    award(100000);
    sound(19);
    w(camp_ready) = 1;
    lamp(46, 3);
    ball.lockout = 15;
    message(0x84, 0x040b, 0x0005, 0x08c0);
}

// cs:1F10. The three give the next adventure.
void Ep13Rules::zebra_target(SensorContext& ball) {
    const auto y = bits16(ball.y);
    const std::uint8_t which = y < 225 ? 0 : y < 238 ? 1 : 2;
    if (b(std::uint32_t{zebras} + which) == 1) {
        ball.lockout = 15;
        return;
    }
    ball.writeback = 1;
    ball.vy = static_cast<std::int16_t>(ball.vy >> 1);
    b(std::uint32_t{zebras} + which) = 1;
    sound_now(10, 12000);
    lamp(which + 40U, 1);
    ball.lockout = 10;
    if (b(zebras) == 0 || b(zebras + 1U) == 0 || b(zebras + 2U) == 0) {
        return;
    }
    std::fill_n(ds().begin() + zebras, 3, std::uint8_t{0});
    lamps({40, 41, 42}, 2);
    if (w(adventure) <= 8) {
        w(adventure) += 1;
        lamp(w(adventure) + 4U, 2);
        lamp(w(adventure) + 5U, 3);
        if (w(adventure) >= 8) {
            w(adventure) = 1;
            lamp(6, 3);
            lamps({7, 8, 9, 10, 11, 12}, 2);
        }
    }
    message(0x20, 0x039d, 0x0005, 0x08c0);
}

// cs:2038.
void Ep13Rules::base_camp_hole(SensorContext& ball) {
    if (hole_gives(ball, table_.heap_timer, 61) && !ball.tilted) {
        award(100000);
        sweep(up, 10000, 13);
        award(30000);
    }
    if (hole_empties(ball, table_.heap_timer)) {
        ball.lockout = 25;
        send(ball, 26, 168, 100, 130);
        std::uint16_t text = 0x03b2;
        if (w(camp_ready) == 1) {
            w(camp_ready) = 0;
            lamp(46, 2);
            send(ball, 12, 157, -150, 250);
            ball.layer = 1;
            std::uint16_t millions = 9;
            if (b(camp_visits) < 9) {
                b(camp_visits) += 1U;
                millions = b(camp_visits);
                lamp(millions + 48U, 1);
            }
            give(1000000, millions);
            refresh_score();
            b(table_.lock_lit) = 1;
            lamp(15, 3);
            text = 0x04e5;
        }
        message(0x9a, text, 0x0009, 0x08c0);
        lamp(61, 2);
    }
}

// cs:2280.
void Ep13Rules::lion_hole(SensorContext& ball) {
    if (hole_gives(ball, lion_timer, 14, false) && !ball.tilted && w(at_.bonus_multiplier) != 0) {
        give(1000000, w(at_.bonus_multiplier));
        refresh_score();
        sound(10);
        const bool extra = w(lion_ready) == 1 && b(panel_.extra_ball) != 1;
        w(lion_ready) = 0;
        if (extra) {
            message(0x78, 0x0d2e, 0x0007, 0x08c0);
            sound(13);
            b(panel_.extra_ball) = 1;
            lamp(60, 1);
        } else {
            message(0x78, 0x0378, 0x0105, 0x0780);
        }
    }
    if (hole_empties(ball, lion_timer)) {
        ball.lockout = 15;
        send(ball, 106, 127, 0, 100);
        lamp(14, 2);
    }
}

// cs:25C8.
void Ep13Rules::zebra_ramp(SensorContext& ball) {
    if (ball.layer != 1) {
        ball.lockout = 1;
        return;
    }
    w(zebra_ramps) += 1;
    if (w(table_.second_jackpot) == 1) {
        take_jackpot(ball);
        return;
    }
    const std::uint32_t index = w(adventure) - 1U;
    message(0x79, w(adventure_texts + 2U * index), 0x0105, 0x0a00);
    award(d(adventure_points + 4U * index));
    w(adventure) = 1;
    lamp(6, 3);
    lamps({7, 8, 9, 10, 11, 12}, 2);
    ball.lockout = 15;
    sweep(up, 10000, 7, 16);
}

// cs:270A.
void Ep13Rules::water_hole(SensorContext& ball) {
    if (b(water_timer) == 0) {
        w(water_holes) += 1;
    }
    if (hole_gives(ball, water_timer, 62) && !ball.tilted) {
        if (w(table_.ramp_timer) == 0) {
            message(0x8d, 0x0317, 0x0001, 0x08c0);
            add_score(50000);
            sweep(up, 10000, 16);
            award(30000);
        } else {
            w(water_holes) += 1;
            w(table_.ramp_timer) = 0;
            lamp(47, 2);
            message(0x7b, 0x042c, 0x010a, 0x08c0);
            add_score(1000000);
            sound(9);
        }
    }
    if (hole_empties(ball, water_timer)) {
        lamp(62, 2);
        ball.lockout = 25;
        send(ball, 250, 199, -60, 70);
    }
}

} // namespace epic::game
