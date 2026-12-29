#include "game/ep9_rules.h"

#include "game/classic_physics.h"

#include <algorithm>

namespace epic::game {
namespace {

constexpr std::array<BonusLine, 4> bonus_lines{{
    {0x04f1, 1000, 0x057c, 0x0592, 0x0640}, // Ice breakers.
    {0x04f5, 2000, 0x05ae, 0x05c4, 0x0640}, // Tense decks.
    {0x04f3, 5000, 0x0595, 0x05ab, 0x0640}, // CPU hogs.
    {0x04f7, 1000, 0x05c7, 0x05dd, 0x0640}, // Implants.
}};

constexpr PanelLayout ep9_layout = [] {
    auto at = panel_layout<PanelLayout>(9, "EP9");
    at.ds_size = 20928;
    at.lamp_order_code = 0x43fd;
    at.font_segment_code = 0x4a3b;
    at.font8_code = 0x4a71;
    at.font5_code = 0x4b09;
    at.font4_code = 0x4ba1;
    at.effect = 0x181b;
    at.scratch = 0x1821;
    at.velocity = 0x3443;
    at.wave = 0x34f9;
    at.shake = 0x34a9;
    at.sway = 0x354f;
    at.palette = 0x08e0;
    at.dot_color = 0x00c5;
    at.marquee_frames = 0x00c3;
    at.panel_age = 0x04ed;
    at.first_row = 0x11;
    at.ground = 0x3f;
    at.score = 0x3e94;
    at.player_block = 0x3e93;
    at.player_block_size = 143;
    at.player_block_pointers = 0x3f23;
    at.player = 0x4178;
    at.ball = 0x4177;
    at.balls = 0x41be;
    at.last_player = 0x04ec;
    at.ball_start_score = 0x1815;
    at.score_dirty = 0x00c1;
    at.lamps = 0x3e98;
    at.lane_lamps = 0x3dfb;
    at.attract_lamps = 0x3e47;
    at.queue = 0x009e;
    at.rate = 0x04bd;
    at.now = 0x04c2;
    at.sweeps[0] = {0x04bf, 7, 1, 2000, 26000, 0x04c4, 0x04c6, false, true};
    at.sweeps[1] = {0x04c1, 15, 3, 1500, 17000, 0x04c6, 0x04c8, false, false, 0, 0x04c6};
    at.sweeps[2] = {0x04ce, 15, 3, -1000, 6000, 0x04cf, 0x04d1, true};
    at.sweeps[3] = {0x04c0, 15, 3, -1000, 5000, 0x04ca, 0, false, true, 0x04cc};
    at.hint = 0x00c6;
    at.lane_rng = 0x1814;
    at.mode = 0x3c64;
    at.mode_seconds = 0x3c5a;
    at.mode_frames = 0x3c5e;
    at.scroll = 0x4eec;
    at.view_speed = 0x3c47;
    at.manual_scroll = 0x3c57;
    at.lowest_row = 0x04aa;
    at.number = 0x3c49;
    at.bonus_total = 0x3c60;
    at.bonus_multiplier = 0x3ef5;
    at.prompt = {0x166e, 0x0007, 0x0640};
    at.prompt_color = 0x4b;
    at.table_name = {0x04b1, 0x0001, 0x0640};
    at.pause = {0x042c, 0x0100, 0x0780};
    at.try_again = {0x1714, 0x0101, 0x0a00};
    at.shoot_again_clock = 6; // The message itself comes at 30.
    at.game_over = {0x169f, 0x0105, 0x0b40};
    at.tilt = {0x173d, 0x0102, 0x0640};
    at.quit = {0x177f, 0x0103, 0x0140};
    at.tracking = {0x178b, 0x0000, 0x03c0};
    at.tracking_keys = 0x179f;
    at.music_on = 0x17ee;
    at.music_off = 0x17f7;
    at.no_music = 0x1801;
    at.sound_on = 0x17d5;
    at.sound_off = 0x17e1;
    at.player_names = {0x0371, 0x037a, 0x0383, 0x038c};
    at.demo_text = {0x513f, 0x0100, 0x0140};
    at.demo_holds_plunger = true;
    at.ball_line = {0x171e, 0x0200, 0x0222};
    at.ball_line_color = 0x70;
    at.panel_ball_digit = 0x1723;
    at.panel_player_digit = 0x172d;
    at.score_text = 0x36db;
    at.others_color = 0x90;
    at.bonus_running = 0x04de;
    at.bonus_clock = 0x04fb;
    at.bonus_due = 0x04f9;
    at.last_ball_over = 0x17d1;
    at.bonus_title = {0x04a4, 0x0103, 0x0144};
    at.no_bonus = {0x04d3, 0x0101, 0x0640};
    at.no_bonus_clock = 4;
    at.multiplier_line = {0x17b6, 0x0101, 0x0756};
    at.multiplier_digit = 0x17c3;
    at.two_digit_multiplier = true;
    at.extra_ball = 0x3c59;
    at.bumper_lamps = 0x417a;
    at.bonus_lines = bonus_lines;
    return at;
}();

constexpr std::uint16_t skill_shot = 0x00c2; // Set by every launch and never read.
constexpr std::uint16_t gate_closed = 0x04fd; // Then its pixels: a count and their places.
constexpr std::uint16_t switch_rest = 0x0395; // Frames before the deck switch turns again.
constexpr std::uint16_t anti_gravity = 0x41b9; // Taken from gravity at each step.

// Four implants on each side, 0x05 and 0x0a being their first lamps.
constexpr std::uint16_t implant_frames = 0x3f12;  // Five bytes apart, the last one unused.
constexpr std::uint16_t implants_lit = 0x166a;    // A word a side: all four blink.
constexpr std::uint16_t implant_got = 0x3efd;     // Lamps 71 and 72.
constexpr std::uint16_t implants_rest = 0x3f10;
constexpr std::uint16_t super_implant = 0x3f08;   // Lamps 9 and 14.
constexpr std::uint16_t outlane_lit = 0x3f00;     // Lamps 61 and 62.

constexpr std::uint16_t top_lanes = 0x3ee4; // Three bytes, two while unlit; lamps 15 to 17.
constexpr std::uint16_t picture = 0x3ee9;   // Grows with them, from one to fourteen.
constexpr std::uint16_t ice_hits = 0x3eff;  // As many as the picture's number break the ice.
constexpr std::uint16_t upper_targets = 0x3eed; // Lamps 19 to 22.
constexpr std::uint16_t upper_timer = 0x3f1e;
constexpr std::uint16_t diverter_open = 0x3ee8; // The right outlane leads back to the plunger.
constexpr std::uint16_t lower_targets = 0x3eea; // Lamps 37 to 40.
constexpr std::uint16_t lower_timer = 0x3f20;
constexpr std::uint16_t bank = 0x3ef0; // Four targets, lamps 42 to 53.
constexpr std::uint16_t bank_timer = 0x3f0b;
constexpr std::uint16_t panic_level = 0x3ef7; // One to five.
constexpr std::uint16_t panic_timer = 0x3f1c;
constexpr std::uint16_t level_texts = 0x16bc; // Four bytes each.
constexpr std::uint16_t deck_side = 0x3f03;   // The hole the ball comes out of.
constexpr std::uint16_t hole_timer = 0x17d2;
constexpr std::uint16_t cpus = 0x3f0e; // Lamps 57 to 60, then 67.
constexpr std::uint16_t palette_index = 0x3f0d;
constexpr std::uint16_t palettes = 0x0ee2;
constexpr std::uint16_t panic_palette = 0x05e0;

constexpr std::uint16_t ice_breakers = 0x04f1;
constexpr std::uint16_t cpu_hogs = 0x04f3;
constexpr std::uint16_t tense_decks = 0x04f5;
constexpr std::uint16_t implants = 0x04f7;

} // namespace

Ep9Rules::Ep9Rules(const engine::PhysicsData& data, const core::MzImage& executable)
    : PanelRules(ep9_layout, data, executable) {}

void Ep9Rules::play_began() { show_picture(); } // cs:050C, always the first one.

// cs:A48D.
void Ep9Rules::show_picture() { set_animation(0, std::min<std::uint8_t>(b(picture), 14)); }

void Ep9Rules::show_palette(const std::uint32_t address, const std::uint8_t colors) {
    for (std::uint8_t color = 0; color < colors; ++color) {
        const std::uint32_t entry = address + 3U * color;
        set_color(color, b(entry) >> 2U, b(entry + 1U) >> 2U, b(entry + 2U) >> 2U);
    }
}

// cs:2A9A. A new one with every SUPER TENSE DECK; the panel's colours stay.
void Ep9Rules::table_palette() {
    if (b(palette_index) >= 4) {
        b(palette_index) = 0;
    }
    show_palette(w(palettes + 2U * b(palette_index)), 159);
}

// cs:4091.
void Ep9Rules::set_gate(ClassicPhysics& physics, const bool closed) {
    b(gate_closed) = closed ? 1 : 0;
    const std::uint32_t count = w(gate_closed + 1U);
    for (std::uint32_t index = 0; index < count; ++index) {
        physics.write_collision_pixel(w(gate_closed + 3U + 2U * index), closed ? 0xfa : 0xc0);
    }
}

// cs:40B0. One wall opens when the other closes; both are in the lower half of the table.
void Ep9Rules::set_diverter(ClassicPhysics& physics, const bool open) {
    b(diverter_open) = open ? 1 : 0;
    const auto wall = [&](const std::uint32_t list, const std::uint8_t pixel) {
        for (std::uint32_t index = 0; index < w(list); ++index) {
            physics.write_collision_pixel(64000U + w(list + 2U + 2U * index), pixel);
        }
    };
    wall(0x051c, open ? 0xfa : 0x01);
    wall(0x053e, open ? 0x01 : 0xfa);
}

// cs:0550..07AA.
void Ep9Rules::frame_timers(ClassicPhysics& physics) {
    const auto& ball = physics.balls()[0];
    const auto x = bits16(ball.x);
    if (x >= 280) {
        set_gate(physics, false);
    }
    if (b(gate_closed) != 1 && x <= 215) {
        set_gate(physics, true);
    }
    if (x <= 260 && bits16(ball.y) >= 75) {
        b(skill_shot) = 0;
    }
    if (count_down(upper_timer)) {
        w(upper_targets) = 0;
        lamps({19, 20, 21, 22}, 2);
        lamp(55, 1);
        set_diverter(physics, true);
    }
    if (count_down(implants_rest)) {
        w(implant_got) = 0;
        lamps({71, 72}, 2);
    }
    if (b(switch_rest) != 0) {
        b(switch_rest) -= 1U;
    }
    if (count_down(panic_timer)) {
        lamp(0, 2);
        lamps({1, 2, 3, 4}, 1);
        shown().palette_colors.clear();
        table_palette();
    }
    implant_timers();
    if (count_down(lower_timer)) {
        w(lower_targets) = 0;
        lamps({37, 38, 39, 40}, 2);
    }
    if (count_down(bank_timer)) {
        d(bank) = 0;
        lamps({42, 43, 44, 45, 46, 47, 48, 49, 50, 51, 52, 53}, 2);
    }
    PanelRules::frame_timers(physics);
}

void Ep9Rules::implant_timers() {
    for (std::uint32_t side = 0; side < 2; ++side) {
        if (w(implants_lit + 2U * side) != 0) {
            continue;
        }
        for (std::uint32_t index = 0; index < 4; ++index) {
            auto& frames = b(implant_frames + 5U * side + index);
            if (frames != 0 && --frames == 0) {
                lamp(5U + 5U * side + index, 2);
            }
        }
    }
    lit_implant(0);
    lit_implant(1);
}

// cs:069F and cs:06F6. Both sides blinking at once give a ball, and stop.
void Ep9Rules::lit_implant(const std::uint32_t side) {
    const std::uint32_t timer = implants_lit + 2U * side;
    if (w(timer) == 0) {
        return;
    }
    if (w(implants_lit + 2U * (1U - side)) != 0) {
        if (b(panel_.extra_ball) != 1) {
            message(0x16fd, 0x0101, 0x0a00);
            b(panel_.extra_ball) = 1;
            lamp(64, 1);
        }
        w(implants_lit) = 1;
        w(implants_lit + 2U) = 1;
    }
    w(timer) -= 1;
    if (w(timer) == 0) {
        for (std::uint32_t index = 0; index < 4; ++index) {
            lamp(5U + 5U * side + index, 2);
        }
    }
}

void Ep9Rules::slot_drained(ClassicPhysics& physics, const std::size_t slot) {
    static_cast<void>(physics);
    static_cast<void>(slot);
}

// cs:2D30.
void Ep9Rules::ball_ended(ClassicPhysics& physics) {
    lamps({54, 26, 27, 55}, 2);
    set_diverter(physics, false);
    w(anti_gravity) = 0;
    lamps({67, 35}, 2);
}

// cs:2F4E.
void Ep9Rules::ball_started(ClassicPhysics& physics) {
    set_gate(physics, false);
    lamp(63, 3);
    table_palette();
    show_picture();
}

void Ep9Rules::left_lane(ClassicPhysics& physics) {
    static_cast<void>(physics);
    b(skill_shot) = 1;
    b(panel_.extra_ball) = 0;
    lamp(63, 2);
    lamps({26, 27}, 3);
    show_picture();
    if (b(picture) != 0) {
        lamp(54, 3);
    }
}

// The flag goes out with the ball it gives.
bool Ep9Rules::shoot_again() {
    if (b(panel_.extra_ball) != 1) {
        return false;
    }
    lamp(64, 2);
    return true;
}

unsigned Ep9Rules::bonus_factor() const noexcept { return 1U << ((w(at_.bonus_multiplier) - 1U) & 15U); }

void Ep9Rules::own_bonus_line(const std::uint16_t clock, std::uint16_t& due) {
    static_cast<void>(due);
    if (b(panel_.extra_ball) != 0 && clock == 30) {
        message(0x1708, 0x0101, 0x0a00);
    }
}

void Ep9Rules::bonus_over() { w(panic_level) = 1; }

// cs:11FD.
void Ep9Rules::flippers_pressed() {
    const auto first = ds().begin() + top_lanes;
    std::rotate(first, first + 1, first + 3);
    for (std::uint8_t lane = 0; lane < 3; ++lane) {
        lamp(lane + 15U, b(std::uint32_t{top_lanes} + lane));
    }
}

// cs:1267..12D2.
void Ep9Rules::before_scan(ClassicPhysics& physics) {
    static_cast<void>(physics);
    for (std::uint32_t entry = panel_.bumper_lamps; entry < panel_.bumper_lamps + 3U; ++entry) {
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
}

void Ep9Rules::tilted_kicker() { b(skill_shot) = 0; }

// cs:1B30. The three bumpers give nothing; the slingshots do.
void Ep9Rules::kicker(ClassicPhysics& physics, const std::size_t ball_index, const std::uint8_t contact) {
    tilted_kicker();
    const auto& ball = physics.balls()[ball_index];
    sound(0);
    if (bits16(ball.y) < 200) {
        const std::uint32_t slot = contact - 184U;
        lamp(slot - 1U, 1);
        b(0x4162U + slot) = static_cast<std::uint8_t>(slot);
        b(0x4165U + slot) = 4;
        return;
    }
    add_score(5000);
    b(at_.score_dirty) = 1;
    const std::uint8_t side = bits16(ball.x) < 145 ? 65 : 66;
    b(panel_.bumper_lamps + 3U) = 5;
    b(panel_.bumper_lamps) = static_cast<std::uint8_t>(side + 1U);
    lamp(side, 1);
}

bool Ep9Rules::dispatch_sensor(SensorContext& ball) {
    const auto value = ball.value;
    if (value < 0xaa || (ball.layer == 1 ? value != 0xcd && value != 0xcf
                                         : ball.tilted && value != 0xcb && value != 0xce && value != 0xcf)) {
        return false;
    }
    if (value <= 0xbb) {
        ball.lockout = 1;
    } else if (value <= 0xbf) {
        implant(ball, 0, value - 0xbcU);
    } else if (value >= 0xc1 && value <= 0xc4) {
        implant(ball, 1, value - 0xc1U);
    }
    const bool left = bits16(ball.x) < 145;
    switch (value) {
        case 0xc0:
            if (bits16(ball.x) <= 145) {
                implant_done(ball, 0);
            }
            ball.lockout = 25;
            break;
        case 0xc5: implant_done(ball, 1); break;
        case 0xc6:
            if (bits16(ball.y) >= 100) {
                deck_switch(ball);
            } else {
                top_lane(ball);
            }
            break;
        case 0xc7: upper_pair(ball); break;
        case 0xc8: lower_pair(ball); break;
        case 0xc9: target_bank(ball, left ? 1 : 2); break;
        case 0xca: target_bank(ball, left ? 0 : 3); break;
        case 0xcb: deck_hole(ball); break;
        case 0xcc: outlane(ball); break;
        case 0xcd: ice_breaker(ball); break;
        case 0xce: climb(ball); break;
        case 0xcf:
            ball.lockout = 1;
            come_down(ball);
            break;
        default: break;
    }
    return true;
}

// cs:2095 and cs:217C.
void Ep9Rules::implant(SensorContext& ball, const std::uint32_t side, const std::uint32_t index) {
    if (w(implants_lit + 2U * side) == 0) {
        lamp(5U + 5U * side + index, 1);
        b(implant_frames + 5U * side + index) = 60;
        award(50);
        sound(12);
    }
    ball.lockout = 2;
}

// cs:20D1 and cs:21B8.
void Ep9Rules::implant_done(SensorContext& ball, const std::uint32_t side) {
    ball.lockout = 25;
    if (b(implant_got + side) == 1) {
        return;
    }
    lamp(71U + side, 1);
    b(implant_got + side) = 1;
    add_score(15000);
    w(implants) += 1;
    sound(15);
    const bool super = b(super_implant + side) == 1;
    if (super) {
        add_score(100000);
        for (std::uint32_t index = 0; index < 4; ++index) {
            lamp(5U + 5U * side + index, 3);
        }
        w(implants_lit + 2U * side) = 350;
        lamp(61U + side, 1);
        b(outlane_lit + side) = 1;
        sweep(down, 12000, 10);
    }
    message(super ? 0x03d1 : 0x03be, 0x0101, 0x0a00);
    refresh_score();
    if (b(implant_got + 1U - side) == 1) {
        w(implants_rest) = 150;
    }
}

// cs:22A3. It chooses where the balls of the deck holes come out.
void Ep9Rules::deck_switch(SensorContext& ball) {
    ball.lockout = 2;
    if (b(switch_rest) != 0) {
        return;
    }
    b(switch_rest) = 20;
    award(5000);
    sound(8);
    b(deck_side) ^= 1U;
    const bool swapped = b(deck_side) == 1;
    lamps({33, 34, 36}, swapped ? 1 : 2);
    lamp(35, swapped ? 2 : 1);
}

// cs:22C9.
void Ep9Rules::top_lane(SensorContext& ball) {
    const auto x = bits16(ball.x);
    const std::uint32_t lane = x < 174 ? 0U : x < 202 ? 1U : 2U;
    lamp(15U + lane, 1);
    if (b(top_lanes + lane) == 1) {
        ball.lockout = 2;
        return;
    }
    sound(9);
    b(top_lanes + lane) = 1;
    award(1000);
    ball.lockout = 10;
    for (std::uint32_t index = 0; index < 3; ++index) {
        if (b(top_lanes + index) == 2) {
            // The first one alone also leaves its short lockout (cs:231A).
            ball.lockout = index == 0 ? 2 : 10;
            return;
        }
    }
    std::fill_n(ds().begin() + top_lanes, 3, std::uint8_t{2});
    lamps({15, 16, 17}, 2);
    award(20000);
    b(picture) += 1U;
    show_picture();
    lamp(54, 3);
    sweep(down, 10000, 7);
}

// cs:23D3. Both light the outlanes and open the way back to the plunger; no points for that.
void Ep9Rules::upper_pair(SensorContext& ball) {
    const std::uint32_t which = bits16(ball.x) < 185 ? 0U : 1U;
    if (b(upper_targets + which) == 1) {
        ball.lockout = 1;
        return;
    }
    lamp(19U + which, 1);
    lamp(21U + which, 1);
    b(upper_targets + which) = 1;
    lamp(61U + which, 1);
    b(outlane_lit + which) = 1;
    if (b(upper_targets) != 0 && b(upper_targets + 1U) != 0) {
        w(upper_timer) = 120;
        lamps({21, 22}, 3);
    } else {
        add_score(500);
    }
    refresh_score();
    sound(7);
    ball.lockout = 5;
}

// cs:246F. Each one turns the super implant of its side on, then off again.
void Ep9Rules::lower_pair(SensorContext& ball) {
    const std::uint32_t which = bits16(ball.x) < 151 ? 0U : 1U;
    if (b(lower_targets + which) == 1) {
        ball.lockout = 1;
        return;
    }
    lamp(37U + which, 1);
    lamp(39U + which, 1);
    b(lower_targets + which) = 1;
    const bool on = b(super_implant + which) != 1;
    b(super_implant + which) = on ? 1 : 0;
    lamp(18, on ? 3 : 2);
    lamp(9U + 5U * which, on ? 1 : 2);
    if (on) {
        lamp(9, 1); // cs:24AC, a bug: the right one lights the left one's lamp too.
    }
    if (b(lower_targets) != 0 && b(lower_targets + 1U) != 0) {
        w(lower_timer) = 120;
        lamps({39, 40}, 3);
        sweep(up, 12000, 7);
    } else {
        add_score(500);
    }
    refresh_score();
    sound(1);
    ball.lockout = 5;
}

// cs:2519 and cs:252A.
void Ep9Rules::target_bank(SensorContext& ball, const std::uint32_t target) {
    if (b(bank + target) == 1) {
        ball.lockout = 1;
        return;
    }
    lamp(42U + target, 1);
    lamp(46U + target, 1);
    lamp(50U + target, 1);
    b(bank + target) = 1;
    const auto first = ds().begin() + bank;
    if (std::find(first, first + 4, std::uint8_t{0}) != first + 4) {
        add_score(500);
    } else {
        w(bank_timer) = 120;
        lamps({50, 51, 52, 53}, 3);
        if (w(at_.bonus_multiplier) < 5) {
            raise_multiplier();
        } else {
            kernel_panic();
        }
    }
    refresh_score();
    sound(1);
    ball.lockout = 5;
}

void Ep9Rules::raise_multiplier() {
    sweep(down, 9000, 16);
    w(at_.bonus_multiplier) += 1;
    const std::uint16_t level = w(at_.bonus_multiplier);
    lamp(6U - level, 1);
    message(static_cast<std::uint16_t>(level_texts + 4U * level), 0x0101, 0x0280);
    line(0x16a9, font5, 0x1574);
    award(60000);
}

// cs:25EE. Other colours for a while, and nothing else.
void Ep9Rules::kernel_panic() {
    if (w(panic_level) < 5) {
        w(panic_level) += 1;
    }
    const std::uint16_t level = w(panic_level);
    lamp(6U - level, 3);
    message(static_cast<std::uint16_t>(level_texts + 4U * level), 0x0101, 0x0280);
    line(0x0432, font5, 0x1598);
    w(panic_timer) = 280;
    lamp(0, 3);
    sweep(down, 9000, 9, 3);
    show_palette(panic_palette, 255);
}

// cs:26C6. One hole on each side of the deck, and one timer for both.
void Ep9Rules::deck_hole(SensorContext& ball) {
    const bool cpu = ball.x >= 140;
    if (b(hole_timer) == 0) {
        ball.layer = 0;
        ball.writeback = 1;
        sound(11);
        b(hole_timer) = 90;
        lamp(cpu ? 73 : 70, 1);
    }
    b(hole_timer) -= 1U;
    if (b(hole_timer) == 85) {
        if (!ball.tilted && (cpu ? cpu_hole() : tense_deck())) {
            b(hole_timer) = 150; // Once more for each CPU.
        }
        b(hole_timer) -= 1U;
    }
    if (b(hole_timer) == 40 && b(deck_side) == 1) {
        const bool left = bits16(ball.x) < 145;
        lamp(73, left ? 1 : 2);
        lamp(70, left ? 2 : 1);
    }
    if (b(hole_timer) != 0) {
        hold(ball);
        ball.lockout = 1;
        return;
    }
    sound(11);
    ball.lockout = 15;
    lamps({70, 73}, 2);
    if ((bits16(ball.x) > 140) == (b(deck_side) == 1)) {
        send(ball, 6, 300, 0, -200);
    } else {
        send(ball, 271, 168, 200, -200);
        ball.layer = 1;
    }
}

bool Ep9Rules::cpu_hole() {
    lamp(56, 3);
    w(cpu_hogs) += 1;
    message(0x30, 0x03ef, 0x0108, 0x0a00);
    sweep(down, 12000, 8);
    award(10000);
    w(cpus) += 1;
    const std::uint16_t count = w(cpus);
    if (count <= 4) {
        lamp(56U + count, 1);
    } else if (count == 5) {
        lamp(67, 1);
        w(anti_gravity) = 2;
        message(0x01, 0x0405, 0x0101, 0x0a00);
        lamp(41, 3);
    } else {
        award(250000);
        message(0x01, 0x03f7, 0x0107, 0x0a00);
    }
    return false;
}

// True while a CPU is left: the ball stays for the next one.
bool Ep9Rules::tense_deck() {
    w(tense_decks) += 1;
    message(0x0396, 0x0109, 0x0a00);
    sweep(up_slow, 11000, 13);
    add_score(60000); // Shown later.
    const auto count = from_bits16(w(cpus));
    if (count <= 0) {
        lamp(56, 2);
        return false;
    }
    if (count >= 4) {
        w(cpus) = 4;
        add_score(100000);
        message(0x03a1, 0x0109, 0x0a00);
        b(palette_index) += 1U;
        table_palette();
        add_score(250000);
        sweep(up_slow, 11000, 10);
    }
    w(cpus) -= 1;
    lamp(57U + w(cpus), 2);
    return true;
}

// cs:292D.
void Ep9Rules::outlane(SensorContext& ball) {
    const std::uint32_t side = bits16(ball.x) < 145 ? 0U : 1U;
    std::uint16_t text = 0x0440;
    unsigned factor = 1;
    if (b(outlane_lit + side) == 1) {
        text = w(0x044cU + 2U * (w(at_.bonus_multiplier) - 1U));
        b(outlane_lit + side) = 0;
        lamp(61U + side, 2);
        factor = bonus_factor();
    }
    message(text, 0x0101, 0x0a00);
    award(5000U * factor);
    sound_now(15, 9000);
    ball.lockout = 15;
}

// cs:2A14 and cs:2A5A: two small squares, on the upper half of the table.
void Ep9Rules::set_ice(ClassicPhysics& physics, const std::uint8_t pixel) {
    for (const std::size_t corner : {0x47bdU, 0x4f44U}) {
        for (const std::size_t offset : {0U, 1U, 320U, 321U}) {
            physics.write_collision_pixel(corner + offset, pixel);
        }
    }
}

// cs:29C6.
void Ep9Rules::ice_breaker(SensorContext& ball) {
    ball.writeback = 1;
    ball.vx = 350;
    ball.vy = -350;
    w(ice_breakers) += 1;
    message(0x03df, 0x0101, 0x0a00);
    w(at_.effect + 3U) = 110;
    award(50000);
    sound_now(2, 6000);
    b(ice_hits) += 1U;
    const bool broken = b(ice_hits) >= b(picture);
    if (broken) {
        b(ice_hits) = 0;
    }
    set_ice(*ball.physics, broken ? 0x02 : 0xb4);
    lamp(69, broken ? 2 : 1);
    ball.lockout = 10;
}

} // namespace epic::game
