#include "game/bumper_value_rules.h"

#include "game/classic_physics.h"

#include <algorithm>

namespace epic::game {

BumperValueRules::BumperValueRules(const BumperValueLayout& layout, const engine::PhysicsData& data,
                                   const core::MzImage& executable)
    : PanelRules(layout, data, executable), table_(layout) {}

// EP12 cs:055A..0613, EP13 cs:04E8..059C.
void BumperValueRules::frame_timers(ClassicPhysics& physics) {
    static_cast<void>(count_down(panel_.grace));
    if (w(table_.bumper_value) != w(table_.bumper_value_shown)) {
        w(table_.bumper_value_shown) = w(table_.bumper_value);
        message(table_.bumper_text);
        number(d(table_.bumper_value));
        line(at_.number, font5, 0x157c);
    }
    if (count_down(table_.ramp_timer)) {
        for (const auto slot : table_.ramp_lamps) {
            lamp(slot, 2);
        }
    }
    static_cast<void>(count_down(table_.path_in));
    static_cast<void>(count_down(table_.path_out));
    if (count_down(table_.millions_timer)) {
        lamp(1, 2);
    }
    PanelRules::frame_timers(physics);
}

bool BumperValueRules::shoot_again() {
    if (b(panel_.extra_ball) != 1) {
        return false;
    }
    b(panel_.extra_ball) = 0;
    lamp(60, 2);
    return true;
}

// EP12 cs:3073: twice the steps already taken, and once without any.
unsigned BumperValueRules::bonus_factor() const noexcept {
    const unsigned multiplier = w(at_.bonus_multiplier);
    return multiplier <= 1 ? 1U : 2U * (multiplier - 1U);
}

void BumperValueRules::give(const std::uint32_t points, const std::uint16_t times) noexcept {
    add_score(points * times);
}

// EP12 cs:18B8, EP13 cs:1859.
void BumperValueRules::kicker(ClassicPhysics& physics, const std::size_t ball_index, const std::uint8_t contact) {
    tilted_kicker();
    const auto y = bits16(physics.balls()[ball_index].y);
    if (y >= 360) { // The slingshots only kick, and less.
        return;
    }
    if (y < 200) {
        flash_bumper(static_cast<std::uint8_t>(contact - 0xd0U));
        bumper_hit();
        add_score(d(table_.bumper_value));
    } else {
        add_score(5000);
    }
    sound(0);
    b(at_.score_dirty) = 1;
}

// EP12 cs:1D87, EP13 cs:1D33. The upper level only has its ramps and exits, and tilting
// changes nothing there.
bool BumperValueRules::dispatch_sensor(SensorContext& ball) {
    const auto value = ball.value;
    if (value < 0xaa) {
        return false;
    }
    const bool fires = ball.layer == 1 ? value == 0xc2 || value == 0xc3 || value == 0xc5 || value == 0xc7 ||
                                             value == 0xca || value == 0xcb
                                       : !ball.tilted || value == 0xc9 || value == 0xcc || value == 0xcd;
    if (!fires) {
        return false;
    }
    switch (value) {
        case 0xc1: top_lane(ball); break;
        case 0xc2: ramp(ball); break;
        case 0xc4: lock(ball); break;
        case 0xc7: heap(ball); break;
        case 0xc8: one_way_wall(ball); break;
        case 0xc9: climb(ball); break;
        case 0xca:
        case 0xcb: come_down(ball); break;
        case 0xcc: outlane(ball); break;
        case 0xcd:
        case 0xce:
        case 0xcf: ball.lockout = 5; break;
        default:
            if (value == table_.path_in_color) {
                path(ball, table_.path_in, table_.path_out);
            } else if (value == table_.path_in_color + 1) {
                path(ball, table_.path_out, table_.path_in);
            } else {
                return own_sensor(ball);
            }
            break;
    }
    return true;
}

void BumperValueRules::path(SensorContext& ball, const std::uint16_t mine, const std::uint16_t other) {
    if (w(other) == 0) {
        w(mine) = 120;
        ball.lockout = 10;
        return;
    }
    w(other) = 0;
    w(mine) = 0;
    message(0x40, table_.path_text, 0x0101, 0x08c0);
    award(2000000);
    ball.lockout = 15;
    w(table_.path_count) += 1;
    echo_sweep(11000, 10, 8);
}

void BumperValueRules::top_lane(SensorContext& ball) {
    if (!lane_completes(ball)) {
        return;
    }
    const bool grows = w(at_.bonus_multiplier) < 4;
    if (grows) {
        w(at_.bonus_multiplier) += 1;
    }
    lanes_done(grows);
    if (grows) {
        message(0x0a, table_.multiplier_text, 0x0007, 0x0a00);
    }
}

// EP12 cs:274D, EP13 cs:2540.
void BumperValueRules::ramp(SensorContext& ball) {
    if (ball.layer != 1) {
        ball.lockout = 1;
        return;
    }
    w(table_.ramp_count) += 1;
    ramp_side();
    for (const auto slot : table_.ramp_lamps) {
        lamp(slot, 3);
    }
    w(table_.ramp_timer) = table_.ramp_frames;
    if (w(panel_.jackpot) == 1) {
        take_jackpot(ball);
        return;
    }
    const bool millions = w(table_.millions_timer) != 0;
    if (millions) {
        w(table_.millions_timer) = 0;
        lamp(1, 2);
    }
    give(millions ? 2000000 : 200000, level());
    refresh_score();
    message(table_.ramp_color, millions ? table_.ramp_millions_text : table_.ramp_text, 0x0102, 0x0a00);
    sweep(up_slow, 5000, 17);
    ball.lockout = 15;
}

// EP12 cs:28B3, EP13 cs:2669.
void BumperValueRules::take_jackpot(SensorContext& ball) {
    clear_mode();
    echo_sweep(11000, 15, 13);
    w(table_.second_jackpot) = 0;
    w(panel_.jackpot) = 0;
    lamp(0, 2);
    message(table_.jackpot_text);
    number(d(table_.jackpot_value), 5);
    line(at_.number, font5, 0x1593);
    award(d(table_.jackpot_value));
    ball.lockout = 15;
}

// EP12 cs:22D1, EP13 cs:2185.
void BumperValueRules::heap(SensorContext& ball) {
    if (hole_gives(ball, table_.heap_timer, 62) && !ball.tilted) {
        if (w(table_.heap_level) < 4) {
            w(table_.heap_level) += 1;
        }
        const std::uint16_t reached = w(table_.heap_level);
        // A bug: nothing sets the place of the text. It is where the redrawn panel left the
        // register, below the last row, or else where the scan of the sensor is.
        const std::uint16_t di = w(panel_.panel_age) != 0 && !options().demo
                                     ? static_cast<std::uint16_t>(at_.player_block_pointers + 2U * player_count())
                                     : ball.scan_offset;
        give(4999990, reached); // EP12 cs:2360, a bug: ten points short of the text.
        refresh_score();
        message(0x21, w(table_.heap_texts + 2U * (reached - 1U)), 0x0105, di);
        lamp(1, 3);
        w(table_.millions_timer) = 480;
        sweep(up, 10000, 13);
        award(30000);
    }
    if (hole_empties(ball, table_.heap_timer)) {
        send(ball, 144, 181, 30, 100);
        ball.lockout = 25;
        lamp(62, 2);
    }
}

// EP12 cs:253F, EP13 cs:237D. A ball locked here goes back to the lane.
void BumperValueRules::lock(SensorContext& ball) {
    if (hole_gives(ball, table_.lock_timer, table_.lock_lamp)) {
        if (b(table_.lock_ready) == 1) {
            lamp(16, 2);
            release_balls(ball);
            b(table_.lock_ready) = 0;
            b(table_.locked) = 0;
            message(table_.freed_text, 0x0101, 0x08c0);
            sweep(up, 5000, 13);
            award(50000);
        } else if (b(table_.lock_lit) != 1 || b(panel_.extra_balls) != 0) {
            lock_visit();
        } else {
            b(table_.lock_lit) = 0;
            lamp(15, 2);
            if (b(table_.locked) < 2) {
                b(table_.locked) += 1U;
                send(ball, 284, 336, 0, 0);
                b(table_.lock_timer) = 0;
                message(table_.locked_text, 0x0101, 0x0a00);
                ball.lockout = 30;
                sound(13);
                if (table_.lock_lamp != no_lamp) {
                    lamp(static_cast<std::size_t>(table_.lock_lamp), 2);
                }
                lamp(16, 2);
                ball_locked();
                return;
            }
            lamp(16, 3);
            b(table_.lock_ready) = 1;
        }
    }
    if (hole_empties(ball, table_.lock_timer)) {
        const auto& exit = table_.lock_exit;
        send(ball, exit[0], exit[1], exit[2], exit[3]);
        if (table_.lock_lamp != no_lamp) {
            lamp(static_cast<std::size_t>(table_.lock_lamp), 2);
        }
        ball.lockout = 15;
    }
}

void BumperValueRules::lock_visit() {
    if (w(table_.super_jackpot) == 1) {
        w(table_.super_jackpot) = 0;
        message(table_.super_text, 0x0101, 0x0280);
        award(50000000);
        echo_sweep(11000, 12, 9);
    } else {
        d(table_.bumper_value) += 10000;
        sound_now(14, 3000);
    }
}

// EP12 cs:2CBE, EP13 cs:2996. Three balls leave the lane one after the other.
void BumperValueRules::release_balls(SensorContext& ball) {
    b(table_.lock_lit + 1U) = 0;
    b(table_.lock_ready) = 0;
    b(table_.lock_lit) = 0;
    if (table_.release_lamp != no_lamp) {
        lamp(static_cast<std::size_t>(table_.release_lamp), 2);
    }
    const auto& rows = table_.release_rows;
    release_ball(*ball.physics, 0, 291, rows[0], -700);
    release_ball(*ball.physics, 1, 291, rows[1], -750);
    release_ball(*ball.physics, 2, 291, rows[2], -800);
    ball.lockout = 10;
    b(panel_.extra_balls) = 2;
    message(table_.release_text, 0x0100, 0x0a00);
    w(panel_.jackpot) = 1;
    lamp(0, 3);
}

void BumperValueRules::outlane(SensorContext& ball) {
    message(table_.outlane_text, 0x0101, 0x0640);
    award(500000);
    sound_now(table_.outlane_sound, 4000);
    ball.lockout = 15;
}

} // namespace epic::game
