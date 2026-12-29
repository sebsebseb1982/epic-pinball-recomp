#include "game/ep10_rules.h"

#include "game/classic_physics.h"

#include <algorithm>

namespace epic::game {
namespace {

constexpr std::array<BonusLine, 4> bonus_lines{{
    {0x061d, 50000, 0x0696, 0x06ac, 0x0640}, // Ramps.
    {0x0623, 50000, 0x06e1, 0x06f7, 0x0640}, // Egg holes.
    {0x061f, 250000, 0x06af, 0x06c5, 0x0640}, // Volcano loops.
    {0x0621, 300000, 0x06c8, 0x06de, 0x0640}, // Caverns.
}};

constexpr PanelLayout ep10_layout = [] {
    auto at = panel_layout<PanelLayout>(10, "EP10");
    at.ds_size = 18624;
    at.lamp_order_code = 0x4633;
    at.font_segment_code = 0x4c71;
    at.font8_code = 0x4ca7;
    at.font5_code = 0x4d3f;
    at.font4_code = 0x4dd7;
    at.effect = 0x0f40;
    at.scratch = 0x0f46;
    at.velocity = 0x2b68;
    at.wave = 0x2c1e;
    at.shake = 0x2bce;
    at.sway = 0x2c74;
    at.palette = 0x06fa;
    at.dot_color = 0x00c5;
    at.marquee_frames = 0x00c3;
    at.panel_age = 0x0619;
    at.first_row = 0x22;
    at.ground = 0xae;
    at.score = 0x3575;
    at.player_block = 0x3574;
    at.player_block_size = 151;
    at.player_block_pointers = 0x360c;
    at.player = 0x3875;
    at.ball = 0x3874;
    at.balls = 0x38b9;
    at.last_player = 0x0618;
    at.ball_start_score = 0x0f3a;
    at.score_dirty = 0x00c1;
    at.lamps = 0x3579;
    at.attract_lamps = 0x3520;
    at.queue = 0x009e;
    at.rate = 0x05e9;
    at.now = 0x05ee;
    at.sweeps[0] = {0x05eb, 7, 1, 2000, 26000, 0x05f0, 0x05f2, false, true};
    at.sweeps[1] = {0x05ed, 15, 3, 1500, 17000, 0x05f2, 0x05f4, false, false, 0, 0x05f2};
    at.sweeps[2] = {0x05fa, 15, 3, -1000, 6000, 0x05fb, 0x05fd, true};
    at.sweeps[3] = {0x05ec, 15, 3, -1000, 5000, 0x05f6, 0, false, true, 0x05f8};
    at.hint = 0x00c6;
    at.lane_rng = 0x0f39;
    at.mode = 0x3389;
    at.mode_seconds = 0x337f;
    at.mode_frames = 0x3383;
    at.scroll = 0x460f;
    at.view_speed = 0x336c;
    at.manual_scroll = 0x337c;
    at.lowest_row = 0x04e5;
    at.number = 0x336e;
    at.bonus_total = 0x3385;
    at.bonus_multiplier = 0x35e0;
    at.prompt = {0x0cfc, 0x0007, 0x0640};
    at.prompt_color = 0x4b;
    at.table_name = {0x05df, 0x0001, 0x0640};
    at.pause = {0x047c, 0x0100, 0x0780};
    at.try_again = {0x0e3a, 0x0101, 0x0a00};
    at.shoot_again = {0x0e2e, 0, 0x0a00};
    at.game_over = {0x0d2d, 0x0105, 0x0b40};
    at.tilt = {0x0e63, 0x0102, 0x0640};
    at.quit = {0x0ea5, 0x0103, 0x0140};
    at.tracking = {0x0eb1, 0x0000, 0x03c0};
    at.tracking_keys = 0x0ec5;
    at.music_on = 0x0f13;
    at.music_off = 0x0f1c;
    at.no_music = 0x0f26;
    at.sound_on = 0x0efa;
    at.sound_off = 0x0f06;
    at.player_names = {0x037b, 0x0384, 0x038d, 0x0396};
    at.demo_text = {0x4832, 0x0100, 0x0140};
    at.demo_holds_plunger = true;
    at.ball_line = {0x0e44, 0x0200, 0x0222};
    at.ball_line_color = 0x40;
    at.panel_ball_digit = 0x0e49;
    at.panel_player_digit = 0x0e53;
    at.score_text = 0x2e00;
    at.others_color = 0xf2;
    at.bonus_running = 0x060a;
    at.bonus_clock = 0x0629;
    at.bonus_due = 0x0627;
    at.last_ball_over = 0x0ef6;
    at.bonus_title = {0x04df, 0x0103, 0x0144};
    at.no_bonus = {0x05ff, 0x0101, 0x0640};
    at.multiplier_line = {0x0edc, 0x0101, 0x074e};
    at.multiplier_digit = 0x0ee9;
    at.extra_balls = 0x0445;
    at.extra_ball = 0x337e;
    at.bumper_lamps = 0x3877;
    at.bonus_lines = bonus_lines;
    return at;
}();

constexpr std::uint16_t skill_shot = 0x00c2; // Until the ball falls or meets a bumper.
constexpr std::uint16_t loops_seen = 0x046b; // Both ends of the volcano's loop,
constexpr std::uint16_t loop_timer = 0x046c; // within this time.
constexpr std::uint16_t gate_closed = 0x062b; // Then its pixels: a count and their places.
constexpr std::uint16_t animal_running = 0x03a0;
constexpr std::uint16_t animal_clock = 0x03a1;
constexpr std::uint16_t animal_second_page = 0x039f;

constexpr std::uint16_t fossils = 0x04ec; // Six bits, lamps 29 to 34.
constexpr std::uint16_t ages = 0x35f8;    // Zero to six, lamps 75 to 80.
constexpr std::uint16_t age_texts = 0x04f8;
constexpr std::uint16_t dinosaurs = 0x35d2; // Zero to ten, lamps 58 to 67.
constexpr std::uint16_t mode_texts = 0x0d85;
constexpr std::uint16_t seconds_text = 0x0eeb;
constexpr std::uint16_t multi_play_sum = 0x35e6;
constexpr std::uint16_t multi_play_seen = 0x35ea;
constexpr std::uint16_t jackpot_sum = 0x35eb;
constexpr std::uint16_t trex_bonus = 0x35ef;
constexpr std::uint16_t trex_lit = 0x35fa; // Lamp 27.
constexpr std::uint16_t trex_eggs = 0x35f6; // Zero to seven, lamps 0 to 6.
constexpr std::uint16_t trex_attacked = 0x35f5;
constexpr std::uint16_t left_bank = 0x35d4; // Five targets, lamps 38 to 47.
constexpr std::uint16_t right_bank = 0x35da; // And 48 to 57.
constexpr std::uint16_t left_banks_done = 0x35e2;
constexpr std::uint16_t right_banks_done = 0x35e4;
constexpr std::uint16_t lock_lit = 0x35cf;  // Lamp 9.
constexpr std::uint16_t locked = 0x35d0;
constexpr std::uint16_t caverns = 0x35cd;   // One to nine millions.
constexpr std::uint16_t extinction_done = 0x35f3;
constexpr std::uint16_t preserved = 0x35f4;
constexpr std::uint16_t eruption_lit = 0x35d1; // Lamps 25 and 28.
constexpr std::uint16_t left_eggs = 0x35fd;    // Zero to seven, lamps 13 to 19.
constexpr std::uint16_t pterodactyls = 0x35fb; // Zero to five.
constexpr std::uint16_t pterodactyl_points = 0x049f;

constexpr std::uint16_t dinosaur_timer = 0x0ef7;
constexpr std::uint16_t cavern_timer = 0x0ef8;
constexpr std::uint16_t egg_timer = 0x0ef9;

constexpr std::uint16_t ramps = 0x061d;
constexpr std::uint16_t loops = 0x061f;
constexpr std::uint16_t caverns_seen = 0x0621;
constexpr std::uint16_t egg_holes = 0x0623;

} // namespace

Ep10Rules::Ep10Rules(const engine::PhysicsData& data, const core::MzImage& executable)
    : PanelRules(ep10_layout, data, executable) {}

void Ep10Rules::memory_reset() {
    PanelRules::memory_reset();
    picture_ = 0;
}

void Ep10Rules::start_mode(const Mode mode, const std::uint16_t seconds) {
    w(at_.mode) = mode;
    w(at_.mode_seconds) = seconds;
    w(at_.mode_frames) = 30;
}

// cs:053E..05A4: a ball that hardly moves at the top is pushed to the middle, and the way
// back to the lane closes behind the one that left it.
void Ep10Rules::frame_start(ClassicPhysics& physics) {
    PanelRules::frame_start(physics);
    if (!running() || simulation_paused()) {
        return;
    }
    auto ball = physics.balls()[0];
    if (ball.vy < 5 && ball.vy > -5 && bits16(ball.y) < 200) {
        ball.vx = wrap_add16(ball.vx, bits16(ball.x) >= 145 ? -2 : 2);
        physics.set_ball(0, ball);
    }
    const auto x = bits16(ball.x);
    if (x >= 280) {
        set_gate(physics, false);
    }
    if (b(gate_closed) != 1 && (x < 180 || (x <= 220 && bits16(ball.y) >= 22))) {
        set_gate(physics, true);
    }
}

// cs:4313.
void Ep10Rules::set_gate(ClassicPhysics& physics, const bool closed) {
    b(gate_closed) = closed ? 1 : 0;
    const std::uint32_t count = w(gate_closed + 1U);
    for (std::uint32_t index = 0; index < count; ++index) {
        physics.write_collision_pixel(w(gate_closed + 3U + 2U * index), closed ? 0xfa : 0xc0);
    }
}

// cs:05A7..05CD.
void Ep10Rules::frame_timers(ClassicPhysics& physics) {
    const auto& ball = physics.balls()[0];
    if (bits16(ball.x) <= 260 && bits16(ball.y) >= 75) {
        b(skill_shot) = 0;
    }
    if (b(loop_timer) != 0) {
        b(loop_timer) -= 1U;
        if (b(loop_timer) == 0) {
            b(loops_seen) = 0;
        }
    }
    PanelRules::frame_timers(physics);
}

// cs:3603.
void Ep10Rules::mode_timer(ClassicPhysics& physics) {
    static_cast<void>(physics);
    switch (mode_second()) {
        case ModeTick::none:
            break;
        case ModeTick::over:
            if (w(at_.mode) == stampede) {
                b(panel_.extra_balls) = 0;
            }
            w(at_.mode) = none;
            break;
        case ModeTick::second:
            digits(seconds_text, w(at_.mode_seconds));
            b(seconds_text + 2U) = 0;
            message(w(mode_texts + 2U * w(at_.mode)), 0x0001, 0x1540);
            line(seconds_text, font8, 0x02f8);
            if (w(at_.mode) == stampede) {
                b(panel_.dot_color) = 0x08;
                score_text(d(at_.score), 0);
                line(panel_.score_text, font5, 0x046f);
                b(panel_.dot_color) = 0xff;
            }
            break;
    }
}

void Ep10Rules::slot_drained(ClassicPhysics& physics, const std::size_t slot) {
    static_cast<void>(physics);
    static_cast<void>(slot);
    if (b(panel_.extra_balls) != 0) {
        b(panel_.extra_balls) -= 1U;
    }
}

// cs:09BB: once a game, after the last age, the ball comes back between the flippers.
void Ep10Rules::serve_drained(ClassicPhysics& physics) {
    if (!running() || w(ages) < 6 || b(preserved) == 1) {
        PanelRules::serve_drained(physics);
        return;
    }
    b(preserved) = 1;
    message(0x02, 0x05b0, 0x0101, 0x0a00);
    auto ball = physics.balls()[0];
    ball.active = 1;
    ball.x = 140;
    ball.y = 371;
    ball.vx = -20;
    ball.vy = -600;
    physics.set_ball(0, ball);
}

void Ep10Rules::ball_ended(ClassicPhysics& physics) {
    static_cast<void>(physics);
    b(panel_.extra_balls) = 0;
    lamp(35, 2);
}

void Ep10Rules::ball_started(ClassicPhysics& physics) {
    set_gate(physics, false);
    w(pterodactyls) = 0;
}

void Ep10Rules::left_lane(ClassicPhysics& physics) {
    static_cast<void>(physics);
    b(skill_shot) = 1;
}

bool Ep10Rules::shoot_again() {
    if (b(panel_.extra_ball) != 1) {
        return false;
    }
    b(panel_.extra_ball) = 0;
    lamp(74, 2);
    return true;
}

unsigned Ep10Rules::bonus_factor() const noexcept { return w(at_.bonus_multiplier); }

// cs:41F1. Once shown, the line no longer counts: the total that follows misses its turn, or
// NO BONUS takes its place when nothing else counted. Two bugs; the points were paid before.
void Ep10Rules::own_bonus_line(const std::uint16_t clock, std::uint16_t& due) {
    if (b(multi_play_seen) == 0) {
        return;
    }
    due = static_cast<std::uint16_t>(due + 130U);
    if (clock == due) {
        message(0x04ed, 0x0007, 0x09b5);
        number(d(multi_play_sum), 4);
        line(at_.number, font8, 0x0a90);
        b(multi_play_seen) = 0;
        w(at_.effect + 3U) = 40;
    }
    d(at_.bonus_total) += d(multi_play_sum);
}

// cs:1066..1103.
void Ep10Rules::before_scan(ClassicPhysics& physics) {
    static_cast<void>(physics);
    for (std::uint32_t entry = panel_.bumper_lamps; entry < panel_.bumper_lamps + 2U; ++entry) {
        if (b(entry) == 0) {
            continue;
        }
        if (b(entry + 3U) != 0) {
            b(entry + 3U) -= 1U;
        } else {
            lamp(b(entry) - 1U, 2);
            b(entry) = 0;
        }
    }
    animate();
}

// Every 800 frames the animal moves: thirteen pictures, one every other frame because each
// is drawn on both pages of the screen.
void Ep10Rules::animate() {
    w(animal_clock) += 1;
    if (w(animal_clock) >= 800) {
        b(animal_running) = 1;
        w(animal_clock) = 0;
    }
    if (b(animal_second_page) == 1) {
        b(animal_second_page) = 0;
    }
    if (b(animal_running) == 0) {
        return;
    }
    if (b(animal_running) % 2U == 0) {
        picture_ = picture_ >= 12 ? std::uint8_t{0} : static_cast<std::uint8_t>(picture_ + 1U);
        set_animation(0, picture_);
        b(animal_second_page) = 1;
    }
    b(animal_running) += 1U;
    if (b(animal_running) > 26) {
        b(animal_running) = 0;
    }
}

void Ep10Rules::tilted_kicker() { b(skill_shot) = 0; }

// cs:195E.
void Ep10Rules::kicker(ClassicPhysics& physics, const std::size_t ball_index, const std::uint8_t contact) {
    tilted_kicker();
    const auto& ball = physics.balls()[ball_index];
    if (bits16(ball.y) < 200) {
        const std::uint32_t slot = contact - 201U;
        sound(0);
        lamp(slot - 1U, 1);
        b(0x386fU + slot) = static_cast<std::uint8_t>(slot);
        b(0x3872U + slot) = 4;
        d(trex_bonus) += 100000;
        add_score(10000);
        b(at_.score_dirty) = 1;
        message(0x80, 0x0364, 0x0001, 0x03c0);
        show_number(d(trex_bonus), 0x1593);
        return;
    }
    add_score(5000);
    b(at_.score_dirty) = 1;
    sound(2);
    const std::uint8_t side = bits16(ball.x) < 145 ? 72 : 73;
    b(panel_.bumper_lamps + 3U) = 5;
    b(panel_.bumper_lamps) = static_cast<std::uint8_t>(side + 1U);
    lamp(side, 1);
}

void Ep10Rules::show_number(const std::uint32_t value, const std::uint16_t di) {
    number(value, 5);
    line(at_.number, font5, di);
}

bool Ep10Rules::dispatch_sensor(SensorContext& ball) {
    const auto value = ball.value;
    const bool fires = value >= 0xaa &&
                       (ball.layer == 1 ? value == 0xca || value == 0xcd || value == 0xce
                                        : !ball.tilted || value == 0xc7 || value == 0xc9 || value == 0xcc || value == 0xcd);
    if (fires) {
        switch (value) {
            case 0xc7: cavern(ball); break;
            case 0xc8: ball.lockout = 2; break;
            case 0xc9: climb(ball); break;
            case 0xca: come_down(ball); break;
            case 0xcb: targets(ball); break;
            case 0xcc: dinosaur_hole(ball); break;
            case 0xcd: egg_hole(ball); break;
            case 0xce: ramp(ball); break;
            case 0xcf: bullseye(ball); break;
            case 0xd0: volcano(ball); break;
            default:
                if (value <= 0xc6) {
                    ball.lockout = 1;
                }
                break;
        }
    }
    if (b(fossils) == 63) { // cs:2BAF, after any of them.
        next_age();
    }
    return fires;
}

void Ep10Rules::next_age() {
    sweep(down, 13000, 10, 15);
    b(fossils) = 0;
    lamps({29, 30, 31, 32, 33, 34}, 2);
    all_dinosaurs();
    if (w(ages) >= 6) {
        return;
    }
    w(ages) += 1;
    const std::uint16_t age = w(ages);
    lamp(age + 74U, 1);
    message(w(age_texts + 2U * (age - 1U)), 0x000c, 0x0a00);
    if (age == 1) {
        start_mode(stampede, 15);
        b(panel_.extra_balls) = 1;
    } else if (age == 2) {
        b(eruption_lit) = 1;
        lamps({25, 28}, 3);
    } else if (age == 3) {
        start_mode(earthquake, 15);
    }
}

// cs:2CF1.
void Ep10Rules::all_dinosaurs() {
    if (w(dinosaurs) >= 10) {
        w(dinosaurs) = 0;
        lamps({58, 59, 60, 61, 62, 63, 64, 65, 66, 67}, 2);
        start_mode(ice_age, 15);
        lamp(35, 3);
        return;
    }
    w(dinosaurs) += 1;
    lamp(w(dinosaurs) + 57U, 1);
}

// cs:2C6D.
bool Ep10Rules::multi_play() {
    if (b(panel_.extra_balls) == 0) {
        return false;
    }
    if (w(at_.mode) == stampede) {
        award(500000);
        return true;
    }
    d(multi_play_sum) += b(panel_.extra_balls) == 1 ? 500000U : 1000000U;
    message(0x04ed, 0x0007, 0x09b5);
    number(d(multi_play_sum), 4);
    line(at_.number, font8, 0x0a90);
    return true;
}

// cs:1F83.
void Ep10Rules::targets(SensorContext& ball) {
    if (bits16(ball.x) < 145) {
        if (!bank_down(ball, left_bank, 38, 207)) {
            return;
        }
        lamps({43, 44, 45, 46, 47}, 3);
        sweep(up_slow, 10000, 15);
        if (!multi_play()) {
            add_score(1000000);
            w(left_banks_done) += 1;
            if (b(lock_lit) == 1) {
                message(0x03cb, 0x0002, 0x0a00);
            } else {
                b(lock_lit) = 1;
                lamp(9, 3);
                message(0x4a, 0x03b2, 0x000c, 0x0780);
                all_dinosaurs();
            }
        }
    } else {
        if (!bank_down(ball, right_bank, 48, 192)) {
            return;
        }
        lamps({53, 54, 55, 56, 57}, 1);
        sweep(down, 10000, 15);
        if (!multi_play()) {
            add_score(1000000);
            w(right_banks_done) += 1;
            lamp(27, 3);
            message(0x03a3, 0x000c, 0x0780);
            b(trex_lit) = 1;
        }
    }
    refresh_score();
    sound(1);
}

// True when the five are down, and up again.
bool Ep10Rules::bank_down(SensorContext& ball, const std::uint32_t bank, const std::uint8_t first_lamp,
                          const std::int16_t first_edge) {
    std::uint32_t which = 0;
    while (which < 4 && bits16(ball.y) >= bits16(first_edge) + 12U * which) {
        ++which;
    }
    ball.lockout = 1;
    if (b(bank + which) == 1) {
        return false;
    }
    lamp(first_lamp + which, 2);
    lamp(first_lamp + 5U + which, 2);
    b(bank + which) = 1;
    for (std::uint32_t index = 0; index < 5; ++index) {
        if (b(bank + index) == 0) {
            award(10000);
            sound(1);
            return false;
        }
    }
    std::fill_n(ds().begin() + bank, 5, std::uint8_t{0});
    for (std::uint32_t index = 0; index < 5; ++index) {
        lamp(first_lamp + index, 1);
    }
    return true;
}

// cs:213B. The stegosaurus is on the right, the allosaurus on the left.
void Ep10Rules::dinosaur_hole(SensorContext& ball) {
    const bool left = bits16(ball.x) < 140;
    if (b(dinosaur_timer) == 0) {
        b(fossils) |= left ? 2U : 1U;
        lamp(left ? 34 : 33, 3);
    }
    if (hole_gives(ball, dinosaur_timer, left ? 36 : 37) && !ball.tilted && !multi_play()) {
        if (!left) {
            message(0x02, 0x0482, 0x0108, 0x0a00);
            sound_now(13, 4000);
            award(1000000);
        } else {
            message(0x0491, 0x0109, 0x0a00);
            sweep(up_slow, 12000, 14, 15);
            add_score(2000000); // Shown later.
        }
    }
    if (hole_empties(ball, dinosaur_timer)) {
        ball.lockout = 15;
        if (!left) {
            send(ball, 239, 154, -250, 50);
            lamp(37, 2);
        } else {
            send(ball, 41, 178, 100, 50);
            lamp(36, 2);
        }
    }
}

// cs:2291.
void Ep10Rules::cavern(SensorContext& ball) {
    if (b(cavern_timer) == 0) {
        w(caverns_seen) += 1;
    }
    if (hole_gives(ball, cavern_timer, 11, false) && !ball.tilted && !multi_play()) {
        if (w(ages) >= 5 && b(extinction_done) != 1) {
            b(extinction_done) = 1;
            release_balls(ball);
            return;
        }
        if (b(lock_lit) == 1) {
            if (b(locked) >= 2) {
                release_balls(ball);
            } else {
                lock(ball);
            }
            return;
        }
        cavern_visit(ball);
    }
    if (hole_empties(ball, cavern_timer)) {
        ball.lockout = 15;
        send(ball, 172, 86, 30, 100);
        lamp(11, 2);
    }
}

void Ep10Rules::cavern_visit(SensorContext& ball) {
    static_cast<void>(ball);
    if (b(skill_shot) == 1) {
        message(0x0416, 0x0107, 0x0780);
        award(2000000);
        sweep(up, 4000, 9);
        b(skill_shot) = 0;
        all_dinosaurs();
        echo_sweep(11000, 14, 15);
        return;
    }
    if (w(caverns) < 9) {
        w(caverns) += 1;
    }
    add_score(1000000U * w(caverns)); // Shown later.
    b(0x0405) = static_cast<std::uint8_t>('0' + w(caverns));
    message(0x0405, 0x0102, 0x0a00);
    sweep(down, 10000, 7, 12);
}

// The ball stays inside and another one waits in the lane.
void Ep10Rules::lock(SensorContext& ball) {
    b(locked) += 1U;
    b(lock_lit) = 0;
    lamps({9, 11}, 2);
    message(0x03e5, 0x0103, 0x0140);
    for (const std::size_t slot : {1U, 2U, 0U}) {
        auto next = ball.physics->balls()[slot];
        next.active = slot == 0 ? 1 : 0;
        if (slot == 0) {
            next.x = 284;
            next.y = 336;
            next.vx = 0;
            next.vy = 0;
        }
        ball.physics->set_ball(slot, next);
    }
    ball.lockout = 10;
    b(cavern_timer) = 0;
}

// cs:2444.
void Ep10Rules::release_balls(SensorContext& ball) {
    b(locked) = 0;
    b(lock_lit) = 0;
    lamps({9, 11}, 2);
    message(0x0436, 0x0100, 0x0a00);
    for (std::size_t slot = 0; slot < 3; ++slot) {
        auto next = ball.physics->balls()[slot];
        next.active = 1;
        next.x = 284;
        next.y = static_cast<std::int16_t>(336 - 20 * static_cast<int>(slot));
        next.vx = 0;
        next.vy = static_cast<std::int16_t>(-680 - 10 * static_cast<int>(slot));
        ball.physics->set_ball(slot, next);
    }
    ball.lockout = 25;
    b(panel_.extra_balls) = 2;
    b(multi_play_seen) = 1;
    b(cavern_timer) = 0;
}

// cs:24DC. It gives even when the table is tilted, unlike the other two.
void Ep10Rules::egg_hole(SensorContext& ball) {
    const bool left = bits16(ball.x) < 140;
    if (b(egg_timer) == 0) {
        if (left) {
            w(ramps) += 1;
            b(fossils) |= 4U;
            lamp(31, 3);
        } else {
            w(egg_holes) += 1;
        }
    }
    if (hole_gives(ball, egg_timer, left ? 10 : 12) && !multi_play()) {
        if (!left) {
            raise_jackpot();
        } else if (w(left_eggs) >= 7) {
            w(left_eggs) = 0;
            lamps({13, 14, 15, 16, 17, 18, 19}, 2);
            all_dinosaurs();
            message(0x042c, 0x0107, 0x0a00);
            award(5000000);
            sweep(up_slow, 10000, 15);
        } else {
            w(left_eggs) += 1;
            const std::uint16_t eggs = w(left_eggs);
            award(100000U * eggs);
            b(0x0424) = static_cast<std::uint8_t>('0' + eggs);
            message(0x0424, 0x0101, 0x0780);
            sound_now(13, 15000);
            lamp(eggs + 12U, 1);
        }
    }
    if (hole_empties(ball, egg_timer)) {
        send(ball, 172, 86, 30, 100);
        lamps({10, 12}, 2);
        ball.lockout = 15;
    }
}

void Ep10Rules::raise_jackpot() {
    sweep(down, 11000, 14, 10);
    if (w(at_.mode) == ice_age) {
        clear_mode();
        message(0x05bf, 0x0101, 0x03c0);
        show_number(d(jackpot_sum), 0x1593);
        award(d(jackpot_sum));
        return;
    }
    d(jackpot_sum) += 1000000;
    add_score(50000);
    b(at_.score_dirty) = 1;
    message(0x0d76, 0x0001, 0x03c0);
    show_number(d(jackpot_sum), 0x1453);
    b(at_.sweeps[down].counter) = 0; // Never heard.
    w(at_.rate) = 5000;
    sound(15);
    award(50000);
}

// cs:2759.
void Ep10Rules::ramp(SensorContext& ball) {
    if (!multi_play()) {
        w(ramps) += 1;
        if (bits16(ball.x) < 140) {
            left_ramp(ball);
        } else {
            trex_ramp(ball);
        }
    }
    ball.lockout = 15;
}

void Ep10Rules::left_ramp(SensorContext& ball) {
    static_cast<void>(ball);
    sweep(up_slow, 16000, 14, 15);
    b(fossils) |= 8U;
    lamp(30, 3);
    if (w(at_.mode) == earthquake) {
        clear_mode();
        message(0x046d, 0x0101, 0x0a00);
        award(19934464); // cs:27D9, a bug: the high half is one short of the text.
        return;
    }
    if (w(pterodactyls) < 5) {
        w(pterodactyls) += 1;
    }
    message(0x03f1, 0x0002, 0x0280);
    const std::uint32_t points = d(pterodactyl_points + 4U * (w(pterodactyls) - 1U));
    add_score(points);
    number(points, 6);
    b(panel_.dot_color) = 0x02;
    line(at_.number, font8, 0x12de);
    b(panel_.dot_color) = 0xff;
    refresh_score();
}

void Ep10Rules::trex_ramp(SensorContext& ball) {
    static_cast<void>(ball);
    sweep(down, 11000, 15, 13);
    if (w(ages) >= 4 && b(trex_attacked) != 1) {
        b(trex_attacked) = 1;
        message(0x059f, 0x0101, 0x0a00);
        award(15000000);
        return;
    }
    b(fossils) |= 16U;
    if (b(trex_lit) == 1) {
        b(trex_lit) = 0;
        lamp(27, 2);
        award(d(trex_bonus));
        message(0x04cb, 0x0001, 0x03c0);
        show_number(d(trex_bonus), 0x1593);
        d(trex_bonus) = 5000000;
    } else if (w(trex_eggs) < 7) {
        w(trex_eggs) += 1;
        lamp(w(trex_eggs) - 1U, 1);
        message(0x0de3, 0x0101, 0x0a00);
        award(700000);
        lamp(32, 3);
    } else {
        w(trex_eggs) = 0;
        message(0x0df4, 0x0101, 0x0a00);
        award(8000000);
        lamps({0, 1, 2, 3, 4, 5, 6}, 2);
        all_dinosaurs();
    }
}

// cs:2AB0. The multiplier's target, then the outlanes.
void Ep10Rules::bullseye(SensorContext& ball) {
    if (bits16(ball.y) >= 220) {
        message(0x04bf, 0x0101, 0x0640);
        award(500000);
        sound_now(15, 9000);
        ball.lockout = 15;
        return;
    }
    sound_now(8, 10000);
    ball.lockout = 20;
    if (multi_play()) {
        return;
    }
    if (w(at_.bonus_multiplier) < 9) {
        w(at_.bonus_multiplier) += 1;
        const std::uint16_t level = w(at_.bonus_multiplier);
        sound_now(8, static_cast<std::uint16_t>((level << 10U) + 5000U));
        message(static_cast<std::uint16_t>(0x0d4a + 4U * level), 0x0101, 0x0280);
        line(0x0d37, font5, 0x1574);
        award(60000);
    } else if (b(panel_.extra_ball) == 1) {
        message(0x10, 0x0e11, 0x0107, 0x0280);
        sound(7);
        award(5000000);
    } else {
        b(panel_.extra_ball) = 1;
        lamp(74, 1);
        message(0x40, 0x0e23, 0x0107, 0x0280);
        sound(13);
    }
}

// cs:2AEE. Both ends of the loop, in any order.
void Ep10Rules::volcano(SensorContext& ball) {
    ball.lockout = 15;
    if (bits16(ball.x) < 145) {
        b(loops_seen) |= 1U;
        b(fossils) |= 32U;
        lamp(29, 3);
    } else {
        b(loops_seen) |= 2U;
    }
    b(loop_timer) = 150;
    if (b(loops_seen) != 3 || multi_play()) {
        return;
    }
    w(loops) += 1;
    sound_now(15, 9000);
    b(loops_seen) = 0;
    b(loop_timer) = 0;
    message(0x045b, 0x0101, 0x0780);
    award(2000000);
    if (b(eruption_lit) == 1) {
        award(2000000); // A bug: the text says twelve millions.
        message(0x0446, 0x0107, 0x0780);
        b(eruption_lit) = 0;
        lamps({25, 28}, 2);
    }
}

} // namespace epic::game
