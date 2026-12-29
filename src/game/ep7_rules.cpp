#include "game/ep7_rules.h"

#include "game/classic_physics.h"

#include <algorithm>

namespace epic::game {
namespace {

// Per-game bonus counters, cleared when the next ball leaves the lane.
constexpr std::uint16_t ships = 0x05d1;
constexpr std::uint16_t eel_nests = 0x05d3;
constexpr std::uint16_t reefs = 0x05d5;
constexpr std::uint16_t air_pockets = 0x05d7;
constexpr std::uint16_t treasure_ramps = 0x05d9; // Nothing counts it.

constexpr std::array<BonusLine, 5> bonus_lines{{
    {ships, 400000, 0x063a, 0x0650, 0x3e94},
    {eel_nests, 100000, 0x0653, 0x0669, 0x5294},
    {reefs, 200000, 0x066c, 0x0683, 0x6694, true},
    {air_pockets, 60000, 0x0685, 0x069b, 0x7a94},
    {treasure_ramps, 300000, 0x069e, 0x06b4, 0x8e94},
}};

// The end of the first run is the note of the second.
enum Sweep : std::size_t { up_fast, up_slow, down };
constexpr std::uint16_t up_fast_end = 0x040e;

constexpr TableLayout ep7_layout = [] {
    TableLayout at;
    at.table = 7;
    at.name = "EP7";
    at.ds_size = 25920;
    at.lamp_order_code = 0x4798;
    at.font_segment_code = 0x5192;
    at.font8_code = 0x51c2;
    at.font5_code = 0x523e;
    at.effect = 2730;
    at.scratch = 2736;
    at.velocity = 17146;
    at.wave = 17328;
    at.shake = 17248;
    at.sway = 17430;
    at.palette = 17786;
    at.text_color = {62, 62, 0};
    at.score = 0x52d1;
    at.player_block = 0x52d0;
    at.player_block_size = 116;
    at.player_block_pointers = 0x5345;
    at.player = 0x5521;
    at.ball = 0x5520;
    at.balls = 0x555f;
    at.last_player = 0x04bd;
    at.scores_clock = 0x04bb;
    at.between_balls = 0x093a;
    at.ball_start_score = 0x0aa3;
    at.score_dirty = 0x0405;
    at.lamps = 0x52d5;
    at.attract_lamps = 0x5292;
    at.flash_slot = 0x5523;
    at.flash_count = 3;
    at.flash_frames = 6;
    at.queue = 0x009e;
    at.rate = 0x0406;
    at.now = 0x040a;
    at.now_drops_queue = false;
    at.sweeps[up_fast] = {0x0408, 7, 1, 2000, 22000, 0x040c, up_fast_end, false, true};
    at.sweeps[up_slow] = {0x0409, 15, 3, 2000, 26000, up_fast_end, 0, false, true};
    at.sweeps[down] = {0x0412, 15, 1, -1000, 3000, 0x0413, 0x0415, true};
    at.hint = 0x00c1;
    at.hint_limit = 30;
    at.lane_rng = 0x0aa0;
    at.skill_lane = 0x0aa1;
    at.mode = 0x50f6;
    at.mode_seconds = 0x50ee;
    at.scroll = 0x628f;
    at.view_speed = 0x50db;
    at.manual_scroll = 0x50eb;
    at.lowest_row = 0x05c9;
    at.intro_passes = 15;
    at.number = 0x50dd;
    at.bonus_total = 0x50f2;
    at.bonus_multiplier = 0x5326;
    at.prompt = {0x06f7, 6, 0xc800};
    at.prompt_lamp = 5;
    at.try_again = {0x09a5, 0x0108, 0x9600};
    at.shoot_again = {0x0998, 0, 0xf564};
    at.press_enter = {0x04f6, 0, 0xf564};
    at.game_over = {0x0728, 0x0105, 0x7080};
    at.tilt = {0x09c8, 0x0102, 0xc800};
    at.quit = {0x0a0a, 0x0103, 0xc800};
    at.tracking = {0x0a16, 0x0100, 0xc800};
    at.tracking_keys = 0x0a2a;
    at.music_on = 0x0a7a;
    at.music_off = 0x0a83;
    at.no_music = 0x0a8d;
    at.sound_on = 0x0a61;
    at.sound_off = 0x0a6d;
    at.scores_title = 0x0399;
    at.player_names = {0x03a0, 0x03a9, 0x03b2, 0x03bb};
    at.go_player_table = 0x04be;
    at.large_score_di = 0x5ba4;
    at.demo_text = {0x64c0, 0x0100, 0xe100};
    at.demo_holds_plunger = true;
    at.panel_ball = 0x09af;
    at.panel_ball_digit = 0x09b5;
    at.panel_player = 0x09b9;
    at.panel_player_digit = 0x09c1;
    at.bonus_title = {0x036d, 0x0064, 0x2584};
    at.no_bonus = {0x0502, 0x0100, 0x7080};
    at.multiplier_line = {0x0a41, 0, 0xaa4a};
    at.multiplier_digit = 0x0a4e;
    at.bonus_total_di = 0xc346;
    at.bonus_lines = bonus_lines;
    return at;
}();

// Per player.
constexpr std::uint16_t reef_level = 0x5313;
constexpr std::uint16_t treasure_ramp_count = 0x5315; // A byte.
constexpr std::uint16_t treasure_lit = 0x5316;
constexpr std::uint16_t eel_nest_lit = 0x5317;
constexpr std::uint16_t eel_attacks = 0x5318;
constexpr std::uint16_t treasure = 0x531a;
constexpr std::uint16_t targets = 0x531e;             // Four.
constexpr std::uint16_t target_rounds = 0x5324;
constexpr std::uint16_t multiplier = 0x5326;
constexpr std::uint16_t ship_quest = 0x5328;          // The mode the sunken ship starts next.
constexpr std::uint16_t ramp_jackpot = 0x532a;
constexpr std::uint16_t ramp_sides = 0x532e;          // Bit 0 right, bit 1 left.
constexpr std::uint16_t air_fills = 0x532f;
constexpr std::uint16_t need_air = 0x5331;
constexpr std::uint16_t bumper_value = 0x5332;
constexpr std::uint16_t places_visited = 0x5336;      // Four bits.
constexpr std::uint16_t stingray_lit = 0x5338;
constexpr std::uint16_t stingray_shots = 0x5339;
constexpr std::uint16_t right_ramp_lit = 0x533a;
constexpr std::uint16_t skill_shot = 0x533b;
constexpr std::uint16_t shark_done = 0x533f;
constexpr std::uint16_t mystery_done = 0x5340;
constexpr std::uint16_t refill_done = 0x5341;
constexpr std::uint16_t three_ramps_done = 0x5342;
constexpr std::uint16_t diver_done = 0x5343;

// Per game.
constexpr std::uint16_t ship_jackpot = 0x0369;
constexpr std::uint16_t ramps_made = 0x041b;
constexpr std::uint16_t clock_kept = 0x0552; // The message of a second leaves the clock alone.
constexpr std::uint16_t play_frames = 0x05cf;
constexpr std::uint16_t air_through = 0x05db; // The next stop in the air pocket only lets it out.
constexpr std::uint16_t air_value = 0x05dc;
constexpr std::uint16_t mystery_sides = 0x09a4;
constexpr std::uint16_t seconds_text = 0x0a50;
constexpr std::uint16_t ship_timer = 0x0a5d;
constexpr std::uint16_t eel_timer = 0x0a5e;
constexpr std::uint16_t reef_timer = 0x0a5f;
constexpr std::uint16_t air_timer = 0x0a60;
constexpr std::uint16_t lanes = 0x50fe; // One lit, two unlit.
constexpr std::uint16_t shoot_again_lit = 0x50ed;

// Tables of the data segment.
constexpr std::uint16_t reef_texts = 0x041c;
constexpr std::uint16_t multiplier_texts = 0x079d;
constexpr std::uint16_t eel_texts = 0x07dc;
constexpr std::uint16_t mode_texts = 0x0827;

// Timed modes. The first three make one quest, then come those that time itself starts.
constexpr std::uint16_t sunken_ship = 1;
constexpr std::uint16_t find_gold = 2;
constexpr std::uint16_t mystery_hole = 3;
constexpr std::uint16_t bumpers_x4 = 4;
constexpr std::uint16_t shark = 5;
constexpr std::uint16_t diver = 6;
constexpr std::uint16_t three_ramps = 7;
constexpr std::uint16_t air_refill = 8;
constexpr std::uint16_t mystery_award = 9;
constexpr std::uint16_t great_jackpot = 10;

constexpr std::uint8_t first_lane_lamp = 3;
constexpr std::uint8_t first_target_lamp = 7;
constexpr std::uint8_t treasure_lamp = 11;
constexpr std::uint8_t right_ramp_lamp = 12;
constexpr std::uint8_t stingray_lamp = 17;
constexpr std::uint8_t ship_lamp = 18;
constexpr std::uint8_t gold_lamp = 19;
constexpr std::uint8_t mystery_hole_lamp = 20;
constexpr std::uint8_t eel_nest_lamp = 21;
constexpr std::uint8_t shark_lamp = 22;
constexpr std::uint8_t diver_lamp = 23;
constexpr std::uint8_t refill_lamp = 24;
constexpr std::uint8_t three_ramps_lamp = 25;
constexpr std::uint8_t mystery_lamp = 26;
constexpr std::uint8_t shoot_again_lamp = 29;

constexpr std::uint16_t long_second = 0xffd8; // 100 frames for the first second.

std::uint8_t timed_mode_lamp(const std::uint16_t mode) noexcept {
    switch (mode) {
        case shark: return shark_lamp;
        case diver: return diver_lamp;
        case three_ramps: return three_ramps_lamp;
        case air_refill: return refill_lamp;
        case mystery_award: return mystery_lamp;
        default: return 0;
    }
}

void hold(SensorContext& ball) noexcept {
    ball.writeback = 1;
    ball.vx = 0;
    ball.vy = 0;
    ball.lockout = 1;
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

Ep7Rules::Ep7Rules(const engine::PhysicsData& data, const core::MzImage& executable)
    : TableRules(ep7_layout, data, executable) {}

void Ep7Rules::frame_timers(ClassicPhysics& physics) {
    if (running() && !simulation_paused() && w(play_frames) != 0) {
        w(play_frames) += 1;
        start_next_mode();
    }
    TableRules::frame_timers(physics);
}

void Ep7Rules::start_mode(const std::uint16_t mode, const std::uint16_t seconds,
                          const std::uint16_t frames) noexcept {
    w(at_.mode) = mode;
    w(at_.mode_seconds) = seconds;
    w(at_.mode_seconds + 2U) = frames;
}

// cs:12B2. A mode already won leaves its turn to the next one.
void Ep7Rules::start_next_mode() {
    if (w(at_.mode) != 0) {
        return;
    }
    struct Turn {
        std::uint16_t frames;
        std::uint16_t mode;
        std::uint16_t seconds;
        std::uint16_t done;
    };
    constexpr std::array<Turn, 5> turns{{
        {3000, shark, 20, shark_done},
        {4000, diver, 15, diver_done},
        {6000, three_ramps, 20, three_ramps_done},
        {8000, air_refill, 10, refill_done},
        {10000, mystery_award, 15, mystery_done},
    }};
    auto turn = std::find_if(turns.begin(), turns.end(),
                             [this](const Turn& value) { return w(play_frames) == value.frames; });
    if (turn == turns.end() && w(play_frames) != 12000) {
        return;
    }
    turn = std::find_if(turn, turns.end(), [this](const Turn& value) { return b(value.done) != 1; });
    if (turn != turns.end()) {
        start_mode(turn->mode, turn->seconds);
        lamp(timed_mode_lamp(turn->mode), 3);
        if (turn->mode == three_ramps) {
            b(ramps_made) = 1;
        } else if (turn->mode == air_refill) {
            b(mystery_sides) = 0;
        }
        return;
    }
    if (std::all_of(turns.begin(), turns.end(), [this](const Turn& value) { return b(value.done) != 0; })) {
        start_mode(great_jackpot, 15);
    }
    w(play_frames) = 1;
}

// cs:3934.
void Ep7Rules::mode_timer(ClassicPhysics& physics) {
    static_cast<void>(physics);
    switch (mode_second()) {
        case ModeTick::none:
            break;
        case ModeTick::over:
            if (const auto slot = timed_mode_lamp(w(at_.mode)); slot != 0) {
                lamp(slot, 1);
            }
            w(at_.mode) = 0;
            break;
        case ModeTick::second:
            digits(seconds_text, w(at_.mode_seconds));
            b(seconds_text + 2U) = 0;
            b(clock_kept) = 1;
            message(w(mode_texts + 2U * w(at_.mode)), 1, 0x0140);
            b(clock_kept) = 0;
            line(seconds_text, font8, 0x12c3);
            break;
    }
}

// cs:16C4: any other message gives a mode 110 frames for its current second.
void Ep7Rules::message_accepted() {
    if (b(clock_kept) != 1 && w(at_.mode) != 0) {
        w(at_.mode_seconds + 2U) = 0xffce;
    }
}

// cs:09DB: the sunken ship is lost with any ball.
void Ep7Rules::slot_drained(ClassicPhysics& physics, const std::size_t slot) {
    static_cast<void>(physics);
    static_cast<void>(slot);
    if (w(at_.mode) == sunken_ship) {
        clear_mode();
    }
}

void Ep7Rules::left_lane(ClassicPhysics& physics) {
    static_cast<void>(physics);
    message(0x0373, 1, 0x12c0); // INTO THE OCEAN
    w(play_frames) = 1;
}

void Ep7Rules::flippers_pressed() { lane_change(lanes, first_lane_lamp); }

// cs:333E.
void Ep7Rules::ball_ended(ClassicPhysics& physics) {
    w(play_frames) = 0;
    for (const std::size_t slot : {0U, 1U}) {
        auto ball = physics.balls()[slot];
        ball.layer = 0;
        physics.set_ball(slot, ball);
    }
}

void Ep7Rules::tilt_penalty() {
    lamp(shoot_again_lamp, 1);
    b(shoot_again_lit) = 0;
}

bool Ep7Rules::shoot_again() {
    if (b(shoot_again_lit) != 1) {
        return false;
    }
    b(shoot_again_lit) = 0;
    lamp(shoot_again_lamp, 1);
    return true;
}

void Ep7Rules::ball_started(ClassicPhysics& physics) {
    static_cast<void>(physics);
    d(at_.bonus_total) = 0;
    w(at_.skill_lane) = b(at_.lane_rng);
    lamp(static_cast<std::size_t>(first_lane_lamp + b(at_.lane_rng)), 3);
    w(at_.scores_clock) = 150;
}

void Ep7Rules::show_number(const std::uint32_t value, const std::uint16_t routine, const std::uint16_t di) {
    number(value, 4);
    line(at_.number, routine, di);
}

// cs:1A23..1B2D: three bumpers above, two below.
void Ep7Rules::kicker(ClassicPhysics& physics, const std::size_t ball_index, const std::uint8_t contact) {
    const auto& ball = physics.balls()[ball_index];
    b(at_.score_dirty) = 1;
    if (bits16(ball.y) >= 200) {
        add_score(5000);
        sound(2);
        flash(bits16(ball.x) < 145 ? 30 : 31, 5);
        return;
    }
    sound(0);
    const auto bumper = static_cast<std::uint8_t>(contact - 0xe4U);
    flash(bumper, 6, bumper);
    d(bumper_value) += 500;
    const bool fourfold = w(at_.mode) == bumpers_x4;
    const std::uint32_t points = d(bumper_value) * (fourfold ? 4U : 1U);
    add_score(points);
    message(fourfold ? 0x05f1 : 0x05e4, 1, 0x0f38);
    number(points, 6);
    line(at_.number, font8, 0x1e54);
}

// cs:1F02. The upper level only has its exits and the two ramps; a tilted ball only the
// way up and the air pocket.
bool Ep7Rules::dispatch_sensor(SensorContext& ball) {
    const auto value = ball.value;
    const bool live = ball.layer == 1 ? value == 0xd8 || value == 0xdc
                                      : !ball.tilted || value == 0xd9 || value == 0xe0;
    if (value >= 0xaa && live) {
        switch (value) {
            case 0xd2:
            case 0xe3: ball.lockout = 1; break;
            case 0xd8: // cs:2174.
                if (ball.layer == 1) {
                    ball.layer = 0;
                    ball.lockout = 1;
                    if (bits16(ball.y) >= 200) {
                        hold(ball);
                    }
                }
                break;
            case 0xd9: // cs:2167.
                ball.layer = 1;
                ball.lockout = 1;
                break;
            case 0xda: upper_holes(ball); break;
            case 0xdb: bouncer(ball); break;
            case 0xdc: ramps(ball); break;
            case 0xdd: reef(ball); break;
            case 0xde: side_lanes(ball); break;
            case 0xdf: // cs:2EFE.
                sweep(down, 11000, 12, 8);
                ball.lockout = 15;
                break;
            case 0xe0: air_pocket(ball); break;
            case 0xe1: top_lane(ball); break;
            case 0xe2: target(ball); break;
            default: break;
        }
    }
    check_goals();
    return true;
}

// cs:1FF9..2164.
void Ep7Rules::top_lane(SensorContext& ball) {
    const auto x = bits16(ball.x);
    const std::uint8_t lane = x < 177 ? 0 : x < 199 ? 1 : x < 220 ? 2 : 3;
    if (lane == w(at_.skill_lane)) {
        message(0x06c6, 1, 0x0640);
        d(skill_shot) += 1000000;
        award(d(skill_shot));
        sweep(up_fast, 12000, 13);
    }
    w(at_.skill_lane) = 0xffff;
    if (b(lanes + lane) != 1) {
        sound(9);
        b(lanes + lane) = 1;
        const auto first = ds().begin() + lanes;
        if (std::none_of(first, first + 4, [](const std::uint8_t state) { return state == 2; })) {
            std::fill_n(first, 4, std::uint8_t{2});
            lamps({3, 4, 5, 6}, 2);
            sweep(up_fast, 10000, 9, 15);
            if (w(multiplier) < 5) {
                w(multiplier) += 1;
                message(w(multiplier_texts + 2U * (w(multiplier) - 1U)), 0x0101, 0x0c80);
            }
            award(2000000);
        }
        award(50000);
    }
    for (std::uint8_t other = 0; other < 4; ++other) {
        lamp(static_cast<std::size_t>(first_lane_lamp + other), b(lanes + other));
    }
    ball.lockout = 15;
}

// cs:21A9..22A5.
void Ep7Rules::target(SensorContext& ball) {
    const auto x = bits16(ball.x);
    const std::uint8_t index = x < 41 ? 0 : x < 59 ? 1 : x < 120 ? 2 : 3;
    if (b(targets + index) == 1) {
        ball.lockout = 1;
        return;
    }
    lamp(static_cast<std::size_t>(first_target_lamp + index), 2);
    b(targets + index) = 1;
    sound(1);
    const auto first = ds().begin() + targets;
    if (std::any_of(first, first + 4, [](const std::uint8_t state) { return state == 0; })) {
        add_score(10000);
    } else {
        std::fill_n(first, 4, std::uint8_t{0});
        lamps({7, 8, 9, 10}, 1);
        if (w(target_rounds) >= 15) {
            add_score(1000000);
            message(0x0494, 9, 0x12c0);
        } else {
            message(0x047f, 9, 0x12c0);
            sweep(up_fast, 12000, 12);
            d(treasure) += 1000000;
            show_number(d(treasure), font8, 0x2be6);
            w(target_rounds) += 1;
        }
    }
    refresh_score();
    ball.lockout = 15;
}

void Ep7Rules::upper_holes(SensorContext& ball) {
    if (bits16(ball.x) >= 145) {
        quest_hole(ball);
    } else {
        eel_hole(ball);
    }
}

// cs:22B3..23DD, the sunken ship.
void Ep7Rules::quest_hole(SensorContext& ball) {
    if (b(ship_timer) == 0) {
        sound(11);
        w(places_visited) |= 1;
        sweep(down, 11000, 9, 18);
        w(ships) += 1;
        b(ship_timer) = 70;
        lamp(34, 2);
    }
    while (--b(ship_timer) == 65) {
        if (w(at_.mode) == sunken_ship) {
            jackpot();
            continue;
        }
        message(0x081b, 0x0101, 0x12c0);
        if (w(at_.mode) != 0) {
            continue;
        }
        switch (w(ship_quest)) {
            case sunken_ship:
                start_mode(sunken_ship, 20, long_second);
                d(ship_jackpot) = 1000000;
                break;
            case find_gold: start_mode(find_gold, 5, long_second); break;
            case mystery_hole: start_mode(mystery_hole, 15, long_second); break;
            default: // cs:23C8, a bug: 2,000,000 without the carry between the two words.
                w(at_.score) += 0x8480;
                w(at_.score + 2U) += 0x1e;
                refresh_score();
                break;
        }
    }
    if (b(ship_timer) != 0) {
        hold(ball);
        return;
    }
    eject(ball, 224, 248, -200, 100);
    sound(11);
    lamp(34, 1);
}

// cs:23E0..2561, the eel nest.
void Ep7Rules::eel_hole(SensorContext& ball) {
    if (b(eel_timer) == 0) {
        sweep(up_fast, 12000, 18);
        w(eel_nests) += 1;
        sound(11);
        w(places_visited) |= 2;
        b(eel_timer) = 70;
        lamp(35, 2);
    }
    while (--b(eel_timer) == 65) {
        if (w(at_.mode) == sunken_ship) {
            jackpot();
        } else if (w(at_.mode) == mystery_hole) {
            message(0x0784, 11, 0x12c0);
            award(10000000);
            clear_mode();
            lamps({mystery_hole_lamp, gold_lamp}, 1);
            lamp(ship_lamp, 3);
            w(ship_quest) = sunken_ship;
        } else if (b(eel_nest_lit) == 1) {
            b(eel_nest_lit) = 0;
            lamp(eel_nest_lamp, 1);
            b(ramp_sides) = 0;
            message(0x07d1, 1, 0x12c0);
            if (w(eel_attacks) < 5) {
                w(eel_attacks) += 1;
            }
            // The panel only follows at the next refresh.
            add_score(w(eel_attacks) * 2000000U);
            line(w(eel_texts + 2U * (w(eel_attacks) - 1U)), font8, 0x2c18);
            sweep(up_fast, 8000, 18, 15);
        } else {
            message(0x06b7, 6, 0x12c0);
            award(50000);
        }
    }
    if (b(eel_timer) != 0) {
        hold(ball);
        return;
    }
    eject(ball, 37, 240, 200, 100);
    sound(11);
    lamp(35, 1);
}

// cs:2564..267A.
void Ep7Rules::reef(SensorContext& ball) {
    if (b(reef_timer) == 0) {
        w(reefs) += 1;
        b(reef_timer) = 80;
        w(places_visited) |= 4;
        lamp(32, 2);
        sound_now(8, static_cast<std::uint16_t>(w(reef_level) * 2000U + 5000U));
    }
    while (--b(reef_timer) == 75) {
        if (w(at_.mode) == sunken_ship) {
            jackpot();
        } else if (w(reef_level) >= 6) {
            add_score(300000);
            message(0x0461, 1, 0x12c0);
            refresh_score();
            b(treasure_lit) = 1;
            lamp(treasure_lamp, 3);
            sweep(up_fast, 10000, 13, 8);
        } else {
            w(reef_level) += 1;
            add_score(w(reef_level) * 50000U);
            message(w(reef_texts + 2U * (w(reef_level) - 1U)), 0x0101, 0x12c0);
            refresh_score();
        }
    }
    if (b(reef_timer) != 0) {
        hold(ball);
        return;
    }
    eject(ball, 178, 160, -50, 50);
    sound(11);
    lamp(32, 1);
}

// cs:267D.
void Ep7Rules::take_air(SensorContext& ball) {
    static_cast<void>(ball);
    if (b(air_timer) != 0) {
        return;
    }
    w(air_pockets) += 1;
    sound(11);
    b(air_timer) = 70;
    w(places_visited) |= 8;
    lamp(33, 2);
}

// cs:269E..28BF.
void Ep7Rules::air_pocket(SensorContext& ball) {
    if (ball.value == 0xe0) { // The left ramp comes here past the entrance.
        take_air(ball);
    }
    while (--b(air_timer) == 65) {
        if (!ball.tilted) {
            air_award();
        }
    }
    if (b(air_timer) != 0) {
        hold(ball);
        return;
    }
    eject(ball, 178, 160, -50, 50);
    sound(11);
    lamp(33, 1);
}

void Ep7Rules::air_award() {
    if (b(air_through) == 1) {
        b(air_through) = 0;
    } else if (w(at_.mode) == air_refill) {
        message(0x03f2, 9, 0x12c0);
        award(8000000);
        b(refill_done) = 1;
        clear_mode();
        lamp(refill_lamp, 2);
    } else if (w(at_.mode) == shark) {
        message(0x0567, 1, 0x12c0);
        award(10000000);
        clear_mode();
        b(shark_done) = 1;
        lamp(shark_lamp, 2);
        sweep(up_fast, 7000, 18, 8);
    } else if (w(at_.mode) == sunken_ship) {
        jackpot();
        sweep(up_fast, 10000, 14);
    } else if (b(need_air) == 1) {
        b(need_air) = 0;
        lamps({13, 14}, 1);
        w(places_visited) = 0;
        w(air_fills) += 1;
        d(air_value) = w(air_fills) * 5000000U;
        message(0x0601, 1, 0x12c0);
        show_number(d(air_value), font8, 0x2be6);
        award(d(air_value));
        sweep(up_fast, 4000, 7, 18);
    } else {
        message(0x0382, 1, 0x12c0);
        award(50000);
        sweep(up_fast, 9000, 7);
    }
}

// cs:28C2.
void Ep7Rules::bouncer(SensorContext& ball) {
    const bool right = bits16(ball.x) > 200;
    if (right ? ball.vx >= 0 : ball.vx <= 0) {
        ball.writeback = 1;
        ball.vx = wrap_neg16(ball.vx);
        ball.x = right ? wrap_sub16(ball.x, 3) : wrap_add16(ball.x, 3);
    }
    if (right) {
        ball.cooldown = 2;
    } else {
        ball.lockout = 2;
    }
}

// cs:290C..2D9F: the treasure ramp on the left, the tide's on the right.
void Ep7Rules::ramps(SensorContext& ball) {
    if (ball.tilted) {
        ball.cooldown = 2;
        return;
    }
    if (bits16(ball.x) <= 140) {
        b(ramp_sides) |= 2U;
        b(mystery_sides) |= 2U;
        sweep(up_slow, 6000, 17);
        w(0x0410) = 0;
        if (w(at_.mode) == great_jackpot) {
            b(ramp_sides) = 0;
            b(mystery_sides) = 0;
            message(0x096a, 0x0103, 0x12c0);
            show_number(d(ramp_jackpot), font5, 0x2c06);
            award(d(ramp_jackpot));
            clear_mode();
            ball.lockout = 15;
            return;
        }
        ramp_award(ball);
        return;
    }
    sweep(up_fast, 6000, 15);
    b(ramp_sides) |= 1U;
    b(mystery_sides) |= 1U;
    if (w(at_.mode) == diver) {
        ramp_award(ball);
        return;
    }
    b(air_through) = 1;
    message(0x0533, 0x0101, 0x12c0);
    if (b(right_ramp_lit) == 1) {
        b(right_ramp_lit) = 0;
        lamp(right_ramp_lamp, 1);
        award(3000000);
        sweep(up_fast, 6000, 13, 8);
    } else {
        award(500000);
        sweep(down, 10000, 15);
    }
    ball.lockout = 15;
}

// cs:29E7..2C7F.
void Ep7Rules::ramp_award(SensorContext& ball) {
    const auto mode = w(at_.mode);
    ball.lockout = 15;
    if (mode == three_ramps) {
        b(ramps_made) += 1U;
        message(b(ramps_made) == 1 ? 0x058f : b(ramps_made) == 2 ? 0x05a1 : 0x05b3, 8, 0x12c0);
        // cs:2A15, a bug: both halves of 3,000,000 go to the low word of the score.
        const std::uint32_t sum = w(at_.score) + 0xc6c0U;
        w(at_.score) = static_cast<std::uint16_t>(sum + (sum >> 16U) + 0x2dU);
        if (b(ramps_made) == 3) {
            b(three_ramps_done) = 1;
            clear_mode();
            lamp(three_ramps_lamp, 2);
            add_score(5000000);
        }
        refresh_score();
    } else if (mode == diver) {
        message(0x057a, 1, 0x12c0);
        clear_mode();
        lamp(diver_lamp, 2);
        b(diver_done) = 1;
        const std::size_t slot = ball.physics->balls()[0].active == 1 ? 1 : 0;
        auto entering = ball.physics->balls()[slot];
        entering.active = 1;
        entering.x = 284;
        entering.y = 336;
        entering.vx = 0;
        entering.vy = -600;
        ball.physics->set_ball(slot, entering);
        if (slot == 1) {
            // cs:2AE2, a bug: the first ball then stops where it is, as if in the air pocket.
            air_pocket(ball);
        }
    } else if (mode == find_gold) {
        message(0x07b5, 1, 0x12c0);
        award(8000000);
        clear_mode();
        lamp(gold_lamp, 2);
        lamp(mystery_hole_lamp, 3);
        w(ship_quest) = mystery_hole;
    } else if (b(treasure_lit) == 1) {
        message(0x050b, 11, 0x12c0);
        show_number(d(treasure), font8, 0x2be6);
        award(d(treasure));
        b(treasure_lit) = 0;
        lamp(treasure_lamp, 1);
        d(treasure) = 5000000;
        w(reef_level) = 0;
        sweep(up_fast, 5000, 8, 15);
    } else if (b(treasure_ramp_count) <= 30) {
        treasure_ramp();
    }
}

void Ep7Rules::treasure_ramp() {
    const auto count = ++b(treasure_ramp_count);
    if (count == 10) {
        b(shoot_again_lit) = 1;
        lamp(shoot_again_lamp, 2);
        message(0x0998, 0x0109, 0x12c0);
    } else if (count == 20) {
        message(0x051c, 11, 0x12c0);
        award(15000000);
    } else if (count == 30) {
        message(0x096a, 0x0101, 0x12c0);
        show_number(d(ramp_jackpot), font5, 0x2c06);
        award(d(ramp_jackpot));
        b(treasure_ramp_count) = 40;
        sweep(up_fast, 2000, 13, 15);
    } else {
        digits(0x0740, count);
        message(0x0732, 8, 0x12c0);
        line(count <= 10 ? 0x0744 : count <= 20 ? 0x0759 : 0x0770, font5, 0x282b);
        b(ramp_sides) |= 1U;
    }
}

// cs:2DA7..2EFB: the stingray above, the outer lanes below.
void Ep7Rules::side_lanes(SensorContext& ball) {
    ball.lockout = 15;
    if (bits16(ball.y) >= 200) {
        message(0x06d1, 9, 0x12c0);
        d(treasure) += 200000;
        show_number(d(treasure), font8, 0x2be6);
        sweep(up_fast, 12000, 16);
        return;
    }
    if (b(stingray_lit) == 1) {
        b(stingray_shots) = 0;
        message(0x03c4, 1, 0x0c80);
        b(stingray_lit) = 0;
        lamp(stingray_lamp, 1);
        award(5000000);
        sweep(down, 12000, 10);
        return;
    }
    b(stingray_shots) += 1U;
    sweep(up_fast, 9000, 10, 16);
    if (b(stingray_shots) == 5) {
        start_mode(bumpers_x4, 15, long_second);
    }
    if (b(stingray_shots) == 10) {
        lamp(stingray_lamp, 3);
        message(0x0613, 9, 0x12c0);
        b(stingray_lit) = 1;
    } else if (b(right_ramp_lit) == 1) {
        message(0x03d9, 9, 0x12c0);
    } else {
        b(right_ramp_lit) = 1;
        lamp(right_ramp_lamp, 3);
        message(0x0628, 8, 0x12c0);
    }
}

// cs:2FCF: worth a million more each time.
void Ep7Rules::jackpot() {
    number(d(ship_jackpot), 4);
    message(at_.number, 0x0101, 0x12a8);
    award(d(ship_jackpot));
    d(ship_jackpot) += 1000000;
    lamp(ship_lamp, 2);
    lamp(gold_lamp, 3);
    w(ship_quest) = find_gold;
}

// cs:2F1D..2FCC, after every sensor.
void Ep7Rules::check_goals() {
    if (w(at_.mode) == mystery_award && b(mystery_sides) == 3 && b(mystery_done) != 1) {
        b(mystery_done) = 1;
        b(mystery_sides) = 0;
        message(0x0553, 11, 0x12c0);
        award(12000000);
        clear_mode();
        lamp(mystery_lamp, 2);
        return;
    }
    if (w(places_visited) == 15) {
        w(places_visited) = 0;
        b(need_air) = 1;
        lamps({13, 14}, 3);
        message(0x04ae, 0x0101, 0x12c0);
    }
    if (b(ramp_sides) == 3 && b(eel_nest_lit) != 1) {
        b(ramp_sides) = 0;
        b(eel_nest_lit) = 1;
        lamp(eel_nest_lamp, 3);
        message(0x049e, 0x0101, 0x12c0);
    }
}

} // namespace epic::game
