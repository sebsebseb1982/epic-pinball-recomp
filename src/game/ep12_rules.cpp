#include "game/ep12_rules.h"

#include "core/mz_image.h"
#include "game/classic_physics.h"

#include <algorithm>

namespace epic::game {
namespace {

constexpr std::array<BonusLine, 4> bonus_lines{{
    {0x05b2, 50000, 0x05c6, 0x05dc, 0x0640}, // Superball lanes.
    {0x05b8, 50000, 0x0611, 0x0627, 0x0640}, // Paint shop.
    {0x05b4, 250000, 0x05df, 0x05f5, 0x0640}, // Skateboard ramp.
    {0x05b6, 300000, 0x05f8, 0x060e, 0x0640}, // Toy express.
}};

constexpr std::array<std::uint8_t, 2> ramp_lamps{47, 48};

constexpr BumperValueLayout ep12_layout = [] {
    auto at = panel_layout<BumperValueLayout>(12, "EP12");
    at.ds_size = 20336;
    at.lamp_order_code = 0x4713;
    at.font_segment_code = 0x4d59;
    at.font8_code = 0x4d8f;
    at.font5_code = 0x4e27;
    at.font4_code = 0x4ebf;
    at.effect = 0x0e09;
    at.scratch = 0x0e0f;
    at.velocity = 0x2a31;
    at.wave = 0x2ae7;
    at.shake = 0x2a97;
    at.sway = 0x2b3d;
    at.palette = 0x062a;
    at.dot_color = 0x0039;
    at.marquee_frames = 0x0037;
    at.panel_age = 0x05ae;
    at.ground = 0x1e;
    at.score = 0x3429;
    at.player_block = 0x3428;
    at.player_block_size = 143;
    at.player_block_pointers = 0x34b8;
    at.player = 0x3701;
    at.ball = 0x3700;
    at.balls = 0x3747;
    at.last_player = 0x05ad;
    at.ball_start_score = 0x0e03;
    at.score_dirty = 0x0035;
    at.lamps = 0x342d;
    at.attract_lamps = 0x33e9;
    at.queue = 0x0012;
    at.rate = 0x057e;
    at.now = 0x0583;
    at.sweeps[0] = {0x0580, 7, 1, 2000, 26000, 0x0585, 0x0587, false, true};
    at.sweeps[1] = {0x0582, 15, 3, 1500, 17000, 0x0587, 0x0589, false, false, 0, 0x0587};
    at.sweeps[2] = {0x058f, 15, 3, -1000, 6000, 0x0590, 0x0592, true};
    at.sweeps[3] = {0x0581, 15, 3, -1000, 5000, 0x058b, 0, false, true, 0x058d};
    at.hint = 0x003a;
    at.lane_rng = 0x0e02;
    at.mode = 0x3252;
    at.mode_seconds = 0x3248;
    at.mode_frames = 0x324c;
    at.scroll = 0x4ccf;
    at.view_speed = 0x3235;
    at.manual_scroll = 0x3245;
    at.lowest_row = 0x042c;
    at.number = 0x3237;
    at.bonus_total = 0x324e;
    at.bonus_multiplier = 0x3481;
    at.prompt = {0x0c2c, 0x0007, 0x0640};
    at.prompt_color = 0x34;
    at.table_name = {0x0474, 0x0001, 0x0640};
    at.pause = {0x037c, 0x0100, 0x0780};
    at.try_again = {0x0d01, 0x0101, 0x0a00};
    at.shoot_again = {0x0cf5, 0, 0x0a00};
    at.game_over = {0x0c5d, 0x0105, 0x0b40};
    at.tilt = {0x0d2a, 0x0102, 0x0640};
    at.quit = {0x0d6c, 0x0103, 0x0140};
    at.tracking = {0x0d78, 0x0000, 0x03c0};
    at.tracking_keys = 0x0d8c;
    at.music_on = 0x0ddc;
    at.music_off = 0x0de5;
    at.no_music = 0x0def;
    at.sound_on = 0x0dc3;
    at.sound_off = 0x0dcf;
    at.player_names = {0x028d, 0x0296, 0x029f, 0x02a8};
    at.demo_text = {0x4eee, 0x0100, 0x0140};
    at.demo_holds_plunger = true;
    at.ball_line = {0x0d0b, 0x0200, 0x0222};
    at.ball_line_color = 0x24;
    at.panel_ball_digit = 0x0d10;
    at.panel_player_digit = 0x0d1a;
    at.score_text = 0x2cc9;
    at.others_color = 0x2a;
    at.bonus_running = 0x059f;
    at.bonus_clock = 0x05be;
    at.bonus_due = 0x05bc;
    at.last_ball_over = 0x0dbd;
    at.grace = 0x0404;
    at.grace_frames = 240;
    at.bonus_title = {0x0426, 0x0103, 0x0144};
    at.no_bonus = {0x0594, 0x0101, 0x0640};
    at.multiplier_line = {0x0da3, 0x0101, 0x074e};
    at.multiplier_digit = 0x0db0;
    at.extra_balls = 0x037b;
    at.jackpot = 0x349f;
    at.extra_ball = 0x3247;
    at.lanes = 0x347b;
    at.bumper_lamps = 0x3703;
    at.final_score_color = 0x2b;
    at.lane_edges = {126, 152, 177};
    at.lane_sound = 8;
    at.bonus_lines = bonus_lines;
    at.bumper_value = 0x3489;
    at.bumper_value_shown = 0x3492;
    at.bumper_text = {0x02b1, 0x0001, 0x0280};
    at.path_in = 0x04e6;
    at.path_out = 0x04e8;
    at.path_in_color = 0xb5;
    at.path_text = 0x04d7;
    at.path_count = 0x05b6;
    at.ramp_timer = 0x349b;
    at.ramp_frames = 360;
    at.ramp_lamps = ramp_lamps;
    at.ramp_count = 0x05b4;
    at.ramp_text = 0x02f4;
    at.ramp_millions_text = 0x043f;
    at.ramp_color = 0x11;
    at.millions_timer = 0x349d;
    at.jackpot_value = 0x348e;
    at.second_jackpot = 0x34a1;
    at.jackpot_text = {0x0454, 0x0101, 0x03c0};
    at.heap_timer = 0x0dbe;
    at.heap_level = 0x34af;
    at.heap_texts = 0x03bf;
    at.lock_timer = 0x0dc0;
    at.lock_lit = 0x3470;
    at.lock_ready = 0x3472;
    at.locked = 0x3498;
    at.super_jackpot = 0x34a3;
    at.super_text = 0x0337;
    at.locked_text = 0x02e6;
    at.freed_text = 0x0382;
    at.release_text = 0x036c;
    at.release_lamp = 30;
    at.lock_exit = {140, 103, 20, 10};
    at.release_rows = {336, 296, 256};
    at.outlane_text = 0x041a;
    at.outlane_sound = 12;
    at.multiplier_text = 0x0c67;
    return at;
}();

constexpr std::uint16_t chests_lit = 0x05c0; // All four: they open again once the balls are lower.
constexpr std::uint16_t chests = 0x3477;     // Four; 1 when locked, more while closing.
constexpr std::uint16_t chest_points = 0x0484;
constexpr std::uint16_t chest_sum = 0x0480;
constexpr std::uint16_t chest_digit = 0x04a8;
constexpr std::uint16_t ramps_seen = 0x02f3; // One bit each.
constexpr std::uint16_t ramps_paid = 0x02f2;
constexpr std::uint16_t playfield_level = 0x34ad; // One to four.
constexpr std::uint16_t targets = 0x3473;         // Four.
constexpr std::uint16_t heap_open = 0x3499;
constexpr std::uint16_t case_lights = 0x3483; // Six.
constexpr std::uint16_t toy = 0x34a9;
constexpr std::uint16_t toy_texts = 0x04ea;
constexpr std::uint16_t toy_points = 0x0569;
constexpr std::uint16_t toy_timer = 0x0dbf;
constexpr std::uint16_t superball_timer = 0x0dc1;
constexpr std::uint16_t paint_visits = 0x34a7;
constexpr std::uint16_t factory_letters = 0x34b1;
constexpr std::uint16_t superballs = 0x05b2;
constexpr std::uint16_t paint_shops = 0x05b8;

} // namespace

Ep12Rules::Ep12Rules(const engine::PhysicsData& data, const core::MzImage& executable)
    : BumperValueRules(ep12_layout, data, executable) {
    const auto bytes = executable.bytes(executable.entry_cs(), 0x4089, 2U * chest_pixels_.size());
    for (std::size_t index = 0; index < chest_pixels_.size(); ++index) {
        chest_pixels_[index] = static_cast<std::uint16_t>(std::to_integer<unsigned>(bytes[2U * index]) |
                                                          (std::to_integer<unsigned>(bytes[2U * index + 1U]) << 8U));
    }
}

std::uint16_t Ep12Rules::level() const noexcept { return w(playfield_level); }

void Ep12Rules::raise_level() {
    if (w(playfield_level) >= 4) {
        return;
    }
    w(playfield_level) += 1;
    const std::uint16_t reached = w(playfield_level);
    lamp(reached + 20U, 1);
    if (reached < 4) {
        lamp(reached + 21U, 3);
    }
}

// cs:4093. A locked chest closes its opening: five rows of four pixels, leaning to the right.
void Ep12Rules::set_chests(ClassicPhysics& physics) {
    for (std::uint32_t chest = 0; chest < 4; ++chest) {
        const std::uint8_t value = b(chests + chest) == 1 ? 1 : 250;
        for (std::uint32_t row = 0; row < 5; ++row) {
            for (std::uint32_t column = 0; column < 4; ++column) {
                physics.write_collision_pixel(chest_pixels_[chest] - 317U * row + column, value);
            }
        }
    }
    for (std::uint8_t chest = 0; chest < 4; ++chest) {
        lamp(chest + 10U, static_cast<std::uint8_t>(2U - b(chests + chest)));
    }
}

// cs:04EB..0558.
void Ep12Rules::frame_timers(ClassicPhysics& physics) {
    if (w(chests_lit) != 0 && std::none_of(physics.balls().begin(), physics.balls().begin() + 3, [](const auto& ball) {
            return ball.active == 1 && bits16(ball.y) <= 180;
        })) {
        w(chests_lit) = 0;
        std::fill_n(ds().begin() + chests, 4, std::uint8_t{0});
        set_chests(physics);
    }
    for (std::uint32_t chest = 0; chest < 4; ++chest) {
        if (b(chests + chest) > 1) {
            b(chests + chest) -= 1U;
            if (b(chests + chest) == 1) {
                set_chests(physics);
            }
        }
    }
    BumperValueRules::frame_timers(physics);
}

// cs:0B17..0B39.
void Ep12Rules::left_lane(ClassicPhysics& physics) {
    set_chests(physics);
    w(playfield_level) = 1;
    lamp(22, 3);
    lamps({23, 24, 25}, 2);
    b(ramps_paid) = 0;
    b(ramps_seen) = 0;
}

void Ep12Rules::bonus_over() { lamps({56, 57, 58, 59}, 2); }
void Ep12Rules::bonus_skipped() { lamp(56, 3); }

void Ep12Rules::lanes_done(const bool multiplier_grew) {
    sweep(down, 10000, 7);
    if (multiplier_grew) {
        lamp(w(at_.bonus_multiplier) + 54U, 1);
    }
}

bool Ep12Rules::own_sensor(SensorContext& ball) {
    const auto value = ball.value;
    if (value >= 0xb7 && value <= 0xba) {
        target(ball, static_cast<std::uint8_t>(value - 0xb7U));
    } else if (value >= 0xbb && value <= 0xbe) {
        chest(ball, static_cast<std::uint8_t>(value - 0xbbU));
    } else if (value == 0xbf) {
        junk_hole(ball);
    } else if (value == 0xc0) {
        display_case(ball);
    } else if (value == 0xc3) {
        paint_shop(ball);
    } else if (value == 0xc5) {
        superball(ball);
    } else if (value == 0xc6) {
        toy_hole(ball);
    } else {
        return false;
    }
    return true;
}

// cs:1F0F.
void Ep12Rules::target(SensorContext& ball, const std::uint8_t which) {
    ball.lockout = 5;
    if (b(std::uint32_t{targets} + which) == 1) {
        return;
    }
    b(std::uint32_t{targets} + which) = 1;
    lamp(which + 18U, 1);
    sound(2);
    if (b(targets) == 0 || b(targets + 1U) == 0 || b(targets + 2U) == 0 || b(targets + 3U) == 0) {
        return;
    }
    std::fill_n(ds().begin() + targets, 4, std::uint8_t{0});
    lamps({18, 19, 20, 21}, 3);
    w(heap_open) = 1;
    lamp(46, 3);
    b(table_.lock_lit) = 1;
    lamp(15, 3);
}

// cs:1F96. A bug: the points are written, never given.
void Ep12Rules::chest(SensorContext& ball, const std::uint8_t which) {
    if (b(std::uint32_t{chests} + which) == 1) {
        ball.lockout = 1;
        return;
    }
    b(std::uint32_t{chests} + which) = 3;
    d(chest_sum) = d(chest_points + 4U * which) * level();
    sound(1);
    b(chest_digit) = static_cast<std::uint8_t>('1' + which);
    message(0x0498, 0x0001, 0x0280);
    number(d(chest_sum));
    line(at_.number, font5, 0x1581);
    if (b(chests) != 0 && b(chests + 1U) != 0 && b(chests + 2U) != 0 && b(chests + 3U) != 0) {
        w(chests_lit) = 1;
        advance_factory();
        raise_level();
    }
    ball.lockout = 15;
}

// cs:2089.
void Ep12Rules::display_case(SensorContext& ball) {
    constexpr std::array<std::uint16_t, 5> rows{207, 215, 225, 234, 243};
    std::uint8_t light = 0;
    while (light < rows.size() && bits16(ball.y) >= rows[light]) {
        ++light;
    }
    if (b(std::uint32_t{case_lights} + light) == 1) {
        ball.lockout = 15;
        return;
    }
    ball.writeback = 1;
    ball.vy = static_cast<std::int16_t>(ball.vy >> 1);
    b(std::uint32_t{case_lights} + light) = 1;
    sound(17);
    lamp(light + 34U, 1);
    lamp(light + 40U, 1);
    ball.lockout = 10;
    for (std::uint32_t index = 0; index < 6; ++index) {
        if (b(case_lights + index) == 0) {
            return;
        }
    }
    std::fill_n(ds().begin() + case_lights, 6, std::uint8_t{0});
    lamps({34, 35, 36, 37, 38, 39}, 3);
    lamps({40, 41, 42, 43, 44, 45}, 2);
    lamp(33, 3);
    if (w(toy) <= 5) {
        w(toy) += 1;
        lamp(w(toy) + 26U, 1);
        if (w(toy) <= 5) {
            lamp(w(toy) + 27U, 3);
        }
    }
    message(0x20, 0x0391, 0x0005, 0x08c0);
}

// cs:21C4.
void Ep12Rules::junk_hole(SensorContext& ball) {
    if (hole_gives(ball, table_.heap_timer, 61) && !ball.tilted) {
        award(100000);
        sweep(up, 10000, 13);
        award(30000);
    }
    if (hole_empties(ball, table_.heap_timer)) {
        ball.lockout = 25;
        send(ball, 28, 164, 100, 130);
        std::uint16_t text = 0x03a7;
        if (w(heap_open) == 1) {
            w(heap_open) = 0;
            lamp(46, 2);
            send(ball, 11, 162, 0, 150);
            text = 0x04aa;
        }
        message(0x22, text, 0x0009, 0x08c0);
        lamp(61, 2);
    }
}

// cs:23CC.
void Ep12Rules::toy_hole(SensorContext& ball) {
    if (hole_gives(ball, toy_timer, 14, false) && !ball.tilted) {
        lamp(33, 2);
        lamp(28, 3);
        lamps({29, 30, 31, 32}, 2);
        raise_level();
        if (w(toy) >= 5) {
            add_score(1000000);
            lamp(60, 1);
            if (b(panel_.extra_ball) != 1) {
                message(0x01, 0x0cdf, 0x0007, 0x08c0);
                sound(13);
            }
            b(panel_.extra_ball) = 1;
            sweep(down, 10000, 16, 14);
        } else {
            const std::uint32_t index = w(toy) - 1U;
            add_score(d(toy_points + 4U * index));
            message(w(toy_texts + 2U * index), 0x0107, 0x0780);
            refresh_score();
            echo_sweep(11000, 14, 8);
        }
        w(toy) = 1;
    }
    if (hole_empties(ball, toy_timer)) {
        ball.lockout = 15;
        send(ball, 144, 170, 30, 100);
        lamp(14, 2);
    }
}

// cs:2702 and cs:27D9: one visit to each ramp is worth a level, once a ball.
void Ep12Rules::ramp_seen(const std::uint8_t bit) {
    if (b(ramps_paid) == 1) {
        return;
    }
    b(ramps_seen) |= bit;
    if (b(ramps_seen) == 3 && w(playfield_level) < 4) {
        b(ramps_paid) = 1;
        raise_level();
    }
}

// cs:27D9.
void Ep12Rules::paint_shop(SensorContext& ball) {
    if (ball.layer != 1) {
        ball.lockout = 1;
        return;
    }
    ramp_seen(1);
    w(paint_shops) += 1;
    if (w(table_.second_jackpot) == 1) {
        take_jackpot(ball);
        return;
    }
    w(paint_visits) += 1;
    if (w(paint_visits) >= 5) {
        w(paint_visits) = 0;
        lamps({6, 7, 8, 9}, 2);
        b(table_.lock_lit) = 1;
        lamp(15, 3);
        advance_factory();
        ball.lockout = 10;
        return;
    }
    b(panel_.dot_color) = 0x02; // It stays until something else sets it, a bug.
    message(0x0304, 0x0105, 0x0a00);
    lamp(w(paint_visits) + 5U, 1);
    give(100000, level());
    ball.lockout = 15;
    sweep(up, 10000, 7, 16);
}

// cs:2954.
void Ep12Rules::superball(SensorContext& ball) {
    if (w(table_.ramp_timer) != 0) {
        w(superballs) += 1;
        w(table_.ramp_timer) = 0;
        lamps({47, 48}, 2);
        message(0x71, 0x0410, 0x010a, 0x08c0);
        give(1000000, level());
        ball.writeback = 1;
        ball.vx = -200;
        ball.vy = 400;
        ball.lockout = 20;
        sound(0);
        return;
    }
    if (b(superball_timer) == 0) {
        w(superballs) += 1;
    }
    if (hole_gives(ball, superball_timer, no_lamp) && !ball.tilted) {
        message(0x12, 0x031a, 0x0001, 0x08c0);
        add_score(50000);
        sweep(up, 10000, 16);
        award(30000);
    }
    if (hole_empties(ball, superball_timer)) {
        ball.lockout = 25;
        send(ball, 265, 143, -50, 100);
    }
}

// cs:2BFC.
void Ep12Rules::advance_factory() {
    w(factory_letters) += 1;
    const std::uint16_t letters = w(factory_letters);
    lamp(letters + 48U, 1);
    if (letters < 7) {
        message(0x71, static_cast<std::uint16_t>(0x0cd1 + 2 * (letters - 1)), 0x0101, 0x0280);
        line(0x0cb3, font5, 0x1541);
        award(1000000);
        return;
    }
    message(0x21, 0x04bd, 0x0001, 0x08c0);
    award(10000000);
    w(factory_letters) = 0;
    lamps({49, 50, 51, 52, 53, 54, 55}, 2);
    lamp(0, 3);
    w(panel_.jackpot) = 1;
}

} // namespace epic::game
