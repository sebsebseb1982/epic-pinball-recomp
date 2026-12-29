#include "game/ep4_rules.h"

#include "game/classic_physics.h"

#include <algorithm>

namespace epic::game {
namespace {

// Per-game bonus counters, cleared when the next ball leaves the lane.
constexpr std::uint16_t curves_seen = 0x081e;
constexpr std::uint16_t pit_visits = 0x0820;
constexpr std::uint16_t blowouts = 0x0822;
constexpr std::uint16_t finish_lines = 0x0824;

constexpr std::array<BonusLine, 4> bonus_lines{{
    {curves_seen, 50000, 0x0826, 0x083c, 0x3ea0},
    {pit_visits, 100000, 0x083f, 0x0855, 0x52a0},
    {blowouts, 200000, 0x0858, 0x086e, 0x66a0},
    {finish_lines, 300000, 0x0871, 0x0887, 0x7aa0},
}};

// The end of the first run is the note of the second.
enum Sweep : std::size_t { up_fast, up_slow, down, down_twice };
constexpr std::uint16_t up_fast_end = 0x05dd;

constexpr TableLayout ep4_layout = [] {
    TableLayout at;
    at.table = 4;
    at.name = "EP4";
    at.ds_size = 27968;
    at.lamp_order_code = 0x4506;
    at.font_segment_code = 0x4f4e;
    at.font8_code = 0x4f7e;
    at.font5_code = 0x4ffa;
    at.effect = 2733;
    at.scratch = 2739;
    at.velocity = 18229;
    at.wave = 18411;
    at.shake = 18331;
    at.sway = 18513;
    at.palette = 18869;
    at.text_color = {20, 63, 20};
    at.score = 0x5707;
    at.player_block = 0x5706;
    at.player_block_size = 116;
    at.player_block_pointers = 0x577b;
    at.player = 0x5958;
    at.ball = 0x5957;
    at.balls = 0x598b;
    at.last_player = 0x071a;
    at.scores_clock = 0x062d;
    at.between_balls = 0x070c;
    at.ball_start_score = 0x0aa7;
    at.score_dirty = 0x00c1;
    at.lamps = 0x570b;
    at.attract_lamps = 0x56c8;
    at.flash_slot = 0x595a;
    at.queue = 0x009e;
    at.rate = 0x05d4;
    at.now = 0x05d9;
    at.now_drops_queue = false;
    at.sweeps[up_fast] = {0x05d6, 7, 1, 2000, 26000, 0x05db, up_fast_end, false, true};
    at.sweeps[up_slow] = {0x05d8, 15, 3, 1500, 17000, up_fast_end, 0x05df, false, false, 0, up_fast_end};
    at.sweeps[down] = {0x05e5, 15, 3, -1000, 6000, 0x05e6, 0x05e8, true};
    at.sweeps[down_twice] = {0x05d7, 15, 3, -1000, 5000, 0x05e1, 0, false, true, 0x05e3};
    at.hint = 0x00c2;
    at.hint_limit = 30;
    at.lane_rng = 0x0aa6;
    at.mode = 0x5531;
    at.mode_seconds = 0x5529;
    at.scroll = 0x6a99;
    at.view_speed = 0x5516;
    at.manual_scroll = 0x5526;
    at.lowest_row = 0x041f;
    at.number = 0x5518;
    at.bonus_total = 0x552d;
    at.bonus_multiplier = 0x575d;
    at.prompt = {0x088a, 6, 0x9600};
    at.try_again = {0x09ad, 0x0108, 0x9600};
    at.shoot_again = {0x09a1, 0, 0xe164};
    at.press_enter = {0x070e, 0, 0xf564};
    at.game_over = {0x08bb, 0x0105, 0x7080};
    at.tilt = {0x09d0, 0x0102, 0xc800};
    at.quit = {0x0a12, 0x0103, 0x7d00};
    at.tracking = {0x0a1e, 0x0100, 0xc800};
    at.tracking_keys = 0x0a32;
    at.music_on = 0x0a80;
    at.music_off = 0x0a89;
    at.no_music = 0x0a93;
    at.sound_on = 0x0a67;
    at.sound_off = 0x0a73;
    at.scores_title = 0x0388;
    at.player_names = {0x038f, 0x0398, 0x03a1, 0x03aa};
    at.go_player_table = 0x05f3;
    at.large_score_di = 0x5ba4;
    at.demo_text = {0x6cbc, 0x0100, 0xe100};
    at.demo_holds_plunger = true;
    at.panel_ball = 0x09b7;
    at.panel_ball_digit = 0x09bd;
    at.panel_player = 0x09c1;
    at.panel_player_digit = 0x09c9;
    at.bonus_title = {0x0419, 0x0064, 0x2584};
    at.no_bonus = {0x05ea, 0x0100, 0x7080};
    at.multiplier_line = {0x0a49, 0, 0x965c};
    at.multiplier_digit = 0x0a56;
    at.bonus_total_di = 0xaf58;
    at.bonus_lines = bonus_lines;
    return at;
}();

// Per player.
constexpr std::uint16_t track_parts = 0x574b;     // Bit 0 the track, 1 and 2 the straights.
constexpr std::uint16_t finish_lit = 0x574c;
constexpr std::uint16_t races = 0x574d;
constexpr std::uint16_t ball_locked = 0x574f;
constexpr std::uint16_t mystery_bonus = 0x5751;
constexpr std::uint16_t lights = 0x5755;          // Six on the straight.
constexpr std::uint16_t multiplier = 0x575d;
constexpr std::uint16_t light_rounds = 0x575f;
constexpr std::uint16_t blowout_value = 0x5761;
constexpr std::uint16_t green_lights = 0x5765;    // 0 to 10.
constexpr std::uint16_t lock_lit = 0x5766;
constexpr std::uint16_t blowout_count = 0x5767;
constexpr std::uint16_t jackpot = 0x5769;
constexpr std::uint16_t pit_stops = 0x576f;
constexpr std::uint16_t straights_made = 0x5771;  // Bit 0 right, bit 1 left: the pit opens.
constexpr std::uint16_t lap_parts = 0x5772;       // Eight.
constexpr std::uint16_t laps = 0x5773;
constexpr std::uint16_t cars_passed = 0x5775;
constexpr std::uint16_t next_pit_stop = 0x5777;

// Per game.
constexpr std::uint16_t pit_open = 0x0425;
constexpr std::uint16_t speed = 0x0803;
constexpr std::uint16_t curve_timer = 0x081c;     // Set by the upper left flipper.
constexpr std::uint16_t multiball = 0x08fc;
constexpr std::uint16_t seconds_text = 0x0a58;
constexpr std::uint16_t from_straight = 0x0a62;
constexpr std::uint16_t upper_timer = 0x0a64;
constexpr std::uint16_t side_timer = 0x0a65;
constexpr std::uint16_t blowout_timer = 0x0a66;
constexpr std::uint16_t shoot_again_lit = 0x5528;

// Tables of the data segment.
constexpr std::uint16_t car_awards_low = 0x03e7;
constexpr std::uint16_t car_awards_high = 0x03f3;
constexpr std::uint16_t lap_texts = 0x0426;
constexpr std::uint16_t car_award_texts = 0x0691;
constexpr std::uint16_t car_texts = 0x071b;
constexpr std::uint16_t place_texts = 0x07a7;
constexpr std::uint16_t place_awards_low = 0x07f7;
constexpr std::uint16_t place_awards_high = 0x07fd;
constexpr std::uint16_t multiplier_texts = 0x08dd;
constexpr std::uint16_t mode_texts = 0x090c;

// Timed modes.
constexpr std::uint16_t jackpot_lit = 1;
constexpr std::uint16_t engine_tuneup = 2;
constexpr std::uint16_t tire_blowout = 3;
constexpr std::uint16_t refuel = 4;

constexpr std::uint8_t finish_lamp = 8; // Then the three laps' and the three places'.
constexpr std::uint8_t shoot_again_lamp = 45;
constexpr std::uint8_t blowout_lamp = 48;
constexpr std::uint8_t cars_lamp = 49;
constexpr std::uint8_t pit_lamp = 50;
constexpr std::uint8_t finish_hole_lamp = 51;
constexpr std::uint8_t curves_lamp = 52;

void hold(SensorContext& ball) noexcept {
    ball.writeback = 1;
    ball.vx = 0;
    ball.vy = 0;
}

void eject(SensorContext& ball, const std::int16_t x, const std::int16_t y, const std::int16_t vx,
           const std::int16_t vy) noexcept {
    ball.writeback = 1;
    ball.lockout = 15;
    ball.x = x;
    ball.y = y;
    ball.vx = vx;
    ball.vy = vy;
}

} // namespace

Ep4Rules::Ep4Rules(const engine::PhysicsData& data, const core::MzImage& executable)
    : TableRules(ep4_layout, data, executable) {}

void Ep4Rules::frame_counters(ClassicPhysics& physics) {
    TableRules::frame_counters(physics);
    if (w(curve_timer) != 0) {
        w(curve_timer) -= 1;
    }
}

// cs:3619.
void Ep4Rules::mode_timer(ClassicPhysics& physics) {
    static_cast<void>(physics);
    switch (mode_second()) {
        case ModeTick::none:
            break;
        case ModeTick::over:
            w(at_.mode) = 0;
            break;
        case ModeTick::second:
            digits(seconds_text, w(at_.mode_seconds));
            b(seconds_text + 2U) = 0;
            message(w(mode_texts + 2U * w(at_.mode)), 1, 0x0140);
            line(seconds_text, font8, 0x12c3);
            break;
    }
}

// cs:0A7E..0ADA. Two balls are down to one: the race goes on with the one that is left.
void Ep4Rules::slot_drained(ClassicPhysics& physics, const std::size_t slot) {
    auto drained = physics.balls()[slot];
    drained.layer = 0;
    if (b(multiball) == 1) {
        b(multiball) = 0;
        clear_mode();
        auto other = physics.balls()[1];
        if (slot == 0 && other.active == 1) {
            drained.active = 1;
            drained.x = other.x;
            drained.y = other.y;
            drained.vx = other.vx;
            drained.vy = other.vy;
            drained.layer = other.layer;
            other.active = 0;
            physics.set_ball(1, other);
        }
    }
    physics.set_ball(slot, drained);
}

void Ep4Rules::left_lane(ClassicPhysics& physics) {
    static_cast<void>(physics);
    lamps({30, 31, 32, 33, 34}, 1);
    message(0x05c3, 1, 0x1400); // THE RACE BEGINS!
}

// cs:3084.
void Ep4Rules::ball_ended(ClassicPhysics& physics) {
    for (const std::size_t slot : {0U, 1U}) {
        auto ball = physics.balls()[slot];
        ball.layer = 0;
        physics.set_ball(slot, ball);
    }
}

void Ep4Rules::tilt_penalty() { b(shoot_again_lit) = 0; }

bool Ep4Rules::shoot_again() {
    if (b(shoot_again_lit) != 1) {
        return false;
    }
    b(shoot_again_lit) = 0;
    lamp(shoot_again_lamp, 1);
    return true;
}

void Ep4Rules::ball_started(ClassicPhysics& physics) {
    static_cast<void>(physics);
    lamps({30, 31, 32, 33, 34}, 3);
}

void Ep4Rules::show_award(const std::uint32_t value, const std::size_t blanks, const std::uint16_t routine,
                          const std::uint16_t di) {
    number(value, blanks);
    line(at_.number, routine, di);
}

// cs:1A24..1B2B: the two upper bumpers raise the jackpot.
void Ep4Rules::kicker(ClassicPhysics& physics, const std::size_t ball_index, const std::uint8_t contact) {
    static_cast<void>(contact);
    const auto& ball = physics.balls()[ball_index];
    b(at_.score_dirty) = 1;
    if (bits16(ball.y) >= 200) {
        add_score(5000);
        sound(2);
        flash(bits16(ball.x) < 145 ? 46 : 47, 5);
        return;
    }
    sound(0);
    flash(bits16(ball.x) < 70 ? 0 : 1, 3);
    d(jackpot) += 1000000;
    add_score(50000);
    message(0x08fd, 1, 0x0f00);
    show_award(d(jackpot), 5, font5, 0x1e53);
}

// cs:1F60. The upper level only has its exits and the straights; a tilted ball only the
// ramp entrance and the holes.
bool Ep4Rules::dispatch_sensor(SensorContext& ball) {
    const auto value = ball.value;
    const bool live = ball.layer == 1 ? value == 0xca || value == 0xcc || value == 0xcf
                                      : !ball.tilted || value == 0xc9 || value == 0xcc || value == 0xcd;
    if (value >= 0xaa && live) {
        switch (value) {
            case 0xc7: green_light(ball); break;
            case 0xc8: race_track(ball); break;
            case 0xc9: ramp_entrance(ball); break;
            case 0xca: // cs:2091.
                if (ball.layer == 1) {
                    b(from_straight) = 0;
                    ball.layer = 0;
                    ball.lockout = 1;
                    if (bits16(ball.y) >= 200) {
                        hold(ball);
                    }
                }
                break;
            case 0xcb: light(ball); break;
            case 0xcc: upper_holes(ball); break;
            case 0xcd: side_holes(ball); break;
            case 0xce: blowout_hole(ball); break;
            case 0xcf: straights(ball); break;
            case 0xd0: // cs:2C82.
                message(0x03ff, 0x0101, 0x1900);
                award(500000);
                sound_now(15, 9000);
                ball.lockout = 15;
                break;
            default:
                if (value <= 0xc6) {
                    ball.lockout = 1;
                }
                break;
        }
    }
    check_goals();
    return true;
}

// cs:205F: the speed at the entrance of the left ramp shows on the table.
void Ep4Rules::ramp_entrance(SensorContext& ball) {
    ball.layer = 1;
    ball.lockout = 1;
    if (bits16(ball.x) <= 200 && ball.vy <= -20) {
        ball.lockout = 15;
        w(speed) = bits16(wrap_neg16(ball.vy));
        playfield_number(116, 83, w(speed) >> 1U, 3);
    }
}

// cs:20CB..21A2. All six raise the multiplier.
void Ep4Rules::light(SensorContext& ball) {
    const auto y = bits16(ball.y);
    const std::uint8_t index = y < 155 ? 0 : y < 168 ? 1 : y < 181 ? 2 : y < 194 ? 3 : y < 207 ? 4 : 5;
    if (b(lights + index) == 1) {
        ball.lockout = 1;
        return;
    }
    lamp(15U + index, 2);
    lamp(21U + index, 2);
    b(lights + index) = 1;
    const auto first = ds().begin() + lights;
    if (std::any_of(first, first + 6, [](const std::uint8_t state) { return state == 0; })) {
        add_score(10000);
    } else {
        for (std::uint8_t other = 0; other < 6; ++other) {
            b(lights + other) = 0;
            lamp(15U + other, 3);
            lamp(21U + other, 1);
        }
        add_score(1000000);
        w(light_rounds) += 1;
        b(lap_parts) |= 0x80U;
        if (w(multiplier) < 6) {
            w(multiplier) += 1;
            message(w(multiplier_texts + 2U * w(multiplier)), 0x0101, 0x0c80);
            line(0x08c5, font5, 0x2316);
        }
    }
    refresh_score();
    sound(1);
    ball.lockout = 1;
}

// cs:21A5..2421: the finish line on the left, the cars to pass on the right.
void Ep4Rules::upper_holes(SensorContext& ball) {
    ball.layer = 0;
    if (b(upper_timer) == 0) {
        sound(11);
        b(upper_timer) = 90;
        if (bits16(ball.x) < 140) {
            lamp(finish_hole_lamp, 2);
            ball.writeback = 1;
            ball.x = 27;
            ball.y = 187;
            w(finish_lines) += 1;
            b(lap_parts) |= 2U;
        } else {
            lamp(cars_lamp, 2);
            b(lap_parts) |= 1U;
        }
    }
    while (--b(upper_timer) == 85) {
        if (ball.tilted) {
            continue;
        }
        if (bits16(ball.x) <= 140) {
            finish_line();
            continue;
        }
        w(cars_passed) += 1;
        bool award_due = w(cars_passed) > 8;
        if (!award_due && b(shoot_again_lit) == 1) {
            w(cars_passed) = 9;
            award_due = true;
        }
        std::uint16_t text = 0x0792; // 1 OF 8 FOR EXTRABALL
        if (!award_due) {
            b(text) = static_cast<std::uint8_t>(w(cars_passed) + '0');
            sweep(up_slow, 10000, 9);
            if (w(cars_passed) == 8) {
                b(shoot_again_lit) = 1;
                lamp(shoot_again_lamp, 3);
                message(0x0996, 0x0101, 0x1900);
                sweep(up_fast, 10000, 13);
                continue;
            }
        } else {
            const std::uint32_t round = std::min(static_cast<unsigned>(w(cars_passed) - 1U) >> 3U, 5U);
            text = w(car_texts + 2U * round);
            b(text) = static_cast<std::uint8_t>(((w(cars_passed) - 1U) & 7U) + '1');
            if (b(text) >= '8') {
                text = w(car_award_texts + 2U * round);
                // cs:2332..2342, a bug: both halves go to the low word of the score, and the
                // panel shows that word twice until the next refresh.
                const std::uint32_t sum = w(at_.score) + std::uint32_t{w(car_awards_low + 2U * round)};
                w(at_.score) = static_cast<std::uint16_t>(sum + (sum >> 16U) + w(car_awards_high + 2U * round));
                refresh_score(w(at_.score) * 0x10001U);
            }
        }
        message(text, 1, 0x1900);
    }
    if (b(upper_timer) != 0) {
        hold(ball);
        ball.lockout = 1;
        return;
    }
    sound(11);
    if (bits16(ball.x) > 140) {
        eject(ball, 234, 27, -80, 0);
        lamp(cars_lamp, 1);
    } else {
        eject(ball, 28, 191, 0, 30);
        lamp(finish_hole_lamp, 1);
    }
}

void Ep4Rules::finish_line() {
    if (b(from_straight) == 1) {
        b(from_straight) = 0;
    } else if (b(finish_lit) != 0) {
        place_in_race();
    } else {
        message(0x03ff, 0x0106, 0x1900);
        award(500000);
        sweep(up_slow, 10000, 13);
    }
}

// cs:2396..2421: third, second, then first at every race.
void Ep4Rules::place_in_race() {
    b(finish_lit) = 0;
    b(track_parts) = 0;
    lamps({8, 9, 10, 11}, 1);
    sweep(up_fast, 4000, 8);
    w(races) += 1;
    const std::uint32_t place = std::min<std::uint16_t>(w(races), 3);
    lamp(15U - place, 2);
    const std::uint32_t entry = 2U * (place - 1U);
    message(w(place_texts + entry), 0x0103, 0x12c0);
    award(w(place_awards_low + entry) | (static_cast<std::uint32_t>(w(place_awards_high + entry)) << 16U));
}

// cs:2424..284C: the pit on the left, the curves on the right.
void Ep4Rules::side_holes(SensorContext& ball) {
    if (b(side_timer) == 0) {
        sound(11);
        b(side_timer) = 90;
        if (bits16(ball.x) < 200) {
            lamp(pit_lamp, 2);
            b(lap_parts) |= 4U;
            w(pit_visits) += 1;
        } else {
            lamp(curves_lamp, 2);
            w(curves_seen) += 1;
            b(lap_parts) |= 8U;
        }
    }
    while (--b(side_timer) == 85) {
        if (ball.tilted) {
            continue;
        }
        if (bits16(ball.x) <= 200) {
            pit_stop();
        } else if (curves(ball)) {
            return;
        }
    }
    if (b(side_timer) != 0) {
        hold(ball);
        ball.lockout = 1;
        return;
    }
    sound(11);
    eject(ball, 133, 110, 25, 150);
    lamps({curves_lamp, pit_lamp}, 1);
}

// cs:262F..284C.
void Ep4Rules::pit_stop() {
    if (b(multiball) == 1) {
        message(0x04ce, 0x0101, 0x12c0);
        clear_mode();
        award(d(jackpot));
        b(multiball) = 0;
        show_award(d(jackpot), 4, font5, 0x2986);
        sweep(down, 26000, 7, 12);
        return;
    }
    if (w(at_.mode) == refuel) {
        add_score(15000000);
        clear_mode();
        message(0x0684, 1, 0x0c80);
        b(next_pit_stop) = 1;
        sweep(down, 26000, 7, 12);
        return;
    }
    if (w(pit_stops) == 0) {
        message(0x0638, 1, 0x12c0);
        award(500000);
        sound_now(13, 6000);
        return;
    }
    if (b(pit_open) != 1) {
        b(pit_open) = 0;
        message(0x0501, 1, 0x12c0);
        sound_now(13, 6000);
        return;
    }
    lamp(4, 1);
    b(pit_open) = 0;
    message(0x062f, 0x0103, 0x12c0);
    w(at_.mode_seconds + 2U) = 0xffd8; // 100 frames for the first second.
    b(straights_made) = 0;
    sweep(down, 10000, 7);
    if (w(pit_stops) <= 3) {
        w(at_.mode) = static_cast<std::uint16_t>(w(pit_stops) + 1U);
        w(at_.mode_seconds) = 15;
        return;
    }
    message(0x040b, 1, 0x1900);
    add_score(d(mystery_bonus));
    show_award(d(mystery_bonus), 4, font8, 0x296f);
    refresh_score();
    w(pit_stops) = 0;
    lamps({5, 6, 7}, 1);
    b(next_pit_stop) = 1;
}

// cs:24E9..262C. With the lock lit, the first ball stays and the second one frees it.
bool Ep4Rules::curves(SensorContext& ball) {
    message(0x07df, 1, 0x1900);
    const bool lit = b(lock_lit) == 1;
    if (lit) {
        lamp(2, 1);
        b(lock_lit) = 0;
    }
    auto& physics = *ball.physics;
    auto first = physics.balls()[0];
    auto second = physics.balls()[1];
    if (!lit || (first.active != 0 && second.active != 0)) {
        if (w(curve_timer) == 0) {
            award(100000);
        } else {
            message(0x0702, 0x0101, 0x0c80);
            award(2000000);
            sweep(up_fast, 4000, 9);
        }
        return false;
    }
    first.active = 1;
    first.x = 284;
    first.y = 336;
    first.vx = 0;
    b(side_timer) = 0;
    if (b(ball_locked) == 1) {
        b(ball_locked) = 0;
        first.vy = -300;
        second.active = 1;
        second.x = 197;
        second.y = 18;
        second.vx = 150;
        second.vy = -100;
        ball.lockout = 20;
        message(0x065d, 1, 0x0c80);
        w(at_.mode) = jackpot_lit;
        w(at_.mode_seconds) = 45;
        w(at_.mode_seconds + 2U) = 0xffd8;
        b(multiball) = 1;
    } else {
        b(ball_locked) = 1;
        first.vy = 0;
        first.layer = 0;
        second.active = 0;
        ball.lockout = 15;
        message(0x064f, 0x0101, 0x6400);
    }
    physics.set_ball(0, first);
    physics.set_ball(1, second);
    lamps({curves_lamp, pit_lamp}, 1);
    return true;
}

// cs:284F..2A54.
void Ep4Rules::blowout_hole(SensorContext& ball) {
    if (b(blowout_timer) == 0) {
        sound(11);
        b(lap_parts) |= 0x10U;
        w(blowouts) += 1;
        b(blowout_timer) = 90;
        lamp(blowout_lamp, 2);
    }
    while (--b(blowout_timer) == 85) {
        if (b(multiball) == 1) {
            sweep(up_fast, 5000, 13);
            message(0x04d8, 0x0101, 0x12c0);
            clear_mode();
            add_score(2U * d(jackpot));
            show_award(2U * d(jackpot), 4, font5, 0x2986);
            refresh_score();
            b(multiball) = 0;
        } else if (w(at_.mode) == tire_blowout) {
            add_score(10000000);
            clear_mode();
            message(0x0676, 1, 0x0c80);
            b(next_pit_stop) = 1;
            sweep(down, 13000, 9, 12);
        } else {
            sweep(up_slow, 8000, 15);
            w(blowout_count) += 1;
            d(mystery_bonus) += 1000000;
            d(blowout_value) = w(blowout_count) * 100000U;
            message(0x04e7, 1, 0x12c0);
            add_score(d(blowout_value));
            show_award(d(blowout_value), 10, font8, 0x295e);
            refresh_score();
        }
    }
    if (b(blowout_timer) != 0) {
        hold(ball);
        ball.lockout = 1;
        return;
    }
    sound(11);
    eject(ball, 197, 18, 150, -100);
    lamp(blowout_lamp, 1);
}

// cs:2A57..2B03: one lamp a pass, all of them for the eleventh.
void Ep4Rules::green_light(SensorContext& ball) {
    b(green_lights) = static_cast<std::uint8_t>(b(green_lights) + 1U);
    ball.lockout = 15;
    if (b(green_lights) < 11) {
        lamp(34U + b(green_lights), 1);
        message(0x04bd, 1, 0x12c0);
        sound_now(12, 9000);
        return;
    }
    b(green_lights) = 0;
    for (std::uint8_t slot = 35; slot < 45; ++slot) {
        lamp(slot, 2);
    }
    message(0x04a7, 1, 0x12c0);
    award(5000000);
    sweep(up_fast, 9000, 9);
}

// cs:2B06..2C7F.
void Ep4Rules::straights(SensorContext& ball) {
    if (bits16(ball.x) >= 140) {
        b(lap_parts) |= 0x20U;
        b(track_parts) |= 2U;
        b(straights_made) |= 1U;
        const auto& run = at_.sweeps[down_twice];
        b(run.counter) = 1;
        w(run.step_sound) = 15;
        w(run.echo_sound) = 13;
        ball.lockout = 3;
        return;
    }
    b(track_parts) |= 4U;
    b(lap_parts) |= 0x40U;
    b(from_straight) = 1;
    b(straights_made) |= 2U;
    struct Pace {
        std::uint16_t below;
        std::uint16_t rate;
        std::uint16_t text;
    };
    constexpr std::array<Pace, 6> paces{{
        {200, 14000, 0x051e},
        {300, 14000, 0x0533},
        {400, 13000, 0x053e},
        {440, 12000, 0x055a},
        {460, 10000, 0x0572},
        {480, 9000, 0x0588},
    }};
    std::uint16_t rate = 20000;
    std::uint16_t text = 0x066b; // TUNE UP-5M
    if (w(at_.mode) == engine_tuneup) {
        add_score(5000000);
        clear_mode();
        b(next_pit_stop) = 1;
        sweep(up_fast, 14000, 15);
    } else if (const auto pace = std::find_if(paces.begin(), paces.end(),
                                              [this](const Pace& value) { return w(speed) < value.below; });
               pace != paces.end()) {
        rate = pace->rate;
        text = pace->text;
    } else {
        text = 0x05a4; // BURNING DOWN THE FINAL STRETCH
        rate = 8000;
        if (b(lock_lit) != 1) {
            rate = 6000;
            const auto& balls = ball.physics->balls();
            if (balls[0].active == 0 || balls[1].active == 0) {
                lamp(2, 3);
                b(lock_lit) = 1;
                text = b(ball_locked) == 1 ? 0x0473 : 0x048c;
            }
        }
    }
    sweep(up_slow, rate, 6);
    message(text, 11, 0x2580);
    const std::uint32_t points = (w(speed) >> 1U) * 10000U;
    int passes = from_bits16(w(multiplier));
    do {
        add_score(points);
    } while (--passes > 0);
    refresh_score();
    ball.lockout = 15;
}

// cs:2CB8: the track above, a one-way post below.
void Ep4Rules::race_track(SensorContext& ball) {
    if (bits16(ball.y) >= 200) {
        if (ball.vx >= 0) {
            ball.writeback = 1;
            ball.vx = wrap_neg16(ball.vx);
            ball.x = wrap_sub16(ball.x, 1);
            ball.y = wrap_sub16(ball.y, 1);
        }
        ball.cooldown = 2;
        return;
    }
    message(ball.vx < 0 ? 0x03b7 : 0x03cb, 1, 0x12c0);
    b(track_parts) |= 1U;
    ball.cooldown = 10;
    ball.lockout = 10;
    sound_now(15, 15000);
}

// cs:2D1C..2E04, after every sensor.
void Ep4Rules::check_goals() {
    if (b(lap_parts) == 0xff) {
        b(lap_parts) = 0;
        w(laps) += 1;
        const std::uint32_t lap = std::min<std::uint16_t>(w(laps), 3);
        lamp(26U + lap, 2);
        message(w(lap_texts + 2U * (lap - 1U)), 0x0101, 0x12c0);
        award(lap * 10000000U);
    }
    if (b(straights_made) == 3) {
        b(pit_open) = 1;
        b(straights_made) = 0;
        lamp(5U + std::min<std::uint16_t>(w(pit_stops), 3), 2);
        lamp(4, 3);
        if (b(next_pit_stop) == 1) {
            b(next_pit_stop) = 0;
            w(pit_stops) += 1;
        }
    }
    if (b(track_parts) == 7 && b(finish_lit) != 1) {
        b(finish_lit) = 1;
        lamps({11, finish_lamp, 9, 10}, 3);
        message(0x0805, 1, 0x12c0);
    }
}

} // namespace epic::game
