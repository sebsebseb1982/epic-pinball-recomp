#include "game/ep11_rules.h"

#include "core/mz_image.h"
#include "game/classic_physics.h"

#include <algorithm>
#include <array>

namespace epic::game {
namespace {

constexpr std::array<BonusLine, 4> bonus_lines{{
    {0x05f2, 50000, 0x0671, 0x0687, 0x0640},  // Ramps, which nothing counts.
    {0x05f8, 50000, 0x06bc, 0x06d2, 0x0640},  // Hyperspace.
    {0x05f4, 250000, 0x068a, 0x06a0, 0x0640}, // Asteroid ramps.
    {0x05f6, 300000, 0x06a3, 0x06b9, 0x0640}, // Flybys.
}};

constexpr PanelLayout ep11_layout = [] {
    auto at = panel_layout<PanelLayout>(11, "EP11");
    at.ds_size = 19856;
    at.lamp_order_code = 0x464d;
    at.font_segment_code = 0x4c93;
    at.font8_code = 0x4cc9;
    at.font5_code = 0x4d61;
    at.font4_code = 0x4df9;
    at.effect = 0x0e8d;
    at.scratch = 0x0e93;
    at.velocity = 0x2ab5;
    at.wave = 0x2b6b;
    at.shake = 0x2b1b;
    at.sway = 0x2bc1;
    at.palette = 0x06d5;
    at.dot_color = 0x0039;
    at.marquee_frames = 0x0037;
    at.panel_age = 0x05ee;
    at.ground = 0x1e;
    at.score = 0x34ac;
    at.player_block = 0x34ab;
    at.player_block_size = 129;
    at.player_block_pointers = 0x352d;
    at.player = 0x373e;
    at.ball = 0x373d;
    at.balls = 0x3784;
    at.last_player = 0x05ed;
    at.ball_start_score = 0x0e87;
    at.score_dirty = 0x0035;
    at.lamps = 0x34b0;
    at.attract_lamps = 0x346d;
    at.queue = 0x0012;
    at.rate = 0x05be;
    at.now = 0x05c3;
    at.sweeps[0] = {0x05c0, 7, 1, 2000, 26000, 0x05c5, 0x05c7, false, true};
    at.sweeps[1] = {0x05c2, 15, 3, 1500, 17000, 0x05c7, 0x05c9, false, false, 0, 0x05c7};
    at.sweeps[2] = {0x05cf, 15, 3, -1000, 6000, 0x05d0, 0x05d2, true};
    at.sweeps[3] = {0x05c1, 15, 3, -1000, 5000, 0x05cb, 0, false, true, 0x05cd};
    at.hint = 0x003a;
    at.lane_rng = 0x0e86;
    at.mode = 0x32d6; // Nothing starts one.
    at.mode_seconds = 0x32cc;
    at.mode_frames = 0x32d0;
    at.scroll = 0x4ace;
    at.view_speed = 0x32b9;
    at.manual_scroll = 0x32c9;
    at.lowest_row = 0x050c;
    at.number = 0x32bb;
    at.bonus_total = 0x32d2;
    at.bonus_multiplier = 0x3501;
    at.prompt = {0x0cd7, 0x0007, 0x0640};
    at.prompt_color = 0x34;
    at.table_name = {0x055c, 0x0001, 0x0640};
    at.pause = {0x048d, 0x0100, 0x0780};
    at.try_again = {0x0d87, 0x0101, 0x0a00};
    at.shoot_again = {0x0d7b, 0, 0x0a00};
    at.game_over = {0x0d08, 0x0105, 0x0b40};
    at.tilt = {0x0db0, 0x0102, 0x0640};
    at.quit = {0x0df2, 0x0103, 0x0140};
    at.tracking = {0x0dfe, 0x0000, 0x03c0};
    at.tracking_keys = 0x0e12;
    at.music_on = 0x0e60;
    at.music_off = 0x0e69;
    at.no_music = 0x0e73;
    at.sound_on = 0x0e47;
    at.sound_off = 0x0e53;
    at.player_names = {0x02ad, 0x02b6, 0x02bf, 0x02c8};
    at.demo_text = {0x4d0b, 0x0100, 0x0140};
    at.demo_holds_plunger = true;
    at.ball_line = {0x0d91, 0x0200, 0x0222};
    at.ball_line_color = 0x24;
    at.panel_ball_digit = 0x0d96;
    at.panel_player_digit = 0x0da0;
    at.score_text = 0x2d4d;
    at.others_color = 0xf2;
    at.bonus_running = 0x05df;
    at.bonus_clock = 0x05fe;
    at.bonus_due = 0x05fc;
    at.last_ball_over = 0x0e43;
    at.grace = 0x04a2;
    at.grace_frames = 240;
    at.bonus_title = {0x0506, 0x0103, 0x0144};
    at.no_bonus = {0x05d4, 0x0101, 0x0640};
    at.multiplier_line = {0x0e29, 0x0101, 0x074e};
    at.multiplier_digit = 0x0e36;
    at.bonus_lines = bonus_lines;
    at.extra_balls = 0x048a;
    at.jackpot = 0x351c;
    at.extra_ball = 0x32cb;
    at.lanes = 0x34fb;
    at.lane_edges = {112, 135, 157};
    at.lane_sound = 9;
    at.bumper_lamps = 0x3740;
    return at;
}();

constexpr std::uint16_t extra_balls = ep11_layout.extra_balls;
constexpr std::uint16_t extra_ball = ep11_layout.extra_ball;
constexpr std::uint16_t jackpots = ep11_layout.jackpot;
constexpr std::uint16_t red_light_timer = 0x0600; // 10,000,000 in hyperspace.
constexpr std::uint16_t comet_timer = 0x0602;     // The flyby advances to the next planet.
constexpr std::uint16_t flyby_timer = 0x0604;     // The flyby gives a million.
constexpr std::uint16_t half_minute = 0x04ac;
constexpr std::uint16_t station_side = 0x352a;
constexpr std::uint16_t lanes_done = 0x3522;
constexpr std::uint16_t abyss_timer = 0x0e44;
constexpr std::uint16_t galaxy_timer = 0x0e45;
constexpr std::uint16_t gate_timer = 0x0e46;
constexpr std::uint16_t abyss_letters = 0x3517;
constexpr std::uint16_t galaxy_level = 0x3526;
constexpr std::uint16_t galaxy_texts = 0x056a;
constexpr std::uint16_t galaxy_points = 0x05ad;
constexpr std::uint16_t lock_open = 0x34f0;
constexpr std::uint16_t locked_balls = 0x3516;
constexpr std::uint16_t multiball_ready = 0x3528;
constexpr std::uint16_t targets_hit = 0x34f6; // Three.
constexpr std::uint16_t comet_lit = 0x351b;   // Otherwise the asteroid is.
constexpr std::uint16_t gate_open = 0x3514;
constexpr std::uint16_t mystery_lit = 0x3520;
constexpr std::uint16_t upper_jackpot = 0x351e;
constexpr std::uint16_t jackpot_value = 0x350c;
constexpr std::uint16_t asteroids = 0x3524;
constexpr std::uint16_t planet = 0x3503;
constexpr std::uint16_t million_lit = 0x3519;
constexpr std::uint16_t outlanes_lit = 0x350b;
constexpr std::uint16_t hyperspaces = 0x05f8;
constexpr std::uint16_t asteroid_ramps = 0x05f4;
constexpr std::uint16_t flybys = 0x05f6;

constexpr std::uint32_t lower_half = 64000; // Of the collision map.

} // namespace

Ep11Rules::Ep11Rules(const engine::PhysicsData& data, const core::MzImage& executable)
    : PanelRules(ep11_layout, data, executable) {
    const auto bytes = executable.bytes(executable.entry_cs(), 0x3fb9, 2U * gate_pixels_.size());
    for (std::size_t index = 0; index < gate_pixels_.size(); ++index) {
        gate_pixels_[index] = static_cast<std::uint16_t>(std::to_integer<unsigned>(bytes[2U * index]) |
                                                         (std::to_integer<unsigned>(bytes[2U * index + 1U]) << 8U));
    }
}

// cs:05A6..0620.
void Ep11Rules::frame_timers(ClassicPhysics& physics) {
    if (count_down(red_light_timer)) {
        lamp(31, 2);
    }
    if (count_down(comet_timer)) {
        lamp(34, 2);
    }
    if (count_down(flyby_timer) && w(million_lit) != 1) {
        lamp(32, 2);
    }
    w(half_minute) += 1;
    if (w(half_minute) >= 1200) {
        w(half_minute) = 0;
        w(station_side) = w(station_side) ^ 1U;
        lamp(29, static_cast<std::uint8_t>(2U - w(station_side)));
    }
    if (w(panel_.grace) != 0) {
        w(panel_.grace) -= 1;
    }
    PanelRules::frame_timers(physics);
}

bool Ep11Rules::shoot_again() {
    if (b(extra_ball) != 1) {
        return false;
    }
    b(extra_ball) = 0;
    lamps({51, 46, 47}, 2);
    return true;
}

// cs:302A and cs:4270: the last step pays ten times and says nine, a bug.
unsigned Ep11Rules::bonus_factor() const noexcept {
    const unsigned level = w(at_.bonus_multiplier);
    return level == 5 ? 6U : level == 6 ? 8U : level >= 7 ? 10U : level;
}

unsigned Ep11Rules::bonus_factor_shown() const noexcept { return std::min(bonus_factor(), 9U); }

void Ep11Rules::bonus_over() {
    lamp(40, 3);
    lamps({41, 42, 43, 44, 45}, 2);
}

// cs:0C21..0C42.
void Ep11Rules::left_lane(ClassicPhysics& physics) {
    lamps({31, 34, 32}, 2);
    w(red_light_timer) = 0;
    w(comet_timer) = 0;
    w(flyby_timer) = 0;
    set_gate(physics);
}

// cs:3FE7: the wall in front of the abyss.
void Ep11Rules::set_gate(ClassicPhysics& physics) {
    const std::uint8_t value = b(gate_open) == 1 ? 1 : 176;
    for (const auto pixel : gate_pixels_) {
        physics.write_collision_pixel(lower_half + pixel, value);
        physics.write_collision_pixel(lower_half + pixel + 320U, value);
    }
}

// cs:19CF.
void Ep11Rules::kicker(ClassicPhysics& physics, const std::size_t ball_index, const std::uint8_t contact) {
    tilted_kicker();
    if (bits16(physics.balls()[ball_index].y) >= 360) { // The slingshots only kick, and less.
        return;
    }
    if (bits16(physics.balls()[ball_index].y) >= 200) {
        add_score(5000);
        b(at_.score_dirty) = 1;
        sound(2);
        return;
    }
    const auto bumper = static_cast<std::uint8_t>(contact - 0xd0U);
    sound(0);
    flash_bumper(bumper);
    add_score(10000);
    b(at_.score_dirty) = 1;
}

// cs:1E9B. The upper level only has its ramps and exits, and tilting changes nothing there.
bool Ep11Rules::dispatch_sensor(SensorContext& ball) {
    const auto value = ball.value;
    if (value < 0xaa) {
        return false;
    }
    const bool upper = ball.layer == 1;
    const bool exits = value == 0xc7;
    if (upper ? !(exits || value == 0xc2 || value == 0xc3 || value == 0xc5 || value == 0xca || value == 0xcb)
              : ball.tilted && !(exits || value == 0xc9 || value == 0xcc || value == 0xcd)) {
        return false;
    }
    switch (value) {
        case 0xc1: top_lane(ball); break;
        case 0xc2: asteroid_ramp(ball); break;
        case 0xc3: hyperspace(ball); break;
        case 0xc4: gate_hole(ball); break;
        case 0xc5: flyby(ball); break;
        case 0xc6: galaxy_hole(ball); break;
        case 0xc7: abyss(ball); break;
        case 0xc8: one_way_wall(ball); break; // cs:2C25.
        case 0xc9: climb(ball); break;        // cs:1FA2.
        case 0xca:
        case 0xcb: come_down(ball); break; // cs:1FB5.
        case 0xcc: outlane(ball); break;
        case 0xcd: target(ball, 1); break;
        case 0xce: target(ball, 2); break;
        case 0xcf: target(ball, 3); break;
        default: return false;
    }
    return true;
}

// cs:2B3C.
void Ep11Rules::top_lane(SensorContext& ball) {
    if (!lane_completes(ball)) {
        return;
    }
    sweep(down, 10000, 7);
    w(lanes_done) = 1;
    lamp(33, 1);
    message(0x0a, 0x034a, 0x0007, 0x0a00);
}

// cs:1FF0. Five visits spell the word.
void Ep11Rules::abyss(SensorContext& ball) {
    if (hole_gives(ball, abyss_timer, 56) && !ball.tilted) {
        w(abyss_letters) += 1;
        const std::uint16_t letter = w(abyss_letters);
        lamp(letter + 34U, 3);
        const bool complete = letter >= 5;
        message(0x30, complete ? 0x04c7 : static_cast<std::uint16_t>(0x0302 + 2 * (letter - 1)), 0x0108, 0x0280);
        std::uint16_t text = 0x030b;
        if (complete) {
            text = 0x0322;
            w(abyss_letters) = 0;
            lamps({35, 36, 37, 38, 39}, 2);
            add_score(1970000);
            if (w(galaxy_level) != 3 && !(w(galaxy_level) == 2 && b(extra_ball) == 1)) {
                w(galaxy_level) += 1;
                lamp(50U - w(galaxy_level), 3);
                lamp(51U - w(galaxy_level), 1);
                if (w(galaxy_level) == 3) {
                    lamps({48, 49, 50}, 1);
                    lamp(51, 3);
                }
            }
        }
        b(panel_.dot_color) = 0x30;
        line(text, font5, 0x1567);
        b(panel_.dot_color) = 0xff;
        sweep(up, 10000, 13);
        award(30000);
    }
    if (hole_empties(ball, abyss_timer)) {
        send(ball, 23, 294, 150, -100);
        ball.lockout = 25;
        lamp(56, 2);
    }
}

// cs:215D.
void Ep11Rules::galaxy_hole(SensorContext& ball) {
    if (hole_gives(ball, galaxy_timer, 55, false)) {
        const std::uint32_t level = w(galaxy_level);
        if (ball.tilted) {
            // Nothing for it.
        } else if (level >= 3) {
            add_score(1000000);
            lamp(51, 1);
            if (b(extra_ball) != 1) {
                message(0x01, 0x0d70, 0x0107, 0x08c0);
                sound(13);
            }
            b(extra_ball) = 1;
            sweep(down, 10000, 7, 12);
            w(galaxy_level) = 2;
            lamp(51, 2);
            lamp(48, 3);
        } else {
            add_score(d(galaxy_points + 4U * level));
            message(w(galaxy_texts + 2U * level), 0x0107, 0x0780);
            refresh_score();
            echo_sweep(11000, 14, 15);
        }
    }
    if (hole_empties(ball, galaxy_timer)) {
        send(ball, 84, 236, 80, 200);
        ball.lockout = 15;
        lamp(55, 2);
    }
}

// cs:2295. A ball locked here goes back to the lane.
void Ep11Rules::gate_hole(SensorContext& ball) {
    if (hole_gives(ball, gate_timer, 54)) {
        if (b(lock_open) == 1 && b(extra_balls) == 0) {
            b(lock_open) = 0;
            lamp(17, 2);
            if (b(locked_balls) < 3) {
                b(locked_balls) += 1U;
                send(ball, 284, 336, 0, 0);
                b(gate_timer) = 0;
                message(0x02f6, 0x0101, 0x0a00);
                lamp(17, 2);
                ball.lockout = 30;
                sound(13);
                clear_targets();
                lamp(54, 2);
                return;
            }
            lamp(30, 3);
            message(0x02d1, 0x0001, 0x0a00);
            w(multiball_ready) = 1;
            sweep(up, 5000, 13);
            award(50000);
        } else {
            gate_hole_visit(ball);
        }
    }
    if (hole_empties(ball, gate_timer)) {
        send(ball, 204, 95, -30, 100);
        lamp(54, 2);
        ball.lockout = 15;
    }
}

// cs:231D.
void Ep11Rules::gate_hole_visit(SensorContext& ball) {
    if (w(mystery_lit) == 1) {
        w(mystery_lit) = 0;
        lamp(14, 2);
        message(0x0446, 0x0101, 0x0280);
        award(50000000);
        lamp(14, 2);
        echo_sweep(11000, 13, 10);
        return;
    }
    b(gate_open) ^= 1U;
    set_gate(*ball.physics);
    const bool open = b(gate_open) == 1;
    lamp(52, open ? 1 : 2);
    lamp(53, open ? 2 : 1);
    message(open ? 0x04d6 : 0x04ee, 0x0002, 0x0a00);
    echo_sweep(11000, 14, 10);
}

void Ep11Rules::clear_targets() {
    lamps({18, 19, 20}, 2);
    std::fill_n(ds().begin() + targets_hit - 1, 4, std::uint8_t{0});
}

// cs:2485.
void Ep11Rules::asteroid_ramp(SensorContext& ball) {
    if (ball.layer != 1) {
        ball.lockout = 1;
        return;
    }
    w(asteroid_ramps) += 1;
    ball.lockout = 15;
    if (w(jackpots) == 1) {
        take_jackpot(ball);
    } else if (b(comet_lit) == 1) {
        if (w(comet_timer) != 0) {
            w(red_light_timer) = 420;
            lamp(31, 3);
            message(0x35, 0x03bd, 0x0107, 0x0280);
            line(0x0380, font5, 0x1598);
            sweep(down, 13000, 9, 12);
            ball.lockout = 10;
        } else {
            w(comet_timer) = 360;
            lamp(34, 3);
            message(0x35, 0x03bd, 0x0107, 0x0280);
            line(0x03a8, font5, 0x1568);
            echo_sweep(11000, 15, 13);
        }
    } else {
        w(asteroids) += 1;
        message(0x54, 0x0338, 0x0002, 0x0a00);
        lamp(w(asteroids) + 5U, 3);
        if (w(asteroids) < 8) {
            sweep(up_slow, 8000, 17);
        } else {
            w(asteroids) = 0;
            lamps({6, 7, 8, 9, 10, 11, 12, 13}, 2);
            reach_planet(ball);
        }
    }
}

// cs:2524..2622: eight asteroids give what the planet offers.
void Ep11Rules::reach_planet(SensorContext& ball) {
    const auto offer = [this](const std::uint16_t name, const std::uint16_t what, const std::uint16_t di) {
        message(name, 0x0009, 0x0280);
        line(what, font5, di);
    };
    switch (w(planet)) {
        case 0:
            offer(0x03c3, 0x03c9, 0x141e);
            w(million_lit) = 1;
            lamp(32, 1);
            break;
        case 1:
            offer(0x03df, 0x03e5, 0x141e);
            b(outlanes_lit) = 3; // cs:2574, a bug: the left outlane looks at bit 4.
            lamps({46, 47}, 3);
            break;
        case 2:
            offer(0x03f7, 0x03ff, 0x141e);
            release_balls(ball);
            ball.lockout = 15;
            break;
        case 3:
            offer(0x0415, 0x041d, 0x1458);
            w(jackpots) = 1;
            w(upper_jackpot) = 1;
            lamps({0, 1}, 3);
            break;
        case 4:
            offer(0x042a, 0x042f, 0x145e);
            lamp(14, 3);
            w(mystery_lit) = 1;
            break;
        default:
            break;
    }
}

// cs:2825.
void Ep11Rules::take_jackpot(SensorContext& ball) {
    clear_mode();
    echo_sweep(11000, 15, 13);
    w(upper_jackpot) = 0;
    w(jackpots) = 0;
    lamps({1, 0}, 2);
    message(0x053c, 0x0101, 0x03c0);
    number(d(jackpot_value), 5);
    line(at_.number, font5, 0x1593);
    award(d(jackpot_value));
    ball.lockout = 15;
}

// cs:26CB.
void Ep11Rules::hyperspace(SensorContext& ball) {
    if (ball.layer != 1) {
        ball.lockout = 1;
        return;
    }
    w(flyby_timer) = 600;
    w(hyperspaces) += 1;
    if (w(million_lit) != 1) {
        lamp(32, 3);
    }
    if (w(upper_jackpot) == 1) {
        take_jackpot(ball);
    } else if (w(red_light_timer) != 0) {
        message(0x038d, 0x0109, 0x0a00);
        award(10000000);
        ball.lockout = 15;
        sweep(up, 10000, 16, 13);
    } else if (w(multiball_ready) == 1) {
        release_balls(ball);
        clear_targets();
        w(multiball_ready) = 0;
        lamp(30, 2);
        b(locked_balls) = 0;
        message(0x0493, 0x0101, 0x08c0);
        sweep(up, 7000, 14);
        b(at_.sweeps[down_echo].counter) = 0;
        award(50000);
    } else {
        b(panel_.dot_color) = 0x54; // It stays until the panel is back.
        message(0x0375, 0x0105, 0x0a00);
        sweep(up, 12000, 15, 17);
        ball.lockout = 10;
        if (w(station_side) == 1) {
            message(0x04a4, 0x0101, 0x0a00);
            award(500000);
        }
    }
}

// cs:28C3..29A4.
void Ep11Rules::target(SensorContext& ball, const std::uint8_t which) {
    lamp(which + 17U, 1);
    sound(1);
    ball.lockout = 5;
    auto& hit = b(targets_hit - 1U + which);
    if (hit == 1) {
        return;
    }
    hit = 1;
    b(comet_lit) ^= 1U;
    const bool comet = b(comet_lit) == 1;
    lamp(15, comet ? 2 : 1);
    lamp(16, comet ? 1 : 2);
    if (b(targets_hit) == 0 || b(targets_hit + 1U) == 0 || b(targets_hit + 2U) == 0) {
        message(comet ? 0x051f : 0x052c, 0x0101, 0x08c0);
        award(20000);
        return;
    }
    sound_now(8, 10000);
    if (b(lock_open) != 1) {
        b(lock_open) = 1;
        lamp(17, 3);
        message(0x02e2, 0x0101, 0x08c0);
    }
    award(60000);
}

// cs:29A5.
void Ep11Rules::flyby(SensorContext& ball) {
    if (ball.layer != 1) {
        ball.lockout = 1;
        return;
    }
    w(flybys) += 1;
    message(0x23, 0x0361, 0x0005, 0x0a00);
    sweep(up, 8000, 16);
    if (w(million_lit) == 1 || w(flyby_timer) != 0) {
        message(0x01, 0x043b, 0x0105, 0x0a00);
        award(1000000);
        sound_now(15, 9000);
    }
    if (w(comet_timer) != 0) {
        w(comet_timer) = 0;
        lamp(34, 2);
        if (w(planet) < 4) {
            w(planet) += 1;
            lamp(w(planet) + 20U, 1);
            lamp(w(planet) + 21U, 3);
            message(0x0398, 0x0107, 0x0280);
        }
    }
    if (w(lanes_done) == 1) {
        w(lanes_done) = 0;
        lamp(33, 2);
        if (w(at_.bonus_multiplier) < 7) {
            w(at_.bonus_multiplier) += 1;
            const std::uint16_t level = w(at_.bonus_multiplier);
            lamp(level + 38U, 1);
            if (level != 7) {
                lamp(level + 39U, 3);
            }
            message(0x01, 0x0d12, 0x0101, 0x0640);
        }
    }
    ball.lockout = 15;
}

// cs:2ABD.
void Ep11Rules::outlane(SensorContext& ball) {
    ball.lockout = 15;
    if ((b(outlanes_lit) & (ball.x < 145 ? 0x10U : 0x01U)) != 0) {
        message(0x28, 0x0d70, 0x0101, 0x08c0);
        b(extra_ball) = 1;
        b(outlanes_lit) = 0;
        return;
    }
    message(0x04ae, 0x0101, 0x0640);
    award(500000);
    sound_now(15, 9000);
}

// cs:2C75. Three balls leave the lane one after the other.
void Ep11Rules::release_balls(SensorContext& ball) {
    b(lock_open + 1U) = 0;
    b(lock_open + 2U) = 0;
    lamp(30, 2);
    b(lock_open) = 0;
    release_ball(*ball.physics, 0, 284, 336, -680);
    release_ball(*ball.physics, 1, 284, 316, -690);
    release_ball(*ball.physics, 2, 284, 296, -700);
    ball.lockout = 10;
    b(extra_balls) = 2;
    message(0x047b, 0x0100, 0x0a00);
    w(jackpots) = 1;
    lamp(0, 3);
}

} // namespace epic::game
