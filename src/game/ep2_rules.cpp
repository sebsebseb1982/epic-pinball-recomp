#include "game/ep2_rules.h"

#include "game/classic_physics.h"

#include <algorithm>

namespace epic::game {
namespace {

// Per-game bonus counters, cleared when the next ball leaves the lane.
constexpr std::uint16_t color_advances = 0x0169;
constexpr std::uint16_t target_banks = 0x016b;
constexpr std::uint16_t sky_ramps = 0x016d;
constexpr std::uint16_t rainbow_lanes = 0x016f;

constexpr std::array<BonusLine, 4> bonus_lines{{
    {color_advances, 250000, 0x0430, 0x0446, 0x3e94},
    {target_banks, 100000, 0x0449, 0x045f, 0x5294},
    {sky_ramps, 25000, 0x0462, 0x0478, 0x6694},
    {rainbow_lanes, 50000, 0x047b, 0x0491, 0x7a94},
}};

// The runs share a word: the end of the first one is the note of the second.
enum Sweep : std::size_t { up_fast, up_slow, down };

constexpr TableLayout ep2_layout = [] {
    TableLayout at;
    at.table = 2;
    at.name = "EP2";
    at.ds_size = 25952;
    at.lamp_order_code = 0x49e7;
    at.font_segment_code = 0x53e1;
    at.font8_code = 0x5411;
    at.font5_code = 0x548d;
    at.effect = 0x0a1f;
    at.scratch = 0x0a25;
    at.velocity = 0x426f;
    at.wave = 0x4325;
    at.shake = 0x42d5;
    at.sway = 0x438b;
    at.palette = 0x44ef;
    at.score = 0x5305;
    at.player_block = 0x5304;
    at.player_block_size = 117;
    at.player_block_pointers = 0x537a;
    at.player = 0x555b;
    at.ball = 0x555a;
    at.balls = 0x558e;
    at.last_player = 0x00a6;
    at.scores_clock = 0x00a4;
    at.between_balls = 0x0713;
    at.ball_start_score = 0x0a18;
    at.score_dirty = 0x0173;
    at.lamps = 0x5309;
    at.attract_lamps = 0x5202;
    at.show_lists = 0x5244;
    at.show_index = 0x5240;
    at.show_frames = 0x5242;
    at.flash_slot = 0x555d;
    at.queue = 0x00e9;
    at.rate = 0x04b3;
    at.now = 0x04b7;
    at.sweeps[up_fast] = {0x04b5, 7, 3, 2000, 24000, 0x04b9, 0x04bb, true};
    at.sweeps[up_slow] = {0x04b6, 31, 3, 2000, 16000, 0x04bb, 0x04bd, false};
    at.sweeps[down] = {0x04bf, 15, 3, -1000, 6000, 0x04c0, 0x04c2, true};
    at.hint = 0x0174;
    at.hint_limit = 32;
    at.sensors_need_ball_pixels = true;
    at.lane_rng = 0x0a15;
    at.skill_lane = 0x0a16;
    at.mode = 0x506b;
    at.mode_seconds = 0x5063;
    at.scroll = 0x62be;
    at.view_speed = 0x5050;
    at.manual_scroll = 0x5060;
    at.lowest_row = 0x078d;
    at.number = 0x5052;
    at.bonus_total = 0x5067;
    at.bonus_multiplier = 0x535a;
    at.prompt = {0x07e1, 6, 0x7080};
    at.prompt_lamp = 12;
    at.launch = {0x0714, 1, 0x0c80};
    at.try_again = {0x091b, 0x0108, 0x9600};
    at.shoot_again = {0x090f, 0, 0xe100};
    at.press_enter = {0x0098, 0, 0xf55a};
    at.game_over = {0x0812, 0x0105, 0x7080};
    at.tilt = {0x093e, 0x0102, 0xc800};
    at.quit = {0x0980, 0x0103, 0xc800};
    at.tracking = {0x098c, 0x0100, 0xc800};
    at.tracking_keys = 0x09a0;
    at.music_on = 0x09ea;
    at.music_off = 0x09f3;
    at.no_music = 0x09fd;
    at.sound_on = 0x09d1;
    at.sound_off = 0x09dd;
    at.scores_title = 0x010d;
    at.player_names = {0x0114, 0x011d, 0x0126, 0x012f};
    at.go_player_table = 0x00a7;
    at.large_score_di = 0x5bb0;
    at.demo_text = {0x64e1, 0x0100, 0xe100};
    at.panel_ball = 0x0925;
    at.panel_ball_digit = 0x092b;
    at.panel_player = 0x092f;
    at.panel_player_digit = 0x0937;
    at.bonus_title = {0x0736, 0x0064, 0x2576};
    at.no_bonus = {0x0620, 0x0100, 0x7076};
    at.multiplier_line = {0x09b7, 0, 0xaa66};
    at.multiplier_digit = 0x09be;
    at.bonus_total_di = 0xc340;
    at.bonus_lines = bonus_lines;
    return at;
}();

// Per player.
constexpr std::uint16_t bullseye = 0x5347;       // Lights the green one, then two once it is hit.
constexpr std::uint16_t inlane_count = 0x5349;   // Three light the kickback.
constexpr std::uint16_t color = 0x534a;          // 0 to 5: white, blue, green, yellow, orange, red.
constexpr std::uint16_t rabbit_foot = 0x534c;    // Found: the treasure hole gives a random award.
constexpr std::uint16_t cave_lit = 0x534d;
constexpr std::uint16_t skill_value = 0x534e;
constexpr std::uint16_t targets = 0x5352;        // Two on the left, two on the right.
constexpr std::uint16_t lock_lit = 0x5358;
constexpr std::uint16_t multiplier = 0x535a;
constexpr std::uint16_t rainbow_done = 0x535c;
constexpr std::uint16_t locks = 0x535d;          // The lock that is or was lit: 1 to 3.
constexpr std::uint16_t jackpot = 0x535e;
constexpr std::uint16_t ramps_made = 0x5362;
constexpr std::uint16_t banks_made = 0x5363;     // Bit 0 right, bit 1 left.
constexpr std::uint16_t treasure_seen = 0x5364;
constexpr std::uint16_t bumper_value = 0x5365;
constexpr std::uint16_t kickback = 0x5369;
constexpr std::uint16_t ramp_value = 0x536b;
constexpr std::uint16_t spin_value = 0x536f;
constexpr std::uint16_t extra_ball_lane = 0x5373;
constexpr std::uint16_t jackpot_lit = 0x5374;
constexpr std::uint16_t lanes = 0x5375;

// Per game.
constexpr std::uint16_t orbit_timer = 0x010c;    // Frames left to finish a rainbow lane.
constexpr std::uint16_t award_draw = 0x0168;     // 0 to 99, counts frames.
constexpr std::uint16_t multiball = 0x0171;      // The physics clears it when one ball is left.
constexpr std::uint16_t treasure_paid = 0x0172;
constexpr std::uint16_t award_text = 0x0629;
constexpr std::uint16_t orbit_halves = 0x073c;
constexpr std::uint16_t leprechauns = 0x073d;
constexpr std::uint16_t caught = 0x075c;         // Bits 0 to 2.
constexpr std::uint16_t hunt_frames = 0x075d;
constexpr std::uint16_t hunted = 0x075f;         // The flashing bullseye: 1 to 3.
constexpr std::uint16_t treasure_timer = 0x09cc;
constexpr std::uint16_t cave_timer = 0x09cd;
constexpr std::uint16_t spinner_pause = 0x0a10;
constexpr std::uint16_t spinner_half = 0x0a11;
constexpr std::uint16_t spinner_speed = 0x0a12;
constexpr std::uint16_t spinner_steps = 0x0a14;
constexpr std::uint16_t shoot_again_lit = 0x5062;

// Timed modes.
constexpr std::uint16_t super_spins = 1;
constexpr std::uint16_t light_the_jackpot = 2;
constexpr std::uint16_t super_bumpers = 3;
constexpr std::uint16_t super_targets = 4;

constexpr std::array<std::uint8_t, 3> hunt_lamps{14, 40, 44};
constexpr std::uint8_t green_lamp = 14;
constexpr std::uint8_t treasure_lamp = 35;
constexpr std::uint8_t shoot_again_lamp = 48;

void hold(SensorContext& ball) noexcept {
    ball.writeback = 1;
    ball.vx = 0;
    ball.vy = 0;
}

} // namespace

Ep2Rules::Ep2Rules(const engine::PhysicsData& data, const core::MzImage& executable)
    : TableRules(ep2_layout, data, executable) {}

void Ep2Rules::frame_start(ClassicPhysics& physics) {
    TableRules::frame_start(physics);
    show_next_hint(); // cs:04AB, before the waiting screens here.
    waiting_screens();
}

void Ep2Rules::frame_timers(ClassicPhysics& physics) { static_cast<void>(physics); }

void Ep2Rules::frame_counters(ClassicPhysics& physics) {
    TableRules::frame_counters(physics);
    b(award_draw) = static_cast<std::uint8_t>((b(award_draw) + 1U) % 100U);
}

// cs:09D1..0A3F.
void Ep2Rules::mode_timer(ClassicPhysics& physics) {
    static_cast<void>(physics);
    if (b(orbit_timer) != 0 && --b(orbit_timer) == 0) {
        b(orbit_halves) = 0;
    }
    switch (mode_second()) {
        case ModeTick::none:
            break;
        case ModeTick::second:
            digits(0x09c0, w(at_.mode_seconds));
            b(0x09c2) = 0;
            message(w(0x0866U + 2U * w(at_.mode)), 1, 0x0140);
            line(0x09c0, font8, 0x12c3);
            break;
        case ModeTick::over:
            if (w(at_.mode) == super_spins) {
                lamp(30, 1);
            }
            w(at_.mode) = 0;
            break;
    }
    if (w(hunt_frames) != 0) {
        w(hunt_frames) -= 1;
        if (w(hunt_frames) == 0) {
            lamp(hunt_lamps[b(hunted) == 1 ? 0U : b(hunted) == 2 ? 1U : 2U], 1);
        }
    }
}

// cs:1112..1164.
void Ep2Rules::flippers_pressed() { lane_change(lanes, 10); }

// cs:35FB..3636.
void Ep2Rules::ball_ended(ClassicPhysics& physics) {
    b(hunted) = 0;
    b(caught) = 0;
    w(hunt_frames) = 0;
    lamps({40, 44, 14}, 1);
    w(leprechauns) = 0;
    w(spinner_speed) = 0;
    w(at_.show_frames) = 0;
    auto first = physics.balls()[0];
    first.layer = 1;
    physics.set_ball(0, first);
    auto second = physics.balls()[1];
    second.layer = 0;
    physics.set_ball(1, second);
}

void Ep2Rules::tilt_penalty() {
    b(shoot_again_lit) = 0;
    lamp(shoot_again_lamp, 1);
}

bool Ep2Rules::shoot_again() {
    if (b(shoot_again_lit) != 1) {
        return false;
    }
    tilt_penalty();
    return true;
}

// cs:386A..38C1.
void Ep2Rules::ball_started(ClassicPhysics& physics) {
    static_cast<void>(physics);
    d(at_.bonus_total) = 0;
    w(at_.skill_lane) = b(at_.lane_rng);
    lamp(b(at_.lane_rng) + 10U, 3);
    start_show(2, 100);
    w(at_.scores_clock) = 150;
    w(multiplier) = 1;
    lamp(3, 2);
    lamps({4, 5, 6, 7}, 1);
}

// cs:A416 is called twice per half-turn, for the original's two pages: only the first call
// moves on to the next frame.
void Ep2Rules::turn_spinner() {
    if (!spinner_second_half_) {
        spinner_frame_ = static_cast<std::uint8_t>((spinner_frame_ + 1U) % 6U);
    }
    spinner_second_half_ = !spinner_second_half_;
    set_animation(0, spinner_frame_);
}

void Ep2Rules::spinner_award() {
    if (++b(spinner_steps) < 6) {
        return;
    }
    b(spinner_steps) = 0;
    sound(0x10);
    award(w(at_.mode) == super_spins ? 300000U : static_cast<std::uint32_t>(d(spin_value)));
}

// cs:1233..1305.
void Ep2Rules::before_scan(ClassicPhysics& physics) {
    static_cast<void>(physics);
    if (b(spinner_half) == 1) {
        turn_spinner();
        b(spinner_half) = 0;
        spinner_award();
    }
    if (w(spinner_speed) == 0) {
        return;
    }
    w(spinner_speed) -= 1;
    const unsigned speed = w(spinner_speed) >> 5U;
    if (speed > 9) {
        turn_spinner();
        turn_spinner();
        spinner_award();
        return;
    }
    if (++b(spinner_pause) >= 9U - speed) {
        turn_spinner();
        b(spinner_half) = 1;
        b(spinner_pause) = 0;
    }
}

// cs:1B47..1BE5.
void Ep2Rules::kicker(ClassicPhysics& physics, const std::size_t ball_index, const std::uint8_t contact) {
    const auto& ball = physics.balls()[ball_index];
    b(at_.score_dirty) = 1;
    if (bits16(ball.y) >= 200) {
        add_score(5000);
        sound(2);
        flash(bits16(ball.x) < 145 ? 53 : 54, 5);
        return;
    }
    sound(0);
    flash(contact == 0xcf ? 2 : bits16(ball.x) < 146 ? 0 : 1, 3);
    add_score(w(at_.mode) == super_bumpers ? 300000U : static_cast<std::uint32_t>(d(bumper_value)));
}

// cs:1FDA..2014. The upper level only has the ramp exits and entrances, and a tilted ball
// only those and the holes that would keep it.
bool Ep2Rules::dispatch_sensor(SensorContext& ball) {
    const bool ramp = ball.value >= 0xd0 && ball.value <= 0xd2;
    const bool live = ball.layer == 1 ? ramp : ball.value == 0xd2 || ball.value == 0xb1 || !ball.tilted;
    if (ball.value >= 0xaa && live) {
        switch (ball.value) {
            case 0xb0: sky_ramp(ball); break;
            case 0xb1: upper_holes(ball); break;
            case 0xb2: bullseyes(ball); break;
            case 0xb3:
                if (bits16(ball.y) < 200) { // cs:2CFB, the spinner.
                    w(spinner_speed) = bits16(ball.vy >= 0 ? ball.vy : wrap_neg16(ball.vy));
                    ball.lockout = 3;
                } else {
                    drop_target(ball, 0);
                }
                break;
            case 0xb4: drop_target(ball, 1); break;
            case 0xce:
            case 0xcf: ball.lockout = 1; break;
            case 0xd0: outlanes(ball); break;
            case 0xd1: ramp_exits(ball); break;
            case 0xd2:
                if (bits16(ball.y) <= 190) { // cs:2BC5.
                    ball.layer = 1;
                    ball.lockout = 1;
                } else {
                    sky_ramp(ball);
                }
                break;
            default:
                if (ball.value >= 0xf0) {
                    ball.lockout = 1;
                }
                break;
        }
    }
    color_mode(ball);
    return true;
}

// cs:20D5..21F2.
void Ep2Rules::sky_ramp(SensorContext& ball) {
    if (ball.layer != 1) {
        ball.lockout = 1;
        return;
    }
    ++b(ramps_made);
    w(at_.rate) = 9000;
    b(at_.sweeps[up_slow].counter) = 1;
    w(at_.sweeps[up_slow].end_sound) = 0;
    w(at_.sweeps[up_slow].step_sound) = 7;

    // The next leprechaun shows itself for ten seconds.
    w(hunt_frames) = 600;
    const unsigned next = (b(caught) & 1U) == 0 ? 0U : (b(caught) & 2U) == 0 ? 1U : 2U;
    b(hunted) = static_cast<std::uint8_t>(next + 1U);
    for (unsigned index = 0; index < hunt_lamps.size(); ++index) {
        lamp(hunt_lamps[index], index == next ? 3 : 1);
    }

    award(d(ramp_value));
    message(0x072d, 0x0105, 0x1f40);
    ball.lockout = 10;
    w(sky_ramps) += 1;
    if (b(multiball) != 1) {
        return;
    }
    grow_jackpot(500000);
    if (w(color) == 4) {
        grow_jackpot(1000000);
    }
    if (w(color) == 5) {
        grow_jackpot(2000000);
        grow_jackpot(500000);
    }
    show_jackpot();
}

// The original adds the high half to the low word as well (cs:2185 and eight more places),
// so the jackpot hardly grows. The bug is kept.
void Ep2Rules::grow_jackpot(const std::uint32_t points) noexcept {
    const std::uint32_t low = w(jackpot) + (points & 0xffffU);
    w(jackpot) = static_cast<std::uint16_t>(low + (points >> 16U) + (low >> 16U));
}

void Ep2Rules::show_jackpot() {
    message(0x07d1, 1, 0x0c80);
    number(d(jackpot), 4);
    line(at_.number, font5, 0x233c);
}

void Ep2Rules::show_lanes() {
    for (std::uint8_t lane = 0; lane < 4; ++lane) {
        lamp(lane + 10U, b(lanes + lane));
    }
}

// cs:289A..28A8 and 2643.
void Ep2Rules::upper_holes(SensorContext& ball) {
    if (bits16(ball.y) <= 120) {
        top_lane(ball);
    } else if (ball.layer == 1) {
        ball.lockout = 15;
    } else if (bits16(ball.x) < 85 || bits16(ball.y) > 188) {
        cave(ball);
    } else {
        treasure_hole(ball);
    }
}

// cs:28AB..2A12.
void Ep2Rules::top_lane(SensorContext& ball) {
    if (ball.layer != 0) {
        ball.layer = 0;
        hold(ball);
        sound_now(3, 9000);
    }
    if (ball.tilted) {
        ball.lockout = 15;
        return;
    }
    const auto x = bits16(ball.x);
    const std::uint16_t lane = x < 132 ? 0 : x < 158 ? 1 : x < 182 ? 2 : 3;
    if (lane == w(at_.skill_lane)) {
        message(0x0494, 1, 0x0640);
        d(skill_value) += 1000000;
        award(d(skill_value));
        sweep(down, 11000, 17);
    }
    w(at_.skill_lane) = 0xffff;
    ball.lockout = 15;
    if (b(lanes + lane) == 1) {
        show_lanes();
        return;
    }
    sound(15);
    b(lanes + lane) = 1;
    lamp(lane + 10U, 1);
    const auto first = ds().begin() + lanes;
    if (std::none_of(first, first + 4, [](const std::uint8_t state) { return state == 2; })) {
        std::fill_n(first, 4, std::uint8_t{2});
        lamps({10, 11, 12, 13}, 2);
        if (w(multiplier) < 5) {
            w(multiplier) += 1;
            lamp(w(multiplier) + 2U, 2);
            message(w(0x0834U + 2U * w(multiplier)), 0x0101, 0x0c80);
        }
    }
    award(100000);
    show_lanes();
}

// cs:21F5..2227 and 2293.
void Ep2Rules::treasure_hole(SensorContext& ball) {
    if (b(treasure_timer) == 0) {
        b(treasure_paid) = 0;
        b(treasure_seen) |= 1;
        sweep(down, 13000, 12);
        b(treasure_timer) = 90;
        lamp(55, 2);
    }
    // An award can restart the timer, which then counts in the same frame.
    while (--b(treasure_timer) == 75) {
        treasure_award();
    }
    ball.writeback = 1;
    ball.x = 159;
    if (b(treasure_timer) == 0) {
        ball.y = 184;
        ball.vx = 25;
        ball.vy = 170;
        sound(11);
        lamp(55, 1);
        ball.lockout = 15;
        b(at_.effect) = 11;
    } else {
        ball.y = 180;
        ball.vx = 0;
        ball.vy = 0;
        ball.lockout = 1;
    }
}

void Ep2Rules::treasure_award() {
    if (w(leprechauns) != 0) {
        b(treasure_paid) = 1;
        message(0x0760, 0x0100, 0x12c0);
        const std::uint32_t bonus = d(0x0771U + 4U * std::min<std::uint32_t>(w(leprechauns), 4));
        number(bonus, 4);
        line(at_.number, font5, 0x2846);
        award(bonus);
        w(leprechauns) = 0;
        lamp(treasure_lamp, 1);
    }
    if (b(jackpot_lit) == 1) {
        b(treasure_timer) = 160;
        b(jackpot_lit) = 0;
        b(treasure_paid) = 1;
        lamps({31, 32, 33, 34, 35, 36, 37}, 1);
        message(0x0904, 0x0100, 0x0c80);
        number(d(jackpot), 4);
        line(at_.number, font5, 0x233c);
        award(d(jackpot));
        d(jackpot) = d(0x081cU + 4U * std::min<std::uint32_t>(w(color), 5));
    } else if (b(rabbit_foot) == 1) {
        b(rabbit_foot) = 0;
        b(treasure_paid) = 1;
        b(treasure_timer) = 100;
        lamp(treasure_lamp, 1);
        message(0x04df, 0x0100, 0x0c80);
        random_award();
        centred_line(w(0x062bU + 2U * std::min<std::uint32_t>(w(award_text), 13)), 0x2300);
    } else if (b(treasure_paid) != 1) {
        award(300000);
        message(0x057b, 0x0101, 0x0c80);
    }
}

// cs:23EA..25C5. The draw is the frame counter, 0 to 99.
void Ep2Rules::random_award() {
    const auto draw = b(award_draw);
    const auto give = [this](const std::uint16_t text, const std::uint32_t points) {
        award(points);
        w(award_text) = text;
    };
    const auto start_mode = [this](const std::uint16_t text, const std::uint16_t mode, const std::uint16_t seconds) {
        w(at_.mode) = mode;
        w(at_.mode_seconds) = seconds;
        w(at_.mode_seconds + 2U) = 0xffe2; // Half a second more.
        w(award_text) = text;
    };
    if (draw <= 16 && w(multiplier) < 5) {
        w(multiplier) += 1;
        lamp(w(multiplier) + 2U, 2);
        w(award_text) = 1;
    } else if (draw <= 31) {
        award(500000);
        light_lock();
        w(award_text) = 2;
    } else if (draw <= 43) {
        give(3, 1000000);
    } else if (draw <= 52) {
        give(4, 2000000);
    } else if (draw <= 60) {
        give(5, 3000000);
    } else if (draw <= 68) {
        start_mode(6, super_bumpers, 15);
    } else if (draw <= 75) {
        start_mode(7, super_spins, 15);
        lamp(30, 3);
    } else if (draw <= 82) {
        start_mode(8, super_targets, 10);
    } else if (draw <= 87) {
        give(9, 5000000);
    } else if (draw <= 92) {
        give(10, 10000000); // Its text says FIND LEPRECHAUNS.
    } else if (draw <= 94 && b(shoot_again_lit) != 1) {
        b(shoot_again_lit) = 1;
        lamp(shoot_again_lamp, 2);
        w(award_text) = 11;
    } else if (draw <= 98 && w(color) < 5) {
        lamp(green_lamp, 3);
        w(bullseye) = 1;
        ready_for_next_color();
        w(award_text) = 12;
        b(ramps_made) = 5;
    } else {
        give(13, 15000000);
    }
}

// cs:2655..2875.
void Ep2Rules::cave(SensorContext& ball) {
    if (w(cave_timer) == 0) {
        sound_now(10, 8000);
        b(treasure_paid) = 0;
        w(cave_timer) = 70;
        start_show(1, 70);
    }
    for (;;) {
        w(cave_timer) -= 1;
        if (w(cave_timer) != 65) {
            break;
        }
        if (b(cave_lit) == 1) {
            b(cave_lit) = 0;
            lamp(41, 1);
            message(0x051b, 0, 0x0c80);
            line(0x052d, font5, 0x1e14);
            w(cave_timer) = 290;
            lamp(treasure_lamp, 3);
            b(rabbit_foot) = 1;
        } else if (b(cave_lit) == 0 && w(lock_lit) == 0) {
            message(0x058b, 0, 0x12c0);
        } else if (lock_ball(ball)) {
            return;
        }
    }
    hold(ball);
    if (w(cave_timer) == 0) {
        ball.vy = -370;
        sound(11);
        b(at_.effect) = 9;
        ball.lockout = 15;
        for (int step = static_cast<std::int16_t>(static_cast<std::uint16_t>(w(color))); step >= 0; --step) {
            add_score(200000);
        }
    } else {
        ball.lockout = 1;
    }
}

// Two balls wait in the lane; the third starts the multiball.
bool Ep2Rules::lock_ball(SensorContext& ball) {
    if (b(locks) == 0 || b(multiball) == 1 || w(lock_lit) != 1) {
        return false;
    }
    w(cave_timer) = 0;
    w(lock_lit) = 0;
    ball.lockout = 15;
    if (b(locks) == 1 || b(locks) == 2) {
        const bool first = b(locks) == 1;
        message(first ? 0x0793 : 0x07a1, 1, 0x12c0);
        hold(ball);
        ball.x = 284;
        ball.y = 338;
        ball.layer = 1;
        lamp(first ? 42 : 43, 2);
        return true;
    }
    message(0x07af, 0, 0x12c0);
    lamp(47, 1);
    b(multiball) = 1;
    b(locks) = 0;
    auto& physics = *ball.physics;
    auto lane = physics.balls()[1];
    lane.active = 1;
    lane.layer = 1;
    lane.x = 284;
    lane.y = 300;
    lane.vx = 0;
    lane.vy = -500;
    physics.set_ball(1, lane);
    auto treasure = physics.balls()[2];
    treasure.active = 1;
    treasure.x = 159;
    treasure.y = 184;
    treasure.vx = 25;
    treasure.vy = 170;
    physics.set_ball(2, treasure);
    auto left = physics.balls()[0];
    left.x = 2;
    left.y = 265;
    left.vx = 0;
    left.vy = -400;
    physics.set_ball(0, left);
    lamps({42, 43}, 1);
    return true;
}

// cs:2A15..2BB2.
void Ep2Rules::bullseyes(SensorContext& ball) {
    const auto x = bits16(ball.x);
    if (bits16(ball.y) <= 170) {
        if (x >= 145) {
            rainbow_lane(ball, 1);
        } else {
            green_bullseye(ball);
        }
        return;
    }
    if (x > 85) {
        sound_now(8, 12000);
        if (b(hunted) == 3 && w(hunt_frames) != 0) {
            leprechaun(ball, 2);
        } else {
            ball.lockout = 15;
        }
        return;
    }
    sound_now(8, 13000);
    if (b(hunted) == 2 && w(hunt_frames) != 0) {
        leprechaun(ball, 1);
        return;
    }
    message(b(cave_lit) == 1 ? 0x050b : 0x04f1, 9, 0x12c0);
    b(cave_lit) = 1;
    lamp(41, 2);
    ball.lockout = 15;
}

// cs:2F49..2F92 and 2FF3.
void Ep2Rules::green_bullseye(SensorContext& ball) {
    sound_now(8, 10000);
    ball.lockout = 25;
    if (w(bullseye) == 1) {
        w(bullseye) = 2;
        lamp(green_lamp, 1);
    } else if (b(hunted) == 1 && w(hunt_frames) != 0) {
        leprechaun(ball, 0);
    } else {
        message(0x0573, 0x0101, 0x12c0);
        award(300000);
    }
}

// cs:2F9C..2FEB.
void Ep2Rules::leprechaun(SensorContext& ball, const std::uint8_t which) {
    award(1000000);
    b(caught) = static_cast<std::uint8_t>(b(caught) | (1U << which));
    lamp(hunt_lamps.at(which), 1);
    w(hunt_frames) = 0;
    ball.lockout = 25;
    if (b(caught) != 7) {
        message(0x055a, 1, 0x12c0);
        sweep(up_fast, 8000, 10);
        return;
    }
    b(caught) = 0;
    w(leprechauns) += 1;
    lamp(treasure_lamp, 3);
    message(0x073f, 8, 0x12c0);
}

// cs:2A2B..2B06. Its two ends must be passed within 150 frames.
void Ep2Rules::rainbow_lane(SensorContext& ball, const std::uint8_t side) {
    b(orbit_halves) |= side;
    ball.lockout = 15;
    if (b(orbit_halves) != 3) {
        b(orbit_timer) = 150;
        return;
    }
    b(rainbow_done) |= 1;
    message(0x0720, 0x0109, 0x12c0);
    award(300000);
    sweep(up_fast, 11000, 15);
    w(rainbow_lanes) += 1;
    b(orbit_timer) = 0;
    b(orbit_halves) = 0;
    if (b(multiball) != 1) {
        return;
    }
    if (w(at_.mode) == light_the_jackpot) {
        message(0x04c4, 3, 0x3e80);
        b(jackpot_lit) = 1;
        lamps({31, 32, 33, 34, 35, 36}, 3);
        if (w(color) > 3) {
            lamp(37, 3);
        }
    }
    w(at_.mode) = light_the_jackpot;
    w(at_.mode_seconds) = 5;
    w(at_.mode_seconds + 2U) = 0;
}

// cs:2BD2..2D11.
void Ep2Rules::ramp_exits(SensorContext& ball) {
    const auto x = bits16(ball.x);
    const auto y = bits16(ball.y);
    if (ball.layer == 1) {
        ball.layer = 0;
        ball.lockout = 1;
        if ((y >= 75 && y < 100) || y >= 200) {
            hold(ball);
        }
    }
    if (x < 93 && y < 130) {
        show_lanes();
        w(at_.skill_lane) = 0xffff;
        if (b(extra_ball_lane) == 1) {
            b(extra_ball_lane) = 0;
            lamps({8, 9}, 1);
            message(0x090f, 0x0101, 0x12c0);
            b(shoot_again_lit) = 1;
            lamp(shoot_again_lamp, 2);
        }
        rainbow_lane(ball, 2);
        return;
    }
    if (y < 285) {
        ball.lockout = 1;
        return;
    }
    if (x <= 24) {
        award(100000);
        ball.lockout = 15;
        w(bullseye) = 2;
        ready_for_next_color();
        return;
    }
    if (x <= 258 && ++b(inlane_count) >= 3) {
        b(inlane_count) = 0;
        w(kickback) = 1;
        lamp(45, 2);
        award(50000);
    }
    ball.lockout = 30;
}

// Everything any color asks for.
void Ep2Rules::ready_for_next_color() {
    b(ramps_made) = 4;
    b(treasure_seen) = 1;
    b(banks_made) = 3;
    b(rainbow_done) = 1;
}

// cs:2D26..2E98.
void Ep2Rules::drop_target(SensorContext& ball, const std::uint8_t row) {
    const unsigned side = bits16(ball.x) < 150 ? 0U : 2U;
    if (b(targets + side + row) == 1) {
        ball.lockout = 1;
        return;
    }
    lamp(49U + side + row, 2);
    b(targets + side + row) = 1;
    ball.lockout = 2;
    if (b(targets + side) == 0 || b(targets + side + 1U) == 0) {
        add_score(50000);
        if (w(at_.mode) == super_targets) {
            add_score(450000);
        }
    } else {
        for (unsigned target = side; target < side + 2U; ++target) {
            b(targets + target) = 0;
            lamp(49U + target, 1);
        }
        b(banks_made) |= side == 0 ? 2 : 1;
        add_score(d(0x084eU + 4U * std::min<std::uint32_t>(w(color), 5)));
        w(target_banks) += 1;
        if (b(multiball) == 1) {
            grow_jackpot(1000000);
            if (w(color) == 4) {
                grow_jackpot(1000000);
                grow_jackpot(500000);
            }
            if (w(color) == 5) {
                grow_jackpot(5000000);
                grow_jackpot(500000);
            }
            show_jackpot();
        } else {
            message(0x049f, 5, 0x1f40);
        }
    }
    refresh_score();
    sound(1);
}

// cs:2E93..2F46.
void Ep2Rules::outlanes(SensorContext& ball) {
    const auto x = bits16(ball.x);
    if (bits16(ball.y) < 300) {
        if (bits16(ball.y) > 74) {
            ball.lockout = 10;
        } else if (x < 108) {
            green_bullseye(ball);
        } else {
            top_lane(ball);
        }
        return;
    }
    if (x < 260) {
        ball.lockout = 2;
        return;
    }
    ball.lockout = 15;
    if (w(kickback) != 1) {
        w(bullseye) = 2;
        // cs:2EFF: 100,000 points were meant, but both halves go to the score's low word.
        const auto low = static_cast<std::uint16_t>(w(at_.score));
        const auto sum = static_cast<std::uint16_t>(low + 0x86a0U);
        w(at_.score) = static_cast<std::uint16_t>(sum + 1U + (sum < low ? 1U : 0U));
        refresh_score();
        ready_for_next_color();
        return;
    }
    w(kickback) = 0;
    b(inlane_count) = 0;
    lamp(45, 1);
    flash(46, 6);
    hold(ball);
    ball.vy = -200;
    sound_now(9, 13000);
}

// cs:32FA..3356.
void Ep2Rules::light_lock() {
    if (w(lock_lit) == 1 || b(multiball) == 1) {
        return;
    }
    if (b(locks) == 0) {
        lamp(42, 3);
        b(locks) = 1;
    } else if (b(locks) == 1) {
        lamp(42, 2);
        lamp(43, 3);
        b(locks) = 2;
    } else {
        lamp(47, 3);
        lamp(43, 2);
        b(locks) = 3;
    }
    w(lock_lit) = 1;
}

// cs:3020..32F6, after every sensor. Each color asks for some shots, then for the green
// bullseye.
void Ep2Rules::color_mode(SensorContext& ball) {
    struct Step {
        std::uint8_t ramps;
        bool treasure;
        bool rainbow;
        std::uint16_t text;
        std::uint32_t bumper;
        std::uint32_t least_jackpot;
    };
    static constexpr std::array<Step, 5> steps{{
        {1, false, false, 0x05a9, 100000, 3000000},
        {2, false, false, 0x05c0, 10000, 5000000},
        {3, true, false, 0x05d8, 100000, 7000000},
        {3, false, true, 0x05f1, 10000, 10000000},
        {3, false, true, 0x060a, 100000, 20000000},
    }};
    const std::uint16_t level = w(color);
    if (level >= steps.size()) {
        return;
    }
    const auto& step = steps[level];
    const bool banks = level == 2 || (level == 4 ? b(banks_made) == 3 : b(banks_made) != 0);
    if (b(ramps_made) < step.ramps || !banks || (step.treasure && b(treasure_seen) == 0) ||
        (step.rainbow && b(rainbow_done) == 0)) {
        return;
    }
    if (w(bullseye) != 2) {
        lamp(green_lamp, 3);
        if (w(bullseye) != 1) {
            message(0x0545, 1, 0x12c0);
            ball.lockout = 15;
            w(bullseye) = 1;
        }
        return;
    }
    w(bullseye) = 0;
    w(color) = static_cast<std::uint16_t>(level + 1U);
    lamps({static_cast<std::uint8_t>(23U - level), static_cast<std::uint8_t>(29U - level)}, 2);
    lamps({static_cast<std::uint8_t>(22U - level), static_cast<std::uint8_t>(28U - level)}, 3);
    message(step.text, 1, 0x12c0);
    d(bumper_value) = step.bumper;
    if (level == 2) {
        b(extra_ball_lane) = 1;
        lamps({8, 9}, 3);
        d(ramp_value) = 100000;
    }
    // Only the high words are compared.
    if (level == 0 || w(jackpot + 2U) <= (step.least_jackpot >> 16U)) {
        d(jackpot) = step.least_jackpot;
    }
    light_lock();
    b(ramps_made) = 0;
    b(banks_made) = 0;
    b(treasure_seen) = 0;
    b(rainbow_done) = 0;
    award(3000000);
    w(color_advances) += 1;
    w(spin_value) += 10000;
    sweep(up_fast, 10000, 12);
}

} // namespace epic::game
